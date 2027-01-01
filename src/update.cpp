#include "precomp.h"
#include "update.h"
#include "cwndproc.h"
#include "file.h"
#include "json.h"
#include "modver.h"
#include "resource.h"
#include "util.h"
#include "version.h"
#include <bcrypt.h>

////////////////////////////////////////////////////////////////////////////
//
// update.cpp
//
// Every release on GitHub has two files, see .github\workflows\setup.yml.  One of them is the
// setup program, and the other one is update.json:
//
//      {
//        "version": "0.9a",
//        "numbers": "0.9.0.0",
//        "size": 10823904,
//        "sha256": "..."
//      }
//
// GitHub always has the one of the latest release at the same address.  Drafts and
// prereleases don't count for that.
//
// The setup program runs as an administrator, so nobody else may get a chance to replace it
// after we have checked it.  That is why it never goes to the folder for temporary files.  It
// takes the place of the one that has installed us, which is in a folder that only
// administrators can write to.  Everybody else gets the web site.
//
////////////////////////////////////////////////////////////////////////////

// NO Localize
#define SZ_RELEASESHOST     L"github.com"
#define SZ_RELEASES         L"/kfh83/TweAzA/releases"
static const WCHAR c_wzCheckPath[] = SZ_RELEASES L"/latest/download/update.json";
static const WCHAR c_wzSetupPath[] = SZ_RELEASES L"/download/v%s/TweAzA_Setup.exe";
static const WCHAR c_wzPageUrl[]   = L"https://" SZ_RELEASESHOST SZ_RELEASES L"/tag/v%s";

// NO Localize: our setup program leaves its own path here, only an administrator can do that.
// Never look for it in our own folder, somebody may have copied us to one with other files.
#define SZ_SETUPKEY         TEXT("SOFTWARE\\TweAzA")
#define SZ_SETUPVALUE       TEXT("Setup")
#define SZ_SETUPARGUMENTS   TEXT("/UPDATE")

#define AUM_CHECK           (WM_APP + 1)    // both are from Download_Start
#define AUM_SETUP           (WM_APP + 2)

#define CVERSIONNUMBERS     4
#define CB_SHA256           32

static const int c_rgiVersion[] = { VERSION_NUMBERS };
C_ASSERT(ARRAYSIZE(c_rgiVersion) == CVERSIONNUMBERS);

//****************************************************************************
//
//  Checking
//

UINT Update_Check(HWND hwndNotify, UINT uMsg)
{
    return Download_Start(hwndNotify, uMsg, SZ_RELEASESHOST, c_wzCheckPath);
}

static BOOL _IsNewer(LPCTSTR pszNumbers)
{
    for (int i = 0; i < CVERSIONNUMBERS; i++)
    {
        int iNumber = StrToInt(pszNumbers);
        if (iNumber != c_rgiVersion[i])
        {
            return iNumber > c_rgiVersion[i];
        }
        pszNumbers += StrCSpn(pszNumbers, TEXT("."));
        if (*pszNumbers)
        {
            pszNumbers++;
        }
    }
    return FALSE;
}

int Update_Read(const DOWNLOAD *pdl, APPUPDATE *pau)
{
    if (!pdl->pch)
    {
        return AU_FAILED;
    }

    APPUPDATE au = { 0 };
    TCHAR szNumbers[40];
    TCHAR szSize[20];
    TCHAR szName[40];
    szNumbers[0] = szSize[0] = TEXT('\0');

    CJsonReader json(pdl->pch, pdl->cch);
    json.BeginObject();
    while (json.NextMember(szName, ARRAYSIZE(szName)))
    {
        // NO Localize
        if (StrCmp(szName, TEXT("version")) == 0)
        {
            json.ReadValue(au.szVersion, ARRAYSIZE(au.szVersion));
        }
        else if (StrCmp(szName, TEXT("numbers")) == 0)
        {
            json.ReadValue(szNumbers, ARRAYSIZE(szNumbers));
        }
        else if (StrCmp(szName, TEXT("size")) == 0)
        {
            json.ReadValue(szSize, ARRAYSIZE(szSize));
        }
        else if (StrCmp(szName, TEXT("sha256")) == 0)
        {
            json.ReadValue(au.szHash, ARRAYSIZE(au.szHash));
        }
        else
        {
            json.Skip();
        }
    }

    // n.b. the version becomes a part of addresses
    au.cbSetup = StrToInt(szSize);
    if (!json.IsValid() || !ModVersion_IsValid(au.szVersion) || !szNumbers[0] || au.cbSetup == 0 ||
        lstrlen(au.szHash) != 2 * CB_SHA256)
    {
        return AU_FAILED;
    }
    if (!_IsNewer(szNumbers))
    {
        return AU_NONE;
    }
    *pau = au;
    return AU_AVAILABLE;
}

BOOL Update_IsSkipped(const APPUPDATE *pau)
{
    TCHAR szSkipped[40];
    UserOption_ReadText(SZ_OPTSKIPUPDATE, szSkipped, ARRAYSIZE(szSkipped));
    return StrCmp(szSkipped, pau->szVersion) == 0;
}

//****************************************************************************
//
//  Setup program
//

BOOL Update_GetSetupPath(LPTSTR pszPath)
{
    HKEY hkey;
    if (RegOpenKeyEx(HKEY_LOCAL_MACHINE, SZ_SETUPKEY, 0, KEY_READ | KEY_WOW64_64KEY, &hkey) != ERROR_SUCCESS)
    {
        return FALSE;
    }
    DWORD cb = MAX_PATH * sizeof(TCHAR);
    BOOL fRet = RegGetValue(hkey, NULL, SZ_SETUPVALUE, RRF_RT_REG_SZ, NULL, pszPath, &cb) == ERROR_SUCCESS &&
                !PathIsRelative(pszPath) && PathFileExists(pszPath);
    RegCloseKey(hkey);
    return fRet;
}

// Not if we are a copy in some other folder, the user would still have the old one after it
static BOOL _CanInstall(LPTSTR pszSetup)
{
    TCHAR szProgram[MAX_PATH];
    TCHAR szFolder[MAX_PATH];
    DWORD cch = GetModuleFileName(NULL, szProgram, ARRAYSIZE(szProgram));
    if (cch == 0 || cch >= ARRAYSIZE(szProgram) || !IsUserAnAdmin() || !Update_GetSetupPath(pszSetup))
    {
        return FALSE;
    }
    StrCpyN(szFolder, pszSetup, ARRAYSIZE(szFolder));
    PathRemoveFileSpec(szFolder);
    PathRemoveFileSpec(szProgram);
    return StrCmpI(szFolder, szProgram) == 0;
}

static BOOL _GetHash(const char *pch, UINT cch, LPTSTR pszHash, int cchHash)
{
    BCRYPT_ALG_HANDLE halg;
    BYTE rgb[CB_SHA256];
    BOOL fRet = FALSE;
    if (BCryptOpenAlgorithmProvider(&halg, BCRYPT_SHA256_ALGORITHM, NULL, 0) >= 0)
    {
        BCRYPT_HASH_HANDLE hhash;
        if (BCryptCreateHash(halg, &hhash, NULL, 0, NULL, 0, 0) >= 0)
        {
            fRet = BCryptHashData(hhash, (PUCHAR)pch, cch, 0) >= 0 &&
                   BCryptFinishHash(hhash, rgb, sizeof(rgb), 0) >= 0;
            BCryptDestroyHash(hhash);
        }
        BCryptCloseAlgorithmProvider(halg, 0);
    }
    for (int i = 0; i < CB_SHA256 && fRet; i++)
    {
        wnsprintf(&pszHash[2 * i], cchHash - 2 * i, TEXT("%02x"), rgb[i]);
    }
    return fRet;
}

static BOOL _IsSetup(const APPUPDATE *pau, const DOWNLOAD *pdl)
{
    TCHAR szHash[2 * CB_SHA256 + 1];
    return pdl->cch == pau->cbSetup && _GetHash(pdl->pch, pdl->cch, szHash, ARRAYSIZE(szHash)) &&
           StrCmpI(szHash, pau->szHash) == 0;
}

//****************************************************************************
//
//  CUpdateDialog
//

class CUpdateDialog : public CImpDlgProc
{
public:
    CUpdateDialog(const APPUPDATE *pau);

protected:
    enum
    {
        US_WAITING = 0,             // for a download
        US_ASKING,
        US_DONE                     // there is nothing left to do but to close it
    };

    // *** CImpDlgProc override ***
    INT_PTR v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _OnInitDialog();
    void _OnDestroy();
    void _SetState(int iState, UINT idsFormat, LPCTSTR psz1, LPCTSTR psz2);
    void _Ask();
    void _OnCheck(DOWNLOAD *pdl);
    void _OnYes();
    void _OnSetup(DOWNLOAD *pdl);
    void _OnCancel();
    void _ShowPage();

    BOOL        _fFound;            // _au is good
    BOOL        _fByUser;           // who wanted to know about it
    APPUPDATE   _au;
    int         _iState;            // US_*
    TCHAR       _szSetup[MAX_PATH]; // empty if we can't install it
};

CUpdateDialog::CUpdateDialog(const APPUPDATE *pau) : _fFound(pau != NULL), _fByUser(pau == NULL),
                                                     _iState(US_WAITING)
{
    ZeroMemory(&_au, sizeof(_au));
    if (pau)
    {
        _au = *pau;
    }
    _szSetup[0] = TEXT('\0');
}

void CUpdateDialog::_OnInitDialog()
{
    SendDlgItemMessage(_hwnd, IDC_UPDATEPROGRESS, PBM_SETMARQUEE, TRUE, 0);
    if (_fFound)
    {
        _Ask();
    }
    else if (Update_Check(_hwnd, AUM_CHECK))
    {
        _SetState(US_WAITING, IDS_UPDATE_CHECKING, NULL, NULL);
    }
    else
    {
        _SetState(US_DONE, IDS_UPDATE_NOTCHECKED, NULL, NULL);
    }
}

void CUpdateDialog::_OnDestroy()
{
    // Nobody is going to get to these otherwise
    MSG msg;
    while (PeekMessage(&msg, _hwnd, AUM_CHECK, AUM_SETUP, PM_REMOVE))
    {
        Download_Free((DOWNLOAD *)msg.lParam);
    }
}

// The last two go into the text
void CUpdateDialog::_SetState(int iState, UINT idsFormat, LPCTSTR psz1, LPCTSTR psz2)
{
    TCHAR szFormat[256];
    TCHAR szText[640];
    _iState = iState;
    LoadString(g_hinst, idsFormat, szFormat, ARRAYSIZE(szFormat));
    wnsprintf(szText, ARRAYSIZE(szText), szFormat, psz1, psz2);
    SetDlgItemText(_hwnd, IDC_UPDATETEXT, szText);

    // WARNING!  Must be in the same order as the US_* values
    static const UINT c_rgidsCancel[] = { IDS_UPDATE_CANCEL, IDS_UPDATE_NO, IDS_UPDATE_CLOSE };
    TCHAR szCancel[40];
    LoadString(g_hinst, c_rgidsCancel[iState], szCancel, ARRAYSIZE(szCancel));
    SetDlgItemText(_hwnd, IDCANCEL, szCancel);

    // n.b. the focus can't stay on something that is about to go away
    SendMessage(_hwnd, WM_NEXTDLGCTL, (WPARAM)GetDlgItem(_hwnd, IDCANCEL), TRUE);
    static const int c_rgidAsking[] = { IDC_UPDATESKIP, IDC_UPDATEPAGE, IDOK };
    for (int i = 0; i < ARRAYSIZE(c_rgidAsking); i++)
    {
        ShowWindow(GetDlgItem(_hwnd, c_rgidAsking[i]), (iState == US_ASKING) ? SW_SHOW : SW_HIDE);
    }
    ShowWindow(GetDlgItem(_hwnd, IDC_UPDATEPROGRESS), (iState == US_WAITING) ? SW_SHOW : SW_HIDE);
}

void CUpdateDialog::_Ask()
{
    if (!_CanInstall(_szSetup))
    {
        _szSetup[0] = TEXT('\0');
    }
    _SetState(US_ASKING, _szSetup[0] ? IDS_UPDATE_INSTALL : IDS_UPDATE_GET, _au.szVersion, TEXT(VERSION_TEXT));
    CheckDlgButton(_hwnd, IDC_UPDATESKIP, Update_IsSkipped(&_au) ? BST_CHECKED : BST_UNCHECKED);

    // If this comes up by itself the user may be typing something else
    if (_fByUser)
    {
        SendMessage(_hwnd, WM_NEXTDLGCTL, (WPARAM)GetDlgItem(_hwnd, IDOK), TRUE);
    }
}

void CUpdateDialog::_OnCheck(DOWNLOAD *pdl)
{
    switch (Update_Read(pdl, &_au))
    {
    case AU_AVAILABLE:
        _Ask();
        break;

    case AU_NONE:
        _SetState(US_DONE, IDS_UPDATE_LATEST, TEXT(VERSION_TEXT), NULL);
        break;

    default:
        _SetState(US_DONE, IDS_UPDATE_NOTCHECKED, NULL, NULL);
        break;
    }
    Download_Free(pdl);
}

void CUpdateDialog::_OnYes()
{
    if (!_szSetup[0])
    {
        _ShowPage();
        EndDialog(_hwnd, IDCANCEL);
        return;
    }

    WCHAR wzPath[256];
    wnsprintfW(wzPath, ARRAYSIZE(wzPath), c_wzSetupPath, _au.szVersion);
    if (Download_Start(_hwnd, AUM_SETUP, SZ_RELEASESHOST, wzPath))
    {
        _SetState(US_WAITING, IDS_UPDATE_DOWNLOADING, _au.szVersion, NULL);
    }
    else
    {
        _SetState(US_DONE, IDS_UPDATE_NOTDOWNLOADED, NULL, NULL);
    }
}

void CUpdateDialog::_OnSetup(DOWNLOAD *pdl)
{
    if (!pdl->pch)
    {
        _SetState(US_DONE, IDS_UPDATE_NOTDOWNLOADED, NULL, NULL);
    }
    else if (!_IsSetup(&_au, pdl))
    {
        _SetState(US_DONE, IDS_UPDATE_DAMAGED, NULL, NULL);
    }
    else
    {
        LONG lRet = SaveFile(_szSetup, pdl->pch, pdl->cch);
        if (lRet == ERROR_SUCCESS &&
            (INT_PTR)ShellExecute(_hwnd, NULL, _szSetup, SZ_SETUPARGUMENTS, NULL, SW_SHOWNORMAL) <= 32)
        {
            lRet = GetLastError();
        }
        if (lRet == ERROR_SUCCESS)
        {
            EndDialog(_hwnd, IDOK);
        }
        else
        {
            TCHAR szError[256];
            FormatError(lRet, szError, ARRAYSIZE(szError));
            _SetState(US_DONE, IDS_UPDATE_NOTINSTALLED, szError, NULL);
        }
    }
    Download_Free(pdl);
}

// The download goes on if there is one, but nobody gets the file
void CUpdateDialog::_OnCancel()
{
    if (_iState == US_ASKING)
    {
        BOOL fSkip = IsDlgButtonChecked(_hwnd, IDC_UPDATESKIP) == BST_CHECKED;
        if (fSkip != Update_IsSkipped(&_au))
        {
            UserOption_WriteText(SZ_OPTSKIPUPDATE, fSkip ? _au.szVersion : TEXT(""));
        }
    }
    EndDialog(_hwnd, IDCANCEL);
}

void CUpdateDialog::_ShowPage()
{
    WCHAR wzUrl[256];
    wnsprintfW(wzUrl, ARRAYSIZE(wzUrl), c_wzPageUrl, _au.szVersion);
    ShellExecuteW(_hwnd, NULL, wzUrl, NULL, NULL, SW_SHOWNORMAL);
}

INT_PTR CUpdateDialog::v_DlgProc(HWND, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
        _OnInitDialog();
        return FALSE;               // _SetState has set the focus

    case WM_DESTROY:
        _OnDestroy();
        return TRUE;

    case AUM_CHECK:
        _OnCheck((DOWNLOAD *)lParam);
        return TRUE;

    case AUM_SETUP:
        _OnSetup((DOWNLOAD *)lParam);
        return TRUE;

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDOK:
            if (_iState == US_ASKING)
            {
                _OnYes();
            }
            break;

        case IDCANCEL:
            _OnCancel();
            break;

        case IDC_UPDATEPAGE:
            _ShowPage();
            break;

        default:
            break;
        }
        return TRUE;

    default:
        break;
    }
    return FALSE;
}

BOOL Update_Show(HWND hwndOwner, const APPUPDATE *pau)
{
    CUpdateDialog dlg(pau);
    return dlg.DoModal(hwndOwner, IDD_UPDATE) == IDOK;
}
