#include "precomp.h"
#include "cwndproc.h"
#include "resource.h"
#include "skindlg.h"
#include "util.h"

//***   CImpWndProc::_CreateWindow
// NOTES
//  RegisterClassEx fails harmlessly if the class is already registered, so
//  classes that are used by more than one window don't have to keep track.
HWND CImpWndProc::_CreateWindow(LPCTSTR pszClass, LPCTSTR pszTitle, UINT uClassStyle,
                                DWORD dwStyle, DWORD dwExStyle, int cx, int cy,
                                HWND hwndParent, HMENU hmenu)
{
    ASSERT(_hwnd == NULL);

    WNDCLASSEX wc = { 0 };
    wc.cbSize           = sizeof(wc);
    wc.style            = uClassStyle;
    wc.lpfnWndProc      = s_WndProc;
    wc.hInstance        = g_hinst;
    wc.hIcon            = LoadIcon(g_hinst, MAKEINTRESOURCE(IDI_MAINAPP));
    wc.hCursor          = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground    = (HBRUSH)(COLOR_3DFACE + 1);
    wc.lpszClassName    = pszClass;
    RegisterClassEx(&wc);

    int xy = (dwStyle & WS_CHILD) ? 0 : CW_USEDEFAULT;

    return CreateWindowEx(dwExStyle, pszClass, pszTitle, dwStyle,
                          xy, xy, cx, cy,
                          hwndParent, hmenu, g_hinst, this);
}

LRESULT CALLBACK CImpWndProc::s_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CImpWndProc *pThis;

    if (uMsg == WM_NCCREATE)
    {
        pThis = (CImpWndProc *)((LPCREATESTRUCT)lParam)->lpCreateParams;
        pThis->_hwnd = hwnd;
        SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)pThis);
    }
    else
    {
        // WARNING!  This is NULL for the WM_GETMINMAXINFO sent before WM_NCCREATE
        pThis = (CImpWndProc *)GetWindowLongPtr(hwnd, GWLP_USERDATA);
    }

    if (!pThis)
    {
        return DefWindowProc(hwnd, uMsg, wParam, lParam);
    }

    LRESULT lres = pThis->v_WndProc(hwnd, uMsg, wParam, lParam);

    if (uMsg == WM_NCDESTROY)
    {
        SetWindowLongPtr(hwnd, GWLP_USERDATA, 0);
        pThis->_hwnd = NULL;
    }

    return lres;
}

//****************************************************************************
//
//  CImpDlgProc
//

BOOL CImpDlgProc::Create(HWND hwndParent, UINT idd)
{
    ASSERT(_hwnd == NULL);

    return CreateDialogParam(g_hinst, MAKEINTRESOURCE(idd), hwndParent,
                             s_DlgProc, (LPARAM)this) != NULL;
}

INT_PTR CImpDlgProc::DoModal(HWND hwndOwner, UINT idd)
{
    ASSERT(_hwnd == NULL);

    return DialogBoxParam(g_hinst, MAKEINTRESOURCE(idd), hwndOwner, s_DlgProc, (LPARAM)this);
}

void CImpDlgProc::GetPropSheetPage(PROPSHEETPAGE *ppsp, UINT idd)
{
    ZeroMemory(ppsp, sizeof(*ppsp));
    ppsp->dwSize      = sizeof(*ppsp);
    ppsp->hInstance   = g_hinst;
    ppsp->pszTemplate = MAKEINTRESOURCE(idd);
    ppsp->pfnDlgProc  = s_PageProc;
    ppsp->lParam      = (LPARAM)this;
}

// The only difference to a dialog of our own is what WM_INITDIALOG gets
INT_PTR CALLBACK CImpDlgProc::s_PageProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    if (uMsg == WM_INITDIALOG)
    {
        lParam = ((LPPROPSHEETPAGE)lParam)->lParam;
    }
    return s_DlgProc(hwnd, uMsg, wParam, lParam);
}

INT_PTR CALLBACK CImpDlgProc::s_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CImpDlgProc *pThis;

    if (uMsg == WM_INITDIALOG)
    {
        pThis = (CImpDlgProc *)lParam;
        pThis->_hwnd = hwnd;
        SetWindowLongPtr(hwnd, DWLP_USER, (LONG_PTR)pThis);
        SkinDialog_Init(hwnd);
    }
    else
    {
        // n.b. NULL for WM_SETFONT and friends, which arrive before WM_INITDIALOG
        pThis = (CImpDlgProc *)GetWindowLongPtr(hwnd, DWLP_USER);
    }

    if (!pThis)
    {
        return FALSE;
    }

    INT_PTR iRet = pThis->v_DlgProc(hwnd, uMsg, wParam, lParam);
    if (!iRet && !(GetWindowStyle(hwnd) & WS_CHILD))
    {
        iRet = SkinDialog_GetColor(uMsg, (HDC)wParam);
    }

    if (uMsg == WM_NCDESTROY)
    {
        SetWindowLongPtr(hwnd, DWLP_USER, 0);
        pThis->_hwnd = NULL;
    }

    return iRet;
}

int CImpDlgProc::_MapX(int dlu) const
{
    RECT rc = { 0, 0, dlu, 0 };
    MapDialogRect(_hwnd, &rc);
    return rc.right;
}

int CImpDlgProc::_MapY(int dlu) const
{
    RECT rc = { 0, 0, 0, dlu };
    MapDialogRect(_hwnd, &rc);
    return rc.bottom;
}
