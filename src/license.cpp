#include "precomp.h"
#include "license.h"
#include "cwndproc.h"
#include "modfile.h"
#include "resource.h"
#include "skin.h"
#include "util.h"

// NO Localize: between two files
static const WCHAR c_wzSeparator[] = L"\r\n\r\n----------------------------------------\r\n\r\n";

class CLicenseDialog : public CImpDlgProc
{
public:
    CLicenseDialog(LPCTSTR pszSkin) : _pszSkin(pszSkin) { }

protected:
    // *** CImpDlgProc override ***
    INT_PTR v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _OnInitDialog();
    void _AddText(LPCWSTR pwz);
    void _AddSource(const MODSOURCE *pms);
    void _AddResource(UINT idText);
    void _AddString(UINT ids);
    void _AddOwn();
    void _AddIcons();
    void _AddSkin();

    LPCTSTR     _pszSkin;           // see License_Show
};

// All of these add something to the end of the text
void CLicenseDialog::_AddText(LPCWSTR pwz)
{
    HWND hwndText = GetDlgItem(_hwnd, IDC_LICENSETEXT);
    int cch = GetWindowTextLength(hwndText);
    Edit_SetSel(hwndText, cch, cch);
    SendMessageW(hwndText, EM_REPLACESEL, FALSE, (LPARAM)pwz);
}

void CLicenseDialog::_AddSource(const MODSOURCE *pms)
{
    LPWSTR pwz = ModSource_GetText(pms);
    if (pwz)
    {
        _AddText(pwz);
        LocalFree(pwz);
    }
}

void CLicenseDialog::_AddResource(UINT idText)
{
    // n.b. nobody has to free this
    HRSRC hrsrc = FindResource(NULL, MAKEINTRESOURCE(idText), RT_RCDATA);
    HGLOBAL hres = hrsrc ? LoadResource(NULL, hrsrc) : NULL;
    if (hres)
    {
        MODSOURCE ms = { NULL, (char *)LockResource(hres), SizeofResource(NULL, hrsrc) };
        _AddSource(&ms);
    }
}

void CLicenseDialog::_AddString(UINT ids)
{
    WCHAR wzText[512];
    LoadStringW(g_hinst, ids, wzText, ARRAYSIZE(wzText));
    _AddText(wzText);
}

// All of the others say that they have to come along
void CLicenseDialog::_AddOwn()
{
    _AddResource(IDR_LICENSE);
    _AddString(IDS_LICENSEMD4C);
    _AddResource(IDR_LICENSEMD4C);
    _AddString(IDS_LICENSEICONS);
    _AddIcons();
}

void CLicenseDialog::_AddIcons()
{
    _AddResource(IDR_ICONSNOTICE);
    _AddText(c_wzSeparator);
    _AddResource(IDR_ICONSCHANGES);
    _AddText(c_wzSeparator);
    _AddResource(IDR_ICONSLICENSE);
}

void CLicenseDialog::_AddSkin()
{
    TCHAR szPath[MAX_PATH];
    for (int i = 0; Skin_GetLicenseFile(_pszSkin, i, szPath); i++)
    {
        MODSOURCE ms;
        if (i > 0)
        {
            _AddText(c_wzSeparator);
        }
        if (ModFile_Load(szPath, &ms) == 0)
        {
            _AddSource(&ms);
            LocalFree(ms.pch);
        }
    }
}

void CLicenseDialog::_OnInitDialog()
{
    HWND hwndText = GetDlgItem(_hwnd, IDC_LICENSETEXT);
    Edit_LimitText(hwndText, 0);
    if (!_pszSkin)
    {
        _AddOwn();
    }
    else if (_pszSkin[0])
    {
        _AddSkin();
    }
    else
    {
        _AddIcons();
    }

    // Back to the start, and the edit would select all of it if it had the focus
    Edit_SetSel(hwndText, 0, 0);
    Edit_ScrollCaret(hwndText);
    SetFocus(GetDlgItem(_hwnd, IDCANCEL));
}

INT_PTR CLicenseDialog::v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
        _OnInitDialog();
        return FALSE;

    case WM_COMMAND:
        if (LOWORD(wParam) == IDCANCEL)
        {
            EndDialog(hwnd, IDCANCEL);
        }
        return TRUE;

    default:
        break;
    }
    return FALSE;
}

void License_Show(HWND hwndOwner, LPCTSTR pszSkin)
{
    CLicenseDialog dlg(pszSkin);
    dlg.DoModal(hwndOwner, IDD_LICENSE);
}
