#include "precomp.h"
#include "about.h"
#include "cwndproc.h"
#include "license.h"
#include "resource.h"
#include "skin.h"
#include "util.h"
#include "version.h"
#include "water.h"

// Where the picture goes, in dialog units
#define X_PICTURE           7
#define Y_PICTURE           34

class CAboutDialog : public CImpDlgProc
{
public:
    CAboutDialog() : _hfontBold(NULL), _hicon(NULL) { }

protected:
    // *** CImpDlgProc override ***
    INT_PTR v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _OnInitDialog();

    CWater      _water;
    HFONT       _hfontBold;
    HICON       _hicon;
};

void CAboutDialog::_OnInitDialog()
{
    TCHAR szFormat[80];
    TCHAR szTitle[120];
    GetDlgItemText(_hwnd, IDC_ABOUTTITLE, szFormat, ARRAYSIZE(szFormat));
    wnsprintf(szTitle, ARRAYSIZE(szTitle), szFormat, TEXT(VERSION_TEXT));
    SetDlgItemText(_hwnd, IDC_ABOUTTITLE, szTitle);

    LOGFONT lf;
    if (GetObject(GetWindowFont(_hwnd), sizeof(lf), &lf))
    {
        lf.lfWeight = FW_BOLD;
        _hfontBold = CreateFontIndirect(&lf);
        SetWindowFont(GetDlgItem(_hwnd, IDC_ABOUTTITLE), _hfontBold, FALSE);
    }

    if (SUCCEEDED(Skin_LoadIcon(NULL, IDI_MAINAPP, GetSystemMetrics(SM_CXICON), &_hicon)))
    {
        SendDlgItemMessage(_hwnd, IDC_ABOUTICON, STM_SETICON, (WPARAM)_hicon, 0);
    }

    // Failure is nonfatal, there is just no picture then
    if (_water.Create(_hwnd, IDB_ABOUT, _MapX(X_PICTURE), _MapY(Y_PICTURE)))
    {
        TCHAR szCredits[1024];
        LoadString(g_hinst, IDS_CREDITS, szCredits, ARRAYSIZE(szCredits));
        _water.SetCredits(szCredits, GetWindowFont(_hwnd));
    }
}

INT_PTR CAboutDialog::v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
        _OnInitDialog();
        return TRUE;

    case WM_DESTROY:
        if (_hfontBold)
        {
            DeleteFont(_hfontBold);
            _hfontBold = NULL;
        }
        if (_hicon)
        {
            DestroyIcon(_hicon);
            _hicon = NULL;
        }
        return TRUE;

    case WM_COMMAND:
        if (LOWORD(wParam) == IDC_LICENSE)
        {
            License_Show(hwnd, NULL);
        }
        else if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)
        {
            EndDialog(hwnd, LOWORD(wParam));
        }
        return TRUE;

    default:
        break;
    }
    return FALSE;
}

void About_Show(HWND hwndOwner)
{
    CAboutDialog dlg;
    dlg.DoModal(hwndOwner, IDD_ABOUT);
}
