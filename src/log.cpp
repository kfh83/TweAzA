#include "precomp.h"
#include "log.h"
#include "mod.h"
#include "resource.h"
#include "skinart.h"
#include "util.h"
#include <sddl.h>

#define CCH_MAXPENDING      (256 * 1024)    // between two times that we show it
#define CCH_LOSTTEXT        128             // room at the end for IDS_LOG_LOST
#define CCH_MAXLOG          (1024 * 1024)   // in the edit

#define IDT_LOG             1
#define LOG_DELAY           250             // ms

#define CXY_LOGMARGIN       4               // between the controls, in dialog units
#define CX_LOGBUTTON        50
#define CY_LOGBUTTON        14

// NO Localize: this is what the lines start with
static const TCHAR c_szPrefix[] = TEXT("[WH] [");

//****************************************************************************
//
//  CLogCapture
//

CLogCapture::CLogCapture() : _hThread(NULL), _hevStop(NULL), _fEngine(FALSE), _dwProcess(0),
                             _pszText(NULL), _cch(0), _cLost(0)
{
    ZeroMemory(_rgch, sizeof(_rgch));
    _szId[0] = TEXT('\0');
    _szProcess[0] = TEXT('\0');
    InitializeCriticalSection(&_cs);
}

CLogCapture::~CLogCapture()
{
    Stop();
    LocalFree(_pszText);
    DeleteCriticalSection(&_cs);
}

LONG CLogCapture::_Open(CHANNEL *pch, LPCTSTR pszNamespace)
{
    // Processes with less rights than we have write to this too, even the ones
    // that are in a sandbox
    static const TCHAR c_szSecurity[] =
        TEXT("D:(A;;GRGWGX;;;WD)(A;;GA;;;SY)(A;;GA;;;BA)(A;;GRGWGX;;;AN)(A;;GRGWGX;;;RC)")
        TEXT("(A;;GRGWGX;;;S-1-15-2-1)S:(ML;;NW;;;LW)");
    SECURITY_ATTRIBUTES sa = { sizeof(sa) };
    if (!ConvertStringSecurityDescriptorToSecurityDescriptor(c_szSecurity, SDDL_REVISION_1,
                                                             &sa.lpSecurityDescriptor, NULL))
    {
        return GetLastError();
    }

    TCHAR szName[80];
    LONG lRet;
    wnsprintf(szName, ARRAYSIZE(szName), TEXT("%s\\DBWIN_BUFFER_READY"), pszNamespace);
    pch->hevReady = CreateEvent(&sa, FALSE, FALSE, szName);
    lRet = GetLastError();
    if (lRet == ERROR_SUCCESS)
    {
        wnsprintf(szName, ARRAYSIZE(szName), TEXT("%s\\DBWIN_DATA_READY"), pszNamespace);
        pch->hevData = CreateEvent(&sa, FALSE, FALSE, szName);
        lRet = GetLastError();
    }
    if (lRet == ERROR_SUCCESS)
    {
        wnsprintf(szName, ARRAYSIZE(szName), TEXT("%s\\DBWIN_BUFFER"), pszNamespace);
        pch->hmap = CreateFileMapping(INVALID_HANDLE_VALUE, &sa, PAGE_READWRITE, 0,
                                      sizeof(DEBUGBUFFER), szName);
        lRet = GetLastError();
    }
    if (lRet == ERROR_SUCCESS)
    {
        pch->pdb = (const DEBUGBUFFER *)MapViewOfFile(pch->hmap, FILE_MAP_READ, 0, 0, sizeof(DEBUGBUFFER));
        lRet = pch->pdb ? ERROR_SUCCESS : GetLastError();
    }
    LocalFree(sa.lpSecurityDescriptor);

    if (lRet != ERROR_SUCCESS)
    {
        _Close(pch);
    }
    return lRet;
}

void CLogCapture::_Close(CHANNEL *pch)
{
    if (pch->pdb)
    {
        UnmapViewOfFile(pch->pdb);
    }
    if (pch->hmap)
    {
        CloseHandle(pch->hmap);
    }
    if (pch->hevData)
    {
        CloseHandle(pch->hevData);
    }
    if (pch->hevReady)
    {
        // Somebody may be waiting for it, that would take 10 seconds otherwise
        SetEvent(pch->hevReady);
        CloseHandle(pch->hevReady);
    }
    ZeroMemory(pch, sizeof(*pch));
}

LONG CLogCapture::Start(LPCTSTR pszId, BOOL fEngine)
{
    ASSERT(!_hThread);

    StrCpyN(_szId, pszId, ARRAYSIZE(_szId));
    _fEngine = fEngine;
    _dwProcess = 0;

    LONG lRet = _Open(&_rgch[0], TEXT("Local"));
    if (lRet == ERROR_SUCCESS)
    {
        // Only administrators can have this one, and most mods don't need it
        _Open(&_rgch[1], TEXT("Global"));

        _hevStop = CreateEvent(NULL, TRUE, FALSE, NULL);
        _hThread = _hevStop ? CreateThread(NULL, 0, s_ThreadProc, this, 0, NULL) : NULL;
        if (!_hThread)
        {
            lRet = GetLastError();
            Stop();
        }
    }
    return lRet;
}

void CLogCapture::Stop()
{
    if (_hThread)
    {
        SetEvent(_hevStop);
        WaitForSingleObject(_hThread, INFINITE);
        CloseHandle(_hThread);
        _hThread = NULL;
    }
    if (_hevStop)
    {
        CloseHandle(_hevStop);
        _hevStop = NULL;
    }
    for (int i = 0; i < CHANNEL_MAX; i++)
    {
        _Close(&_rgch[i]);
    }
}

DWORD WINAPI CLogCapture::s_ThreadProc(LPVOID pv)
{
    ((CLogCapture *)pv)->_Listen();
    return 0;
}

void CLogCapture::_Listen()
{
    HANDLE rgh[1 + CHANNEL_MAX];
    int cHandles = 0;
    rgh[cHandles++] = _hevStop;
    for (int i = 0; i < CHANNEL_MAX && _rgch[i].pdb; i++)
    {
        rgh[cHandles++] = _rgch[i].hevData;
        SetEvent(_rgch[i].hevReady);
    }

    for (;;)
    {
        DWORD dwWait = WaitForMultipleObjects(cHandles, rgh, FALSE, INFINITE);
        if (dwWait <= WAIT_OBJECT_0 || dwWait >= WAIT_OBJECT_0 + cHandles)
        {
            break;
        }

        const CHANNEL *pch = &_rgch[dwWait - WAIT_OBJECT_0 - 1];
        _OnData(pch->pdb);
        SetEvent(pch->hevReady);
    }
}

// returns:
//      the part of the line that is interesting, or NULL if it isn't from the
//      mod
LPCTSTR CLogCapture::_FindMessage(LPCTSTR pszLine)
{
    // [WH] [mod-id] [line:function]: text          from the mod
    // [WH] [function]: text                        from the engine
    const int cchPrefix = ARRAYSIZE(c_szPrefix) - 1;
    if (StrCmpN(pszLine, c_szPrefix, cchPrefix) != 0)
    {
        return NULL;
    }

    LPCTSTR pszName = pszLine + cchPrefix;
    LPCTSTR pszEnd = StrChr(pszName, TEXT(']'));
    if (!pszEnd)
    {
        return NULL;
    }
    if (pszEnd[1] == TEXT(':'))
    {
        return _fEngine ? pszName - 1 : NULL;
    }

    int cch = lstrlen(_szId);
    return (pszEnd - pszName == cch && StrCmpN(pszName, _szId, cch) == 0) ?
           pszEnd + 1 + StrSpn(pszEnd + 1, TEXT(" ")) : NULL;
}

void CLogCapture::_FindProcess(DWORD dwProcess)
{
    if (dwProcess == _dwProcess)
    {
        return;
    }

    _dwProcess = dwProcess;
    StrCpyN(_szProcess, TEXT("?"), ARRAYSIZE(_szProcess));
    HANDLE hProcess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, dwProcess);
    if (hProcess)
    {
        TCHAR szPath[MAX_PATH];
        DWORD cch = ARRAYSIZE(szPath);
        if (QueryFullProcessImageName(hProcess, 0, szPath, &cch))
        {
            StrCpyN(_szProcess, PathFindFileName(szPath), ARRAYSIZE(_szProcess));
        }
        CloseHandle(hProcess);
    }
}

void CLogCapture::_OnData(const DEBUGBUFFER *pdb)
{
    // n.b. somebody else writes to this, so there doesn't have to be a null
    int cch = 0;
    while (cch < ARRAYSIZE(pdb->szText) && pdb->szText[cch])
    {
        cch++;
    }

    TCHAR szLine[ARRAYSIZE(pdb->szText) + 1];
    cch = (cch > 0) ? MultiByteToWideChar(CP_ACP, 0, pdb->szText, cch, szLine, ARRAYSIZE(szLine) - 1) : 0;
    while (cch > 0 && (szLine[cch - 1] == TEXT('\n') || szLine[cch - 1] == TEXT('\r')))
    {
        cch--;
    }
    szLine[cch] = TEXT('\0');

    LPCTSTR pszMessage = _FindMessage(szLine);
    if (pszMessage)
    {
        SYSTEMTIME st;
        TCHAR szStart[160];
        GetLocalTime(&st);
        _FindProcess(pdb->dwProcess);
        wnsprintf(szStart, ARRAYSIZE(szStart), TEXT("%02d:%02d:%02d.%03d  %s (%u)  "),
                  st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, _szProcess, pdb->dwProcess);

        EnterCriticalSection(&_cs);
        if (!_pszText)
        {
            _pszText = (LPTSTR)LocalAlloc(LMEM_FIXED, CCH_MAXPENDING * sizeof(TCHAR));
            _cch = 0;
        }

        // Nobody can read that much, so what doesn't fit is lost.  After the
        // first one that is everything, or the count would be in the wrong place.
        // n.b. every character can become two, see _AddText
        int cchMax = 2 * (lstrlen(szStart) + lstrlen(pszMessage) + 1);
        if (_pszText && _cLost == 0 && _cch + cchMax < CCH_MAXPENDING - CCH_LOSTTEXT)
        {
            _AddText(szStart);
            _AddText(pszMessage);
            _AddText(TEXT("\n"));
        }
        else
        {
            _cLost++;
        }
        LeaveCriticalSection(&_cs);
    }
}

// The caller makes sure that it fits
void CLogCapture::_AddText(LPCTSTR psz)
{
    // An edit needs a carriage return in front of every line feed
    for (; *psz; psz++)
    {
        if (*psz == TEXT('\r'))
        {
            continue;
        }
        if (*psz == TEXT('\n'))
        {
            _pszText[_cch++] = TEXT('\r');
        }
        _pszText[_cch++] = *psz;
    }
}

LPTSTR CLogCapture::TakeText()
{
    EnterCriticalSection(&_cs);
    LPTSTR psz = _pszText;
    if (psz)
    {
        psz[_cch] = TEXT('\0');
        if (_cLost > 0)
        {
            TCHAR szFormat[CCH_LOSTTEXT - 16];
            LoadString(g_hinst, IDS_LOG_LOST, szFormat, ARRAYSIZE(szFormat));
            wnsprintf(psz + _cch, CCH_LOSTTEXT, szFormat, _cLost);
        }
        _pszText = NULL;
    }
    _cLost = 0;
    LeaveCriticalSection(&_cs);
    return psz;
}

//****************************************************************************
//
//  CLogPage
//

CLogPage::CLogPage() : _iLogging(0), _idsState(0)
{
    _szId[0] = TEXT('\0');
}

void CLogPage::SetMod(LPCTSTR pszId, int iLogging)
{
    BOOL fSame = (StrCmp(_szId, pszId) == 0);
    if (fSame && iLogging == _iLogging)
    {
        return;
    }

    // The timer starts it again with the new filter
    _capture.Stop();
    _Flush();
    if (!fSame)
    {
        StrCpyN(_szId, pszId, ARRAYSIZE(_szId));
        SetDlgItemText(_hwnd, IDC_LOGTEXT, NULL);
    }

    // Nobody gets to see the page if it is off
    _iLogging = iLogging;
    if (_iLogging > 0)
    {
        _SetState(IDS_LOG_ON);
        SetTimer(_hwnd, IDT_LOG, LOG_DELAY, NULL);
    }
    else
    {
        KillTimer(_hwnd, IDT_LOG);
    }
}

void CLogPage::_SetState(UINT ids)
{
    if (ids != _idsState)
    {
        TCHAR szText[128];
        LoadString(g_hinst, ids, szText, ARRAYSIZE(szText));
        SetDlgItemText(_hwnd, IDC_LOGSTATE, szText);
        _idsState = ids;
    }
}

//***   CLogPage::_OnTimer
// NOTES
//  There are many ways to hide the page: another tab or view, closing the pane,
//  or closing the window while there is an icon.  None of the windows above us
//  tells us about it, so look every time.
void CLogPage::_OnTimer()
{
    BOOL fVisible = IsWindowVisible(_hwnd);
    if (fVisible && !_capture.IsRunning())
    {
        // The other program may be gone the next time
        LONG lRet = _capture.Start(_szId, _iLogging > 1);
        _SetState((lRet == ERROR_SUCCESS) ? IDS_LOG_ON : IDS_LOG_BUSY);
    }
    else if (!fVisible && _capture.IsRunning())
    {
        _capture.Stop();
    }
    _Flush();
}

void CLogPage::_Flush()
{
    LPTSTR psz = _capture.TakeText();
    if (psz)
    {
        _Append(psz);
        LocalFree(psz);
    }
}

// Goes on at the bottom, unless the user is looking at something else
void CLogPage::_Append(LPCTSTR psz)
{
    HWND hwndEdit = GetDlgItem(_hwnd, IDC_LOGTEXT);
    int cch = GetWindowTextLength(hwndEdit);
    DWORD dwStart;
    DWORD dwEnd;
    SendMessage(hwndEdit, EM_GETSEL, (WPARAM)&dwStart, (LPARAM)&dwEnd);
    BOOL fFollow = ((int)dwStart == cch);
    int iLine = Edit_GetFirstVisibleLine(hwndEdit);

    SetWindowRedraw(hwndEdit, FALSE);
    if (cch > CCH_MAXLOG)
    {
        // Take out the older half.  The user is most likely at the bottom, so
        // don't bother with what is selected.
        int ichKeep = Edit_LineIndex(hwndEdit, Edit_LineFromChar(hwndEdit, cch / 2) + 1);
        Edit_SetSel(hwndEdit, 0, ichKeep);
        Edit_ReplaceSel(hwndEdit, TEXT(""));
        cch = GetWindowTextLength(hwndEdit);
        fFollow = TRUE;
    }

    Edit_SetSel(hwndEdit, cch, cch);
    Edit_ReplaceSel(hwndEdit, psz);
    if (fFollow)
    {
        SendMessage(hwndEdit, WM_VSCROLL, SB_BOTTOM, 0);
    }
    else
    {
        Edit_SetSel(hwndEdit, dwStart, dwEnd);
        Edit_Scroll(hwndEdit, iLine - Edit_GetFirstVisibleLine(hwndEdit), 0);
    }
    SetWindowRedraw(hwndEdit, TRUE);

    // It may have got a scroll bar
    RedrawWindow(hwndEdit, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME);
}

void CLogPage::_Layout()
{
    RECT rc;
    GetClientRect(_hwnd, &rc);

    int cxMargin = _MapX(CXY_LOGMARGIN);
    int cyMargin = _MapY(CXY_LOGMARGIN);
    int cxButton = _MapX(CX_LOGBUTTON);
    int cyButton = _MapY(CY_LOGBUTTON);
    int yButton = rc.bottom - cyButton;

    // The pane has left some room around us
    MoveWindow(GetDlgItem(_hwnd, IDC_LOGTEXT), 0, 0, rc.right, max(yButton - cyMargin, 0), TRUE);
    MoveWindow(GetDlgItem(_hwnd, IDC_LOGSTATE), 0, yButton + _MapY(3),
               max(rc.right - cxButton - cxMargin, 0), _MapY(8), TRUE);
    MoveWindow(GetDlgItem(_hwnd, IDC_CLEARLOG), rc.right - cxButton, yButton, cxButton, cyButton, TRUE);
}

INT_PTR CLogPage::v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
        EnableThemeDialogTexture(hwnd, ETDT_ENABLETAB);
        SetWindowFont(GetDlgItem(hwnd, IDC_LOGTEXT), g_hfontCode, FALSE);
        Edit_LimitText(GetDlgItem(hwnd, IDC_LOGTEXT), 0);
        return FALSE;       // don't take the focus

    case WM_DESTROY:
        _capture.Stop();
        return TRUE;

    case WM_SIZE:
        _Layout();
        return TRUE;

    case WM_CTLCOLORSTATIC:
        // It is read only, but still something to read
        if (GetDlgCtrlID((HWND)lParam) == IDC_LOGTEXT)
        {
            SetTextColor((HDC)wParam, g_skin.GetColor(SKC_LISTTEXT));
            SetBkColor((HDC)wParam, g_skin.GetColor(SKC_LIST));
            return (INT_PTR)g_skin.GetBrush(SKC_LIST);
        }
        break;

    case WM_TIMER:
        _OnTimer();
        return TRUE;

    case WM_COMMAND:
        if (LOWORD(wParam) == IDC_CLEARLOG)
        {
            SetDlgItemText(hwnd, IDC_LOGTEXT, NULL);
        }
        return TRUE;

    case WM_NEXTDLGCTL:
        // From the edit
        NextTabStop(hwnd, wParam, lParam);
        return TRUE;

    default:
        break;
    }

    return FALSE;
}
