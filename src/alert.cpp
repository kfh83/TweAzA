#include "precomp.h"
#include "alert.h"
#include "resource.h"
#include "skin.h"
#include "skinart.h"
#include "util.h"

// NO Localize
static const TCHAR c_szAlertClass[]   = TEXT("TweAzAAlert");
static const TCHAR c_szTaskbarClass[] = TEXT("Shell_TrayWnd");      // these belong to Explorer
static const TCHAR c_szTrayClass[]    = TEXT("TrayNotifyWnd");

#define IDT_ALERT           1
#define FRAME_DELAY         15      // ms, the system makes that 64 frames per second
#define SLIDE_TIME          500     // ms, for each direction
#define STAY_TIME           4000    // ms

// WARNING!  Must be in the same order as the ALERT_* values
static const struct
{
    UINT    idBitmap;
    UINT    idIcon;
    UINT    idsTitle;
} c_rgAlerts[] =
{
    { IDB_ALERTUPDATES,     IDI_ALERTUPDATES,   IDS_ALERT_UPDATESTITLE },
    { IDB_ALERTDONE,        IDI_ALERTDONE,      IDS_ALERT_DONETITLE },
    { IDB_ALERTFAILED,      IDI_ALERTFAILED,    IDS_ALERT_FAILEDTITLE },
};

C_ASSERT(ARRAYSIZE(c_rgAlerts) == ALERT_MAX);

//
// Layout of what goes on top of our own bitmaps, in their pixels.  The size of the
// window is the one of the bitmap.  A skin can have other ones, see skinart.cpp.
//
#define X_ICON              16
#define Y_ICON              16
#define CX_ICON             48
#define X_TEXT              76
#define Y_TITLE             18
#define CY_TITLEGAP         4
#define CX_TEXTMARGIN       12      // on the right
#define CY_TEXTMARGIN       6       // at the bottom, that is where the frame starts

#define RGB_TEXT            RGB(0, 0, 0)    // goes with the bitmap, not with the system

enum
{
    PHASE_OUT = 0,
    PHASE_STAY,
    PHASE_IN
};

BOOL Alert_IsEnabled()
{
    return !UserOption_Read(SZ_OPTHIDEALERTS, FALSE);
}

void Alert_GetLayout(int cx, int cy, ALERTLAYOUT *pal)
{
    pal->ptIcon.x = X_ICON;
    pal->ptIcon.y = Y_ICON;
    pal->cxIcon   = CX_ICON;
    SetRect(&pal->rcText, X_TEXT, Y_TITLE, cx - CX_TEXTMARGIN, cy - CY_TEXTMARGIN);
    pal->clrTitle = RGB_TEXT;
    pal->clrText  = RGB_TEXT;
}

CAlert::CAlert() : _hwndNotify(NULL), _iAlert(0), _iPhase(PHASE_OUT), _dwPhaseStart(0), _hbm(NULL),
                   _cx(0), _cy(0), _x(0), _yEdge(0), _fDown(FALSE)
{
    ZeroMemory(_rgszWaiting, sizeof(_rgszWaiting));
}

void CAlert::Destroy()
{
    ZeroMemory(_rgszWaiting, sizeof(_rgszWaiting));
    if (_hwnd)
    {
        DestroyWindow(_hwnd);
    }
}

void CAlert::Show(int iAlert, LPCTSTR pszText)
{
    StrCpyN(_rgszWaiting[iAlert], pszText, ARRAYSIZE(_rgszWaiting[iAlert]));
    if (!_hwnd)
    {
        _ShowNext();
    }
}

void CAlert::_ShowNext()
{
    for (int i = 0; i < ALERT_MAX && !_hwnd; i++)
    {
        if (_rgszWaiting[i][0])
        {
            _Start(i);
            _rgszWaiting[i][0] = TEXT('\0');
        }
    }
}

// Failure is nonfatal, it is only an alert
BOOL CAlert::_Start(int iAlert)
{
    if (!_Draw(iAlert))
    {
        return FALSE;
    }

    // n.b. no owner, it would hide the alert when it is minimized
    if (!_CreateWindow(c_szAlertClass, NULL, 0, WS_POPUP, WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                       0, 0, NULL, NULL))
    {
        DeleteObject(_hbm);
        _hbm = NULL;
        return FALSE;
    }
    _iAlert = iAlert;
    _FindPlace();
    _SetPhase(PHASE_OUT);
    return TRUE;
}

//****************************************************************************
//
//  Drawing
//

// Makes _hbm, with everything that is in the window
BOOL CAlert::_Draw(int iAlert)
{
    ASSERT(!_hbm);

    // n.b. the one of the skin still belongs to g_skin
    BITMAP bm;
    ALERTLAYOUT al;
    HBITMAP hbmOwn = NULL;
    HBITMAP hbmBack = g_skin.GetAlert(iAlert, &al);
    if (!hbmBack)
    {
        hbmOwn = (HBITMAP)LoadImage(g_hinst, MAKEINTRESOURCE(c_rgAlerts[iAlert].idBitmap),
                                    IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION);
        hbmBack = hbmOwn;
    }
    if (!hbmBack || !GetObject(hbmBack, sizeof(bm), &bm))
    {
        return FALSE;
    }
    if (hbmOwn)
    {
        Alert_GetLayout(bm.bmWidth, bm.bmHeight, &al);
    }
    _cx = ScaleX(bm.bmWidth);
    _cy = ScaleX(bm.bmHeight);

    HDC hdcScreen = GetDC(NULL);
    HDC hdc = CreateCompatibleDC(hdcScreen);
    HDC hdcBack = CreateCompatibleDC(hdcScreen);
    _hbm = CreateCompatibleBitmap(hdcScreen, _cx, _cy);
    ReleaseDC(NULL, hdcScreen);
    if (hdc && hdcBack && _hbm)
    {
        HGDIOBJ hbmOld = SelectObject(hdc, _hbm);
        HGDIOBJ hbmBackOld = SelectObject(hdcBack, hbmBack);
        SetStretchBltMode(hdc, HALFTONE);
        SetBrushOrgEx(hdc, 0, 0, NULL);
        StretchBlt(hdc, 0, 0, _cx, _cy, hdcBack, 0, 0, bm.bmWidth, bm.bmHeight, SRCCOPY);
        _DrawContents(hdc, iAlert, &al);
        SelectObject(hdcBack, hbmBackOld);
        SelectObject(hdc, hbmOld);
    }
    else if (_hbm)
    {
        DeleteObject(_hbm);
        _hbm = NULL;
    }
    DeleteDC(hdcBack);
    DeleteDC(hdc);
    if (hbmOwn)
    {
        DeleteObject(hbmOwn);
    }
    return _hbm != NULL;
}

void CAlert::_DrawContents(HDC hdc, int iAlert, const ALERTLAYOUT *pal)
{
    int cxIcon = ScaleX(pal->cxIcon);
    HICON hicon;
    if (cxIcon > 0 && SUCCEEDED(Skin_LoadIcon(NULL, c_rgAlerts[iAlert].idIcon, cxIcon, &hicon)))
    {
        DrawIconEx(hdc, ScaleX(pal->ptIcon.x), ScaleX(pal->ptIcon.y), hicon, cxIcon, cxIcon, 0, NULL, DI_NORMAL);
        DestroyIcon(hicon);
    }

    TCHAR szTitle[80];
    LoadString(g_hinst, c_rgAlerts[iAlert].idsTitle, szTitle, ARRAYSIZE(szTitle));
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, pal->clrTitle);

    // n.b. the text starts below the title, the user can have a larger font
    RECT rc = { ScaleX(pal->rcText.left), ScaleX(pal->rcText.top),
                ScaleX(pal->rcText.right), ScaleX(pal->rcText.bottom) };
    HFONT hfontBold = CreateUIFont(TRUE);
    HGDIOBJ hfontOld = SelectObject(hdc, hfontBold ? hfontBold : g_hfontUI);
    rc.top += DrawText(hdc, szTitle, -1, &rc, DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS) + ScaleX(CY_TITLEGAP);
    SelectObject(hdc, g_hfontUI);
    SetTextColor(hdc, pal->clrText);
    DrawText(hdc, _rgszWaiting[iAlert], -1, &rc, DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(hdc, hfontOld);
    if (hfontBold)
    {
        DeleteFont(hfontBold);
    }
}

//***   CAlert::_OnPaint
// NOTES
//  The part that is farthest from the edge comes out first, as if all of it had
//  been behind the taskbar.
void CAlert::_OnPaint()
{
    PAINTSTRUCT ps;
    RECT rc;
    HDC hdc = BeginPaint(_hwnd, &ps);
    HDC hdcMem = CreateCompatibleDC(hdc);
    if (hdcMem)
    {
        HGDIOBJ hbmOld = SelectObject(hdcMem, _hbm);
        GetClientRect(_hwnd, &rc);
        BitBlt(hdc, 0, 0, _cx, rc.bottom, hdcMem, 0, _fDown ? _cy - rc.bottom : 0, SRCCOPY);
        SelectObject(hdcMem, hbmOld);
        DeleteDC(hdcMem);
    }
    EndPaint(_hwnd, &ps);
}

//****************************************************************************
//
//  Sliding
//

// The alert goes into the corner of the work area where the notification area is, so
// it is right above that.  The taskbar can be on any side and on any monitor, and it
// is mirrored for some languages.
void CAlert::_FindPlace()
{
    RECT rc;
    HWND hwndTray = FindWindowEx(FindWindow(c_szTaskbarClass, NULL), NULL, c_szTrayClass, NULL);
    BOOL fTray = hwndTray && GetWindowRect(hwndTray, &rc);
    if (!fTray)
    {
        SetRectEmpty(&rc);
    }

    MONITORINFO mi = { sizeof(mi) };
    GetMonitorInfo(MonitorFromRect(&rc, MONITOR_DEFAULTTOPRIMARY), &mi);
    BOOL fLeft = fTray && rc.left + rc.right < mi.rcMonitor.left + mi.rcMonitor.right;
    _fDown = fTray && rc.top + rc.bottom < mi.rcMonitor.top + mi.rcMonitor.bottom;
    _x = fLeft ? mi.rcWork.left : mi.rcWork.right - _cx;
    _yEdge = _fDown ? mi.rcWork.top : mi.rcWork.bottom;
}

void CAlert::_Slide(int cyVisible)
{
    SetWindowPos(_hwnd, HWND_TOPMOST, _x, _fDown ? _yEdge : _yEdge - cyVisible, _cx, cyVisible,
                 SWP_NOACTIVATE | SWP_NOCOPYBITS | SWP_SHOWWINDOW);
    UpdateWindow(_hwnd);
}

void CAlert::_SetPhase(int iPhase)
{
    _iPhase = iPhase;
    _dwPhaseStart = GetTickCount();
    SetTimer(_hwnd, IDT_ALERT, (iPhase == PHASE_STAY) ? STAY_TIME : FRAME_DELAY, NULL);
}

// The position depends on the time, so it is as fast on a slow computer
void CAlert::_OnTimer()
{
    DWORD dwTime = GetTickCount() - _dwPhaseStart;
    int cyMoved = (dwTime < SLIDE_TIME) ? MulDiv(_cy, dwTime, SLIDE_TIME) : _cy;
    switch (_iPhase)
    {
    case PHASE_OUT:
        _Slide(cyMoved);
        if (cyMoved == _cy)
        {
            _SetPhase(PHASE_STAY);
        }
        break;

    case PHASE_STAY:
        _SetPhase(PHASE_IN);
        break;

    case PHASE_IN:
        if (cyMoved < _cy)
        {
            _Slide(_cy - cyMoved);
        }
        else
        {
            _Close();
        }
        break;
    }
}

void CAlert::_Close()
{
    DestroyWindow(_hwnd);
    _ShowNext();
}

LRESULT CAlert::v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_TIMER:
        _OnTimer();
        return 0;

    case WM_PAINT:
        _OnPaint();
        return 0;

    case WM_ERASEBKGND:
        return TRUE;

    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;

    case WM_LBUTTONUP:
        PostMessage(_hwndNotify, FM_ALERTCLICKED, _iAlert, 0);
        _Close();
        return 0;

    case WM_DESTROY:
        KillTimer(hwnd, IDT_ALERT);
        DeleteObject(_hbm);
        _hbm = NULL;
        return 0;

    default:
        break;
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}
