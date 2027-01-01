#include "precomp.h"
#include "skindlg.h"
#include "columns.h"
#include "skinart.h"
#include "util.h"

////////////////////////////////////////////////////////////////////////////
//
// skindlg.cpp
//
// Unlike the main window, a dialog keeps its non-client area.  Everybody who puts
// something into a dialog counts from the corner of the client area, and property sheets
// do that too.  So the frame of the skin goes where the one of the system would be, and
// the window gets another size when that isn't as wide.
//
////////////////////////////////////////////////////////////////////////////

#define CX_TITLEMARGIN      3       // behind the place for an icon, which dialogs don't have

// Not in the SDK.  They draw parts of the system's own title bar.
#define WM_NCUAHDRAWCAPTION 0x00AE
#define WM_NCUAHDRAWFRAME   0x00AF

typedef struct tagSKINDIALOG
{
    HWND    hwnd;
    BOOL    fColors;                // nobody else takes care of the colors
    BOOL    fFramed;                // it has the frame of the skin right now
    BOOL    fActive;
    BOOL    fHot;                   // the mouse is over the close button
    BOOL    fPressed;
} SKINDIALOG;

static HHOOK s_hhookMessageBox = NULL;

//****************************************************************************
//
//  Frame
//

// In window coordinates, same as everything else here
static void _GetFrameRect(HWND hwnd, RECT *prc)
{
    GetWindowRect(hwnd, prc);
    OffsetRect(prc, -prc->left, -prc->top);
}

// A message box with Yes and No can't be closed without one of them
static BOOL _CanClose(HWND hwnd)
{
    UINT uState = GetMenuState(GetSystemMenu(hwnd, FALSE), SC_CLOSE, MF_BYCOMMAND);
    return uState != (UINT)-1 && !(uState & (MF_GRAYED | MF_DISABLED));
}

static BOOL _IsOnClose(HWND hwnd, POINT ptScreen)
{
    RECT rcWindow;
    RECT rcFrame;
    RECT rc;
    GetWindowRect(hwnd, &rcWindow);
    _GetFrameRect(hwnd, &rcFrame);
    g_skin.GetDialogCloseRect(&rcFrame, &rc);
    OffsetRect(&rc, rcWindow.left, rcWindow.top);
    return PtInRect(&rc, ptScreen);
}

static void _DrawCaption(const SKINDIALOG *psd, HDC hdc, const RECT *prcFrame)
{
    g_skin.DrawFrame(hdc, prcFrame, FALSE, TRUE);
    g_skin.DrawDialogClose(hdc, !_CanClose(psd->hwnd) ? SKBS_DISABLED :
                                (psd->fHot && psd->fPressed) ? SKBS_DOWN :
                                (psd->fHot || psd->fPressed) ? SKBS_HOVER :
                                psd->fActive ? SKBS_NORMAL : SKBS_INACTIVE, prcFrame);

    TCHAR szTitle[160];
    RECT rcMargins;
    RECT rcClose;
    POINT ptIcon;
    POINT ptTitle;
    GetWindowText(psd->hwnd, szTitle, ARRAYSIZE(szTitle));
    g_skin.GetFrameMargins(&rcMargins);
    g_skin.GetDialogCloseRect(prcFrame, &rcClose);
    g_skin.GetIconPos(&ptIcon);
    g_skin.GetTitlePos(&ptTitle);

    RECT rc = { ptIcon.x + ScaleX(CX_TITLEMARGIN), ptTitle.y, rcClose.left, rcMargins.top };
    HFONT hfontOld = SelectFont(hdc, g_hfontUI);
    COLORREF clrOld = SetTextColor(hdc, g_skin.GetColor(psd->fActive ? SKC_TITLE : SKC_TITLEINACTIVE));
    int iBkModeOld = SetBkMode(hdc, TRANSPARENT);
    DrawText(hdc, szTitle, -1, &rc, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SetBkMode(hdc, iBkModeOld);
    SetTextColor(hdc, clrOld);
    SelectFont(hdc, hfontOld);
}

static void _DrawFrame(const SKINDIALOG *psd)
{
    HDC hdc = GetWindowDC(psd->hwnd);
    if (!hdc)
    {
        return;
    }

    RECT rcFrame;
    RECT rcMargins;
    _GetFrameRect(psd->hwnd, &rcFrame);
    g_skin.GetFrameMargins(&rcMargins);

    // Off screen, o.w. the text blinks when the mouse goes over the button.  n.b. this can't
    // be BeginBufferedPaint, that one leaves out the last pixels on the right.  It takes the
    // size of the client area for the one of the window.
    RECT rcCaption = rcFrame;
    rcCaption.bottom = rcMargins.top;
    HDC hdcBuffer = CreateCompatibleDC(hdc);
    HBITMAP hbm = hdcBuffer ? CreateCompatibleBitmap(hdc, rcCaption.right, rcCaption.bottom) : NULL;
    if (hbm)
    {
        HBITMAP hbmOld = SelectBitmap(hdcBuffer, hbm);
        _DrawCaption(psd, hdcBuffer, &rcFrame);
        BitBlt(hdc, 0, 0, rcCaption.right, rcCaption.bottom, hdcBuffer, 0, 0, SRCCOPY);
        SelectBitmap(hdcBuffer, hbmOld);
        DeleteBitmap(hbm);
    }
    else
    {
        _DrawCaption(psd, hdc, &rcFrame);
    }
    if (hdcBuffer)
    {
        DeleteDC(hdcBuffer);
    }

    ExcludeClipRect(hdc, rcCaption.left, rcCaption.top, rcCaption.right, rcCaption.bottom);
    ExcludeClipRect(hdc, rcMargins.left, rcMargins.top, rcFrame.right - rcMargins.right,
                    rcFrame.bottom - rcMargins.bottom);
    g_skin.DrawFrame(hdc, &rcFrame, TRUE, TRUE);
    ReleaseDC(psd->hwnd, hdc);
}

// n.b. there is one even if the corners aren't round.  The system doesn't draw its own
// frame over ours then.
static void _UpdateRegion(const SKINDIALOG *psd)
{
    RECT rc;
    _GetFrameRect(psd->hwnd, &rc);
    int iCorner = g_skin.GetRoundCorner();
    HRGN hrgn = (iCorner > 0) ? CreateRoundRectRgn(0, 0, rc.right + 1, rc.bottom + 1, iCorner, iCorner) :
                                CreateRectRgnIndirect(&rc);
    SetWindowRgn(psd->hwnd, hrgn, TRUE);    // takes over hrgn
}

// Changes between our frame and the one of the system.  The client area keeps its size,
// and the middle of the window stays where it is.
static void _UpdateFrame(SKINDIALOG *psd)
{
    HWND hwnd = psd->hwnd;
    BOOL fFramed = g_skin.HasGroup(SKG_FRAME);
    if (!fFramed && !psd->fFramed)
    {
        return;
    }

    RECT rcWindow;
    RECT rc;
    GetWindowRect(hwnd, &rcWindow);
    GetClientRect(hwnd, &rc);
    if (fFramed)
    {
        RECT rcMargins;
        g_skin.GetFrameMargins(&rcMargins);
        rc.right  += rcMargins.left + rcMargins.right;
        rc.bottom += rcMargins.top + rcMargins.bottom;
    }
    else
    {
        AdjustWindowRectEx(&rc, GetWindowStyle(hwnd), FALSE, GetWindowExStyle(hwnd));
    }

    psd->fFramed = fFramed;
    psd->fHot = psd->fPressed = FALSE;
    int cx = rc.right - rc.left;
    int cy = rc.bottom - rc.top;
    SetWindowPos(hwnd, NULL, (rcWindow.left + rcWindow.right - cx) / 2,
                 (rcWindow.top + rcWindow.bottom - cy) / 2, cx, cy,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    if (fFramed)
    {
        _UpdateRegion(psd);
    }
    else
    {
        // WARNING!  Not before the window has the frame of the system again.  O.w. the
        // visual style gives it a region too, and DWM never draws the frame of a window
        // that has one.
        SetWindowRgn(hwnd, NULL, TRUE);
    }
}

static LRESULT _HitTest(HWND hwnd, POINT ptScreen)
{
    if (_IsOnClose(hwnd, ptScreen))
    {
        return HTCLOSE;
    }

    RECT rc;
    POINT pt = ptScreen;
    GetClientRect(hwnd, &rc);
    ScreenToClient(hwnd, &pt);
    return PtInRect(&rc, pt) ? HTCLIENT : (pt.y < 0) ? HTCAPTION : HTBORDER;
}

static void _SetHot(SKINDIALOG *psd, BOOL fHot)
{
    if (fHot != psd->fHot)
    {
        psd->fHot = fHot;
        _DrawFrame(psd);
    }
}

// These draw the title bar right away, but not if the window is hidden
static LRESULT _DefProcWithoutCaption(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    DWORD dwStyle = GetWindowStyle(hwnd);
    SetWindowLongPtr(hwnd, GWL_STYLE, dwStyle & ~WS_VISIBLE);
    LRESULT lres = DefSubclassProc(hwnd, uMsg, wParam, lParam);
    SetWindowLongPtr(hwnd, GWL_STYLE, dwStyle);
    return lres;
}

//***   _OnFrameMessage
// NOTES
//  Only with a frame from the skin.  Returns TRUE if nobody else has to do anything about
//  the message.
static BOOL _OnFrameMessage(SKINDIALOG *psd, UINT uMsg, WPARAM wParam, LPARAM lParam, LRESULT *plres)
{
    HWND hwnd = psd->hwnd;
    POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
    *plres = 0;

    switch (uMsg)
    {
    case WM_NCCALCSIZE:
        {
            RECT *prc = wParam ? &((NCCALCSIZE_PARAMS *)lParam)->rgrc[0] : (RECT *)lParam;
            RECT rcMargins;
            g_skin.GetFrameMargins(&rcMargins);
            prc->left   += rcMargins.left;
            prc->top    += rcMargins.top;
            prc->right  -= rcMargins.right;
            prc->bottom -= rcMargins.bottom;
        }
        return TRUE;

    case WM_NCPAINT:
    case WM_NCUAHDRAWCAPTION:
    case WM_NCUAHDRAWFRAME:
        _DrawFrame(psd);
        return TRUE;

    case WM_NCACTIVATE:
        psd->fActive = (BOOL)wParam;

        // With -1 it doesn't draw the title bar
        *plres = DefSubclassProc(hwnd, uMsg, wParam, -1);
        _DrawFrame(psd);
        return TRUE;

    case WM_SETTEXT:
    case WM_SETICON:
        if (!IsWindowVisible(hwnd))
        {
            break;
        }
        *plres = _DefProcWithoutCaption(hwnd, uMsg, wParam, lParam);
        _DrawFrame(psd);
        return TRUE;

    case WM_NCHITTEST:
        *plres = _HitTest(hwnd, pt);
        return TRUE;

    case WM_NCMOUSEMOVE:
        _SetHot(psd, wParam == HTCLOSE && _CanClose(hwnd));
        if (psd->fHot)
        {
            TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE | TME_NONCLIENT, hwnd, 0 };
            TrackMouseEvent(&tme);
        }
        return TRUE;

    case WM_NCMOUSELEAVE:
        _SetHot(psd, FALSE);
        return TRUE;

    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        if (wParam != HTCLOSE)
        {
            break;
        }
        if (_CanClose(hwnd))
        {
            SetActiveWindow(hwnd);
            SetCapture(hwnd);
            psd->fHot = psd->fPressed = TRUE;
            _DrawFrame(psd);
        }
        return TRUE;

    case WM_MOUSEMOVE:
        if (!psd->fPressed)
        {
            break;
        }
        ClientToScreen(hwnd, &pt);
        _SetHot(psd, _IsOnClose(hwnd, pt));
        return TRUE;

    case WM_LBUTTONUP:
        if (!psd->fPressed)
        {
            break;
        }
        ReleaseCapture();       // n.b. this takes care of fPressed
        ClientToScreen(hwnd, &pt);
        if (_IsOnClose(hwnd, pt))
        {
            PostMessage(hwnd, WM_SYSCOMMAND, SC_CLOSE, 0);
        }
        return TRUE;

    case WM_CAPTURECHANGED:
        if (psd->fPressed)
        {
            psd->fHot = psd->fPressed = FALSE;
            _DrawFrame(psd);
        }
        break;

    case WM_SIZE:
        _UpdateRegion(psd);
        break;

    default:
        break;
    }
    return FALSE;
}

//****************************************************************************
//
//  Tabs
//

// Everything in the row of tabs that isn't a tab
static void _DrawTabRow(HWND hwndTabs, HDC hdc)
{
    // n.b. there can be more than one of them, and then the last tab isn't always the lowest
    RECT rcRow;
    GetClientRect(hwndTabs, &rcRow);
    rcRow.bottom = 0;
    int iSaved = SaveDC(hdc);
    for (int i = TabCtrl_GetItemCount(hwndTabs) - 1; i >= 0; i--)
    {
        RECT rc;
        TabCtrl_GetItemRect(hwndTabs, i, &rc);
        rcRow.bottom = max(rcRow.bottom, rc.bottom);
        if (i == TabCtrl_GetCurSel(hwndTabs))
        {
            // This one is a bit larger than the others
            InflateRect(&rc, GetSystemMetrics(SM_CXEDGE), GetSystemMetrics(SM_CYEDGE));
        }
        ExcludeClipRect(hdc, rc.left, rc.top, rc.right, rc.bottom);
    }
    FillRect(hdc, &rcRow, g_skin.GetBrush(SKC_PANE));
    RestoreDC(hdc, iSaved);
}

// The tab control doesn't ask anybody what is behind its tabs
static LRESULT CALLBACK _TabsProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
                                  UINT_PTR uIdSubclass, DWORD_PTR)
{
    switch (uMsg)
    {
    case WM_PAINT:
        if (g_skin.IsColorSet(SKC_PANE))
        {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (hdc)
            {
                // n.b. it doesn't call BeginPaint if it gets a DC
                DefSubclassProc(hwnd, uMsg, (WPARAM)hdc, 0);
                _DrawTabRow(hwnd, hdc);
                EndPaint(hwnd, &ps);
            }
            return 0;
        }
        break;

    case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, _TabsProc, uIdSubclass);
        break;

    default:
        break;
    }
    return DefSubclassProc(hwnd, uMsg, wParam, lParam);
}

void SkinTabs_Attach(HWND hwndTabs)
{
    SetWindowSubclass(hwndTabs, _TabsProc, 0, 0);
}

//****************************************************************************
//
//  Colors
//

INT_PTR SkinDialog_GetColor(UINT uMsg, HDC hdc)
{
    if ((uMsg != WM_CTLCOLORDLG && uMsg != WM_CTLCOLORSTATIC && uMsg != WM_CTLCOLORBTN) ||
        (!g_skin.IsColorSet(SKC_PANE) && !g_skin.IsColorSet(SKC_PANETEXT)))
    {
        return 0;
    }
    SetTextColor(hdc, g_skin.GetColor(SKC_PANETEXT));
    SetBkColor(hdc, g_skin.GetColor(SKC_PANE));
    return (INT_PTR)g_skin.GetBrush(SKC_PANE);
}

static BOOL CALLBACK _InitControlProc(HWND hwnd, LPARAM)
{
    TCHAR szClass[40];
    GetClassName(hwnd, szClass, ARRAYSIZE(szClass));
    if (StrCmpI(szClass, WC_LISTVIEW) == 0)
    {
        ListColumns_AttachSkin(hwnd);
    }
    else if (StrCmpI(szClass, WC_TABCONTROL) == 0)
    {
        SkinTabs_Attach(hwnd);
    }
    else if (StrCmpI(szClass, WC_EDIT) == 0 && (GetWindowStyle(hwnd) & ES_MULTILINE))
    {
        Edit_HideScrollBars(hwnd);
    }
    else if (StrCmpI(szClass, WC_BUTTON) == 0 && !(GetWindowStyle(GetParent(hwnd)) & WS_CHILD))
    {
        // The visual style would draw the text of these with its own color, which may be
        // the same as our background.  Pages have the background of the visual style.
        int iType = GetWindowStyle(hwnd) & BS_TYPEMASK;
        if (iType == BS_AUTOCHECKBOX || iType == BS_AUTORADIOBUTTON || iType == BS_GROUPBOX)
        {
            LPCWSTR pwzTheme = g_skin.IsColorSet(SKC_PANETEXT) ? L"" : NULL;
            SetWindowTheme(hwnd, pwzTheme, pwzTheme);
        }
    }
    return TRUE;
}

//****************************************************************************
//
//  Dialogs
//

static LRESULT CALLBACK s_DialogProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
                                     UINT_PTR uIdSubclass, DWORD_PTR dwRef)
{
    SKINDIALOG *psd = (SKINDIALOG *)dwRef;

    LRESULT lres;
    if (psd->fFramed && _OnFrameMessage(psd, uMsg, wParam, lParam, &lres))
    {
        return lres;
    }

    if (psd->fColors)
    {
        lres = SkinDialog_GetColor(uMsg, (HDC)wParam);
        if (lres)
        {
            return lres;
        }
        if (uMsg == WM_ERASEBKGND && g_skin.IsColorSet(SKC_PANE))
        {
            return Util_EraseBackground(hwnd, (HDC)wParam);
        }
    }

    if (uMsg == WM_NCDESTROY)
    {
        RemoveWindowSubclass(hwnd, s_DialogProc, uIdSubclass);
        LocalFree(psd);
    }
    return DefSubclassProc(hwnd, uMsg, wParam, lParam);
}

static void _Attach(HWND hwnd, BOOL fColors)
{
    // Failure is nonfatal, it just looks like all the other dialogs then
    SKINDIALOG *psd = (SKINDIALOG *)LocalAlloc(LPTR, sizeof(*psd));
    if (psd)
    {
        psd->hwnd    = hwnd;
        psd->fColors = fColors;
        psd->fActive = TRUE;
        if (SetWindowSubclass(hwnd, s_DialogProc, 0, (DWORD_PTR)psd))
        {
            _UpdateFrame(psd);
        }
        else
        {
            LocalFree(psd);
        }
    }
    EnumChildWindows(hwnd, _InitControlProc, 0);
}

void SkinDialog_Init(HWND hwnd)
{
    if (GetWindowStyle(hwnd) & WS_CHILD)
    {
        EnumChildWindows(hwnd, _InitControlProc, 0);
    }
    else
    {
        _Attach(hwnd, FALSE);
    }
}

void SkinDialog_Attach(HWND hwnd)
{
    _Attach(hwnd, TRUE);
}

static BOOL CALLBACK _UpdateControlProc(HWND hwnd, LPARAM)
{
    _InitControlProc(hwnd, 0);
    SendMessage(hwnd, WM_SYSCOLORCHANGE, 0, 0);
    return TRUE;
}

static BOOL CALLBACK _UpdateDialogProc(HWND hwnd, LPARAM)
{
    DWORD_PTR dwRef;
    if (GetWindowSubclass(hwnd, s_DialogProc, 0, &dwRef))
    {
        _UpdateFrame((SKINDIALOG *)dwRef);
        EnumChildWindows(hwnd, _UpdateControlProc, 0);
        RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
    }
    return TRUE;
}

void SkinDialog_UpdateAll()
{
    EnumThreadWindows(GetCurrentThreadId(), _UpdateDialogProc, 0);
}

//****************************************************************************
//
//  Message boxes
//

// Nobody gets to see the window of a message box before it is too late, except for a hook.
// It has all of its controls and the right size when it is activated.
static LRESULT CALLBACK s_MessageBoxProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode == HCBT_ACTIVATE && s_hhookMessageBox)
    {
        TCHAR szClass[40];
        GetClassName((HWND)wParam, szClass, ARRAYSIZE(szClass));
        if (StrCmp(szClass, TEXT("#32770")) == 0)       // NO Localize
        {
            UnhookWindowsHookEx(s_hhookMessageBox);
            s_hhookMessageBox = NULL;
            SkinDialog_Attach((HWND)wParam);
        }
    }
    return CallNextHookEx(NULL, nCode, wParam, lParam);
}

int SkinMessageBox(HWND hwndOwner, LPCTSTR pszText, LPCTSTR pszTitle, UINT uType)
{
    if (!g_skin.IsEmpty())
    {
        s_hhookMessageBox = SetWindowsHookEx(WH_CBT, s_MessageBoxProc, NULL, GetCurrentThreadId());
    }
    int iRet = MessageBox(hwndOwner, pszText, pszTitle, uType);
    if (s_hhookMessageBox)
    {
        UnhookWindowsHookEx(s_hhookMessageBox);
        s_hhookMessageBox = NULL;
    }
    return iRet;
}
