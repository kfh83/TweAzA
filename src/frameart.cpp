#include "precomp.h"
#include "frame.h"
#include "resource.h"
#include "skinart.h"
#include "skindlg.h"
#include "util.h"

////////////////////////////////////////////////////////////////////////////
//
// frameart.cpp
//
// The parts of CFrame that are about the pictures of a skin.  Without one, the frame,
// the toolbars and the status bar draw themselves and nothing in here does anything.
//
// If the skin has a frame, all of the window is client area.  The system still knows
// that there is a title bar, so things like moving and maximizing work the same way.
// The menu is in the title bar then.
//
////////////////////////////////////////////////////////////////////////////

#define CXY_SIZEBORDER      4       // at least, for the mouse.  All of these are at 96 DPI.
#define CXY_SIZECORNER      14
#define CX_MENUGAP          12      // between the title and the menu
#define CX_LABELGAP         4       // between the search box and the text in front of it
#define CX_STATUSMARGIN     4       // in front of the icon and the text
#define CX_STATUSICONGAP    4
#define CY_STATUSMARGIN     4       // above and below the text

// Part of the text color in a button without a picture, in percent
#define PERCENT_HOT         12
#define PERCENT_DOWN        24

// Not in the SDK.  They draw parts of the system's own title bar.
#define WM_NCUAHDRAWCAPTION 0x00AE
#define WM_NCUAHDRAWFRAME   0x00AF

//****************************************************************************
//
//  Changing the skin
//

// Everything that depends on g_skin, also at the start
void CFrame::_UpdateSkin()
{
    _fFramed = g_skin.HasGroup(SKG_FRAME);
    _iHotButton = -1;
    _iPressedButton = -1;

    _UpdateTitleWidth();
    _UpdateBars();
    _UpdateMenuBar();
    _UpdatePlaces();
    Progress_UpdateColor(_hwndProgress);

    DWORD dwStyle = GetWindowStyle(_hwndStatus) & ~(CCS_NOPARENTALIGN | CCS_NORESIZE);
    SetWindowLongPtr(_hwndStatus, GWL_STYLE,
                     _IsStatusFixed() ? dwStyle | CCS_NOPARENTALIGN | CCS_NORESIZE : dwStyle);

    SetWindowPos(_hwnd, NULL, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    _UpdateRegion();
    SendMessage(_hwndStatus, WM_SIZE, 0, 0);
    _Layout();

    // At the start everybody has the right colors already
    if (_iView >= 0)
    {
        _OnSettingChange(WM_SYSCOLORCHANGE, 0, 0);
        RedrawWindow(_hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
        SkinDialog_UpdateAll();
    }
}

// The visual style would draw its own background, and lines between the bands
void CFrame::_UpdateBars()
{
    BOOL fBars = g_skin.HasBars();
    LPCWSTR pwzTheme = fBars ? L"" : NULL;
    SetWindowTheme(_hwndRebar, pwzTheme, pwzTheme);

    DWORD dwStyle = GetWindowStyle(_hwndRebar) & ~RBS_BANDBORDERS;
    SetWindowLongPtr(_hwndRebar, GWL_STYLE, fBars ? dwStyle : dwStyle | RBS_BANDBORDERS);
}

// Moves the menu between the rebar and the title bar, and shows or hides it
void CFrame::_UpdateMenuBar()
{
    HWND hwndMenu = _menubar.GetWindow();
    BOOL fShow = !_fHideMenu || _fMenuActive;
    int iBand = (int)SendMessage(_hwndRebar, RB_IDTOINDEX, BAND_MENU, 0);
    if (_fFramed && iBand >= 0)
    {
        // n.b. the rebar hides the window of a band that goes away
        SendMessage(_hwndRebar, RB_DELETEBAND, iBand, 0);
        SetParent(hwndMenu, _hwnd);
        iBand = -1;
    }
    else if (!_fFramed && iBand < 0)
    {
        _AddBand(0, BAND_MENU, hwndMenu, 0, NULL);
        _UpdateBand(BAND_MENU, hwndMenu);
        iBand = (int)SendMessage(_hwndRebar, RB_IDTOINDEX, BAND_MENU, 0);
    }

    _menubar.SetTextColor(_fFramed ? SKC_MENUTEXT : g_skin.HasBars() ? SKC_TOOLBARTEXT : -1);
    if (iBand >= 0)
    {
        SendMessage(_hwndRebar, RB_SHOWBAND, iBand, fShow);
    }
    else
    {
        ShowWindow(hwndMenu, fShow ? SW_SHOWNA : SW_HIDE);
        _InvalidateCaption();
    }
}

// Round corners, or only what is on the screen if the window is maximized.  Its
// borders would be on the next monitor then.
void CFrame::_UpdateRegion()
{
    if ((!_fFramed && !_fRegion) || IsIconic(_hwnd))
    {
        return;
    }

    RECT rcWindow;
    GetWindowRect(_hwnd, &rcWindow);
    int iCorner = _fFramed ? g_skin.GetRoundCorner() : 0;
    HRGN hrgn = NULL;
    if (_fFramed && IsZoomed(_hwnd))
    {
        RECT rc;
        GetClientRect(_hwnd, &rc);
        MapWindowRect(_hwnd, HWND_DESKTOP, &rc);
        OffsetRect(&rc, -rcWindow.left, -rcWindow.top);
        hrgn = CreateRectRgnIndirect(&rc);
    }
    else if (iCorner > 0)
    {
        // n.b. the right and bottom edges are not part of it
        hrgn = CreateRoundRectRgn(0, 0, rcWindow.right - rcWindow.left + 1,
                                  rcWindow.bottom - rcWindow.top + 1, iCorner, iCorner);
    }
    _fRegion = (hrgn != NULL);
    SetWindowRgn(_hwnd, hrgn, TRUE);    // takes over hrgn
}

//****************************************************************************
//
//  Frame
//

// There are no borders if the window is maximized
void CFrame::_GetFrameMargins(RECT *prc)
{
    g_skin.GetFrameMargins(prc);
    if (IsZoomed(_hwnd))
    {
        prc->left = prc->right = prc->bottom = 0;
    }
}

// The client area without our own frame
void CFrame::_GetInnerRect(RECT *prc)
{
    GetClientRect(_hwnd, prc);
    if (_fFramed)
    {
        RECT rcMargins;
        _GetFrameMargins(&rcMargins);
        prc->left   += rcMargins.left;
        prc->top    += rcMargins.top;
        prc->right  -= rcMargins.right;
        prc->bottom -= rcMargins.bottom;
    }
}

void CFrame::_GetCaptionRect(RECT *prc)
{
    RECT rcMargins;
    _GetFrameMargins(&rcMargins);
    GetClientRect(_hwnd, prc);
    prc->bottom = rcMargins.top;
}

void CFrame::_InvalidateCaption()
{
    RECT rc;
    _GetCaptionRect(&rc);
    InvalidateRect(_hwnd, &rc, FALSE);

    // It has our background
    InvalidateRect(_menubar.GetWindow(), NULL, FALSE);
}

// returns:
//      where the buttons on the right side of the title bar start
int CFrame::_GetCaptionRight()
{
    RECT rcFrame;
    GetClientRect(_hwnd, &rcFrame);
    int xRight = rcFrame.right;
    for (int i = 0; i < SKB_MAX; i++)
    {
        RECT rcButton;
        g_skin.GetButtonRect(i, &rcFrame, &rcButton);
        if (rcButton.left > rcFrame.right / 2)
        {
            xRight = min(xRight, rcButton.left);
        }
    }
    return xRight;
}

// In the title bar it is behind the longest title, as long as there is room for that.  Without
// a frame from the skin it is a band, and the rebar knows where it goes.
void CFrame::_PositionMenuBar()
{
    RECT rc;
    _GetInnerRect(&rc);
    if (!_fFramed)
    {
        _menubar.SetCompact(_menubar.GetFullWidth() > rc.right - rc.left);
        return;
    }

    POINT pt;
    SIZE siz = { 0 };
    HWND hwndMenu = _menubar.GetWindow();
    _GetCaptionRect(&rc);
    g_skin.GetTitlePos(&pt);
    int x = pt.x + _cxTitle + ScaleX(CX_MENUGAP);
    int xRight = _GetCaptionRight();
    _menubar.SetCompact(x + _menubar.GetFullWidth() > xRight);
    SendMessage(hwndMenu, TB_GETMAXSIZE, 0, (LPARAM)&siz);

    // n.b. the title ends where the menu starts, see _DrawCaption
    RECT rcOld;
    GetWindowRect(hwndMenu, &rcOld);
    MapWindowRect(HWND_DESKTOP, _hwnd, &rcOld);
    x = max(min(x, xRight - siz.cx), pt.x);
    int cy = min(siz.cy, rc.bottom);
    SetWindowPos(hwndMenu, HWND_TOP, x, (rc.bottom - cy) / 2, siz.cx, cy, SWP_NOACTIVATE);
    if (rcOld.left != x || rcOld.right != x + siz.cx)
    {
        _InvalidateCaption();
    }
}

void CFrame::_DrawCaption(HDC hdc)
{
    RECT rcFrame;
    GetClientRect(_hwnd, &rcFrame);
    g_skin.DrawFrame(hdc, &rcFrame, FALSE, FALSE);

    RECT rc;
    _GetCaptionRect(&rc);
    for (int i = 0; i < SKB_MAX; i++)
    {
        // The pressed one is the only one that says something about the mouse
        int iState = _fActive ? SKBS_NORMAL : SKBS_INACTIVE;
        if (i == _iPressedButton)
        {
            iState = (i == _iHotButton) ? SKBS_DOWN : SKBS_HOVER;
        }
        else if (i == _iHotButton && _iPressedButton < 0)
        {
            iState = SKBS_HOVER;
        }
        g_skin.DrawButton(hdc, i, iState, IsZoomed(_hwnd), &rcFrame);
    }

    rc.right = _GetCaptionRight();
    HWND hwndMenu = _menubar.GetWindow();
    if (GetWindowStyle(hwndMenu) & WS_VISIBLE)
    {
        RECT rcMenu;
        GetWindowRect(hwndMenu, &rcMenu);
        MapWindowRect(HWND_DESKTOP, _hwnd, &rcMenu);
        rc.right = min(rc.right, rcMenu.left);
    }

    POINT pt;
    g_skin.GetIconPos(&pt);
    DrawIconEx(hdc, pt.x, pt.y, _rghicon[ICON_SMALL], GetSystemMetrics(SM_CXSMICON),
               GetSystemMetrics(SM_CYSMICON), 0, NULL, DI_NORMAL);

    TCHAR szTitle[80];
    GetWindowText(_hwnd, szTitle, ARRAYSIZE(szTitle));
    g_skin.GetTitlePos(&pt);
    rc.left += pt.x;
    rc.top  += pt.y;
    HFONT hfontOld = SelectFont(hdc, g_hfontUI);
    COLORREF clrOld = SetTextColor(hdc, g_skin.GetColor(_fActive ? SKC_TITLE : SKC_TITLEINACTIVE));
    int iBkModeOld = SetBkMode(hdc, TRANSPARENT);
    DrawText(hdc, szTitle, -1, &rc, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SetBkMode(hdc, iBkModeOld);
    SetTextColor(hdc, clrOld);
    SelectFont(hdc, hfontOld);
}

void CFrame::_DrawFrame(HDC hdc, const RECT *prcPaint)
{
    RECT rc;
    RECT rcCaption;
    _GetCaptionRect(&rcCaption);
    if (IntersectRect(&rc, &rcCaption, prcPaint))
    {
        // Off screen, o.w. the text blinks when the mouse goes over the buttons
        HDC hdcBuffer;
        HPAINTBUFFER hpb = BeginBufferedPaint(hdc, &rcCaption, BPBF_COMPATIBLEBITMAP, NULL, &hdcBuffer);
        _DrawCaption(hpb ? hdcBuffer : hdc);
        if (hpb)
        {
            EndBufferedPaint(hpb, TRUE);
        }
    }

    if (!IsZoomed(_hwnd))
    {
        int iSaved = SaveDC(hdc);
        GetClientRect(_hwnd, &rc);
        ExcludeClipRect(hdc, rcCaption.left, rcCaption.top, rcCaption.right, rcCaption.bottom);
        g_skin.DrawFrame(hdc, &rc, TRUE, FALSE);
        RestoreDC(hdc, iSaved);
    }
}

// prc is all of the window, and becomes the client area
void CFrame::_OnNcCalcSize(RECT *prc)
{
    MONITORINFO mi = { sizeof(mi) };
    HMONITOR hmon = MonitorFromRect(prc, MONITOR_DEFAULTTONEAREST);
    if (IsZoomed(_hwnd) && GetMonitorInfo(hmon, &mi))
    {
        // A maximized window is larger than the screen, because of its borders
        *prc = mi.rcWork;

        // A taskbar that hides itself only comes back if the mouse gets to the edge
        // of the screen, and that must not be ours
        for (UINT uEdge = ABE_LEFT; uEdge <= ABE_BOTTOM; uEdge++)
        {
            APPBARDATA abd = { sizeof(abd) };
            abd.uEdge = uEdge;
            HWND hwndBar = (HWND)SHAppBarMessage(ABM_GETAUTOHIDEBAR, &abd);
            if (hwndBar && MonitorFromWindow(hwndBar, MONITOR_DEFAULTTONEAREST) == hmon)
            {
                prc->left   += (uEdge == ABE_LEFT);
                prc->top    += (uEdge == ABE_TOP);
                prc->right  -= (uEdge == ABE_RIGHT);
                prc->bottom -= (uEdge == ABE_BOTTOM);
            }
        }
    }
}

// returns:
//      the SKB_* value of the button, or -1
int CFrame::_HitTestButton(POINT pt)
{
    RECT rcFrame;
    GetClientRect(_hwnd, &rcFrame);
    for (int i = 0; i < SKB_MAX; i++)
    {
        RECT rc;
        g_skin.GetButtonRect(i, &rcFrame, &rc);
        if (PtInRect(&rc, pt))
        {
            return i;
        }
    }
    return -1;
}

LRESULT CFrame::_OnNcHitTest(POINT pt)
{
    // The system would draw its own buttons if it knew that these are some
    ScreenToClient(_hwnd, &pt);
    if (_HitTestButton(pt) >= 0)
    {
        return HTCLIENT;
    }

    RECT rc;
    RECT rcMargins;
    GetClientRect(_hwnd, &rc);
    _GetFrameMargins(&rcMargins);
    if (!IsZoomed(_hwnd))
    {
        static const LRESULT c_rglHit[3][3] =
        {
            { HTTOPLEFT,    HTTOP,      HTTOPRIGHT },
            { HTLEFT,       HTCLIENT,   HTRIGHT },
            { HTBOTTOMLEFT, HTBOTTOM,   HTBOTTOMRIGHT },
        };
        int cxy = ScaleX(CXY_SIZEBORDER);
        if (pt.x < max(rcMargins.left, cxy) || pt.x >= rc.right - max(rcMargins.right, cxy) ||
            pt.y < cxy || pt.y >= rc.bottom - max(rcMargins.bottom, cxy))
        {
            // It is easier to hit a corner if that goes on for a while
            int cxyCorner = max(ScaleX(CXY_SIZECORNER), max(rcMargins.left, rcMargins.right));
            int iRow = (pt.y < cxyCorner) ? 0 : (pt.y >= rc.bottom - cxyCorner) ? 2 : 1;
            int iColumn = (pt.x < cxyCorner) ? 0 : (pt.x >= rc.right - cxyCorner) ? 2 : 1;
            return c_rglHit[iRow][iColumn];
        }
    }

    if (pt.y < rcMargins.top)
    {
        POINT ptIcon;
        g_skin.GetIconPos(&ptIcon);
        return (pt.x < ptIcon.x + GetSystemMetrics(SM_CXSMICON)) ? HTSYSMENU : HTCAPTION;
    }
    return HTCLIENT;
}

void CFrame::_SetHotButton(int iButton)
{
    if (iButton != _iHotButton)
    {
        _iHotButton = iButton;
        _InvalidateCaption();
        if (iButton >= 0)
        {
            TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, _hwnd, 0 };
            TrackMouseEvent(&tme);
        }
    }
}

void CFrame::_OnFrameButtonUp(POINT pt)
{
    int iButton = _iPressedButton;
    if (iButton >= 0)
    {
        // n.b. this takes care of _iPressedButton
        ReleaseCapture();
        if (_HitTestButton(pt) == iButton)
        {
            _SetHotButton(-1);
            PostMessage(_hwnd, WM_SYSCOMMAND,
                        (iButton == SKB_MINIMIZE) ? SC_MINIMIZE :
                        (iButton == SKB_CLOSE) ? SC_CLOSE :
                        IsZoomed(_hwnd) ? SC_RESTORE : SC_MAXIMIZE, 0);
        }
    }
}

//***   CFrame::_OnFrameMessage
// NOTES
//  Only with a frame from the skin.  Returns TRUE if v_WndProc doesn't have to do
//  anything else about the message.
BOOL CFrame::_OnFrameMessage(UINT uMsg, WPARAM wParam, LPARAM lParam, LRESULT *plres)
{
    POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
    *plres = 0;

    switch (uMsg)
    {
    case WM_NCCALCSIZE:
        if (!IsIconic(_hwnd))
        {
            _OnNcCalcSize(wParam ? &((NCCALCSIZE_PARAMS *)lParam)->rgrc[0] : (RECT *)lParam);
            return TRUE;
        }
        break;

    case WM_NCHITTEST:
        *plres = _OnNcHitTest(pt);
        return TRUE;

    case WM_NCPAINT:
    case WM_NCUAHDRAWCAPTION:
    case WM_NCUAHDRAWFRAME:
        return TRUE;

    case WM_NCACTIVATE:
        _fActive = (BOOL)wParam;
        _InvalidateCaption();

        // With -1 it doesn't draw the title bar
        *plres = DefWindowProc(_hwnd, uMsg, wParam, -1);
        return TRUE;

    case WM_SETTEXT:
    case WM_SETICON:
        {
            // These draw the title bar right away, but not if the window is hidden
            DWORD dwStyle = GetWindowStyle(_hwnd);
            SetWindowLongPtr(_hwnd, GWL_STYLE, dwStyle & ~WS_VISIBLE);
            *plres = DefWindowProc(_hwnd, uMsg, wParam, lParam);
            SetWindowLongPtr(_hwnd, GWL_STYLE, dwStyle);
            _InvalidateCaption();
        }
        return TRUE;

    case WM_ERASEBKGND:
        *plres = TRUE;      // _OnPaint does everything
        return TRUE;

    case WM_SIZE:
        // The borders and the buttons are somewhere else now
        InvalidateRect(_hwnd, NULL, FALSE);
        break;

    case WM_MOUSEMOVE:
        _SetHotButton(_HitTestButton(pt));
        return TRUE;

    case WM_MOUSELEAVE:
        _SetHotButton(-1);
        return TRUE;

    case WM_LBUTTONDOWN:
        _SetHotButton(_HitTestButton(pt));
        if (_iHotButton >= 0)
        {
            _iPressedButton = _iHotButton;
            SetCapture(_hwnd);
            _InvalidateCaption();
        }
        return TRUE;

    case WM_LBUTTONUP:
        _OnFrameButtonUp(pt);
        return TRUE;

    case WM_CAPTURECHANGED:
        if (_iPressedButton >= 0)
        {
            _iPressedButton = -1;
            _InvalidateCaption();
        }
        return TRUE;

    default:
        break;
    }
    return FALSE;
}

//****************************************************************************
//
//  Toolbars
//

// returns:
//      FALSE if there are no tabs.  The rectangle is for the whole width of the rebar.
BOOL CFrame::_GetTabRowRect(RECT *prc)
{
    WPARAM iBand = SendMessage(_hwndRebar, RB_IDTOINDEX, BAND_PLACES, 0);
    if (!g_skin.HasGroup(SKG_TABS) || !SendMessage(_hwndRebar, RB_GETRECT, iBand, (LPARAM)prc))
    {
        return FALSE;
    }
    RECT rcRebar;
    GetClientRect(_hwndRebar, &rcRebar);
    prc->left = 0;
    prc->right = rcRebar.right;
    return TRUE;
}

void CFrame::_DrawRebar(HDC hdc)
{
    RECT rc;
    GetClientRect(_hwndRebar, &rc);
    FillRect(hdc, &rc, g_skin.GetBrush(SKC_TOOLBAR));
    if (_GetTabRowRect(&rc))
    {
        g_skin.DrawStrip(hdc, SKS_TABBACK, &rc);
    }
}

// The only text in there is the one in front of the search box.  The rebar would draw a
// background for it.
LRESULT CFrame::_DrawBand(const NMCUSTOMDRAW *pnmcd)
{
    if (!g_skin.HasBars())
    {
        return CDRF_DODEFAULT;
    }
    if (pnmcd->dwDrawStage == CDDS_PREPAINT)
    {
        return CDRF_NOTIFYITEMDRAW;
    }
    if (pnmcd->dwDrawStage != CDDS_ITEMPREPAINT)
    {
        return CDRF_DODEFAULT;
    }

    if (pnmcd->dwItemSpec == BAND_QUICKSEARCH)
    {
        TCHAR szText[80];
        REBARBANDINFO rbbi = { 0 };
        rbbi.cbSize = sizeof(rbbi);
        rbbi.fMask  = RBBIM_TEXT;
        rbbi.lpText = szText;
        rbbi.cch    = ARRAYSIZE(szText);
        szText[0] = TEXT('\0');
        SendMessage(_hwndRebar, RB_GETBANDINFO,
                    SendMessage(_hwndRebar, RB_IDTOINDEX, BAND_QUICKSEARCH, 0), (LPARAM)&rbbi);

        RECT rc;
        GetWindowRect(_hwndQuickSearch, &rc);
        MapWindowRect(HWND_DESKTOP, _hwndRebar, &rc);
        rc.right = rc.left - ScaleX(CX_LABELGAP);
        rc.left = 0;

        HDC hdc = pnmcd->hdc;
        HFONT hfontOld = SelectFont(hdc, g_hfontUI);
        COLORREF clrOld = SetTextColor(hdc, g_skin.GetColor(g_skin.HasGroup(SKG_TABS) ? SKC_TABTEXT :
                                                                                        SKC_TOOLBARTEXT));
        int iBkModeOld = SetBkMode(hdc, TRANSPARENT);
        DrawText(hdc, szText, -1, &rc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SetBkMode(hdc, iBkModeOld);
        SetTextColor(hdc, clrOld);
        SelectFont(hdc, hfontOld);
    }
    else if (pnmcd->dwItemSpec == BAND_PLACES || pnmcd->dwItemSpec == BAND_TOOLS)
    {
        _DrawOverflowButton(pnmcd->hdc, (UINT)pnmcd->dwItemSpec);
    }
    return CDRF_SKIPDEFAULT;
}

// The one for the buttons that there is no room for, if there is one.  See _ShowOverflow.
void CFrame::_DrawOverflowButton(HDC hdc, UINT id)
{
    REBARBANDINFO rbbi = { 0 };
    rbbi.cbSize = sizeof(rbbi);
    rbbi.fMask  = RBBIM_CHEVRONLOCATION | RBBIM_CHEVRONSTATE;
    if (!SendMessage(_hwndRebar, RB_GETBANDINFO, SendMessage(_hwndRebar, RB_IDTOINDEX, id, 0), (LPARAM)&rbbi) ||
        (rbbi.uChevronState & STATE_SYSTEM_INVISIBLE) || IsRectEmpty(&rbbi.rcChevronLocation))
    {
        return;
    }

    // n.b. the tabs have their own background, the normal buttons don't go with it
    RECT rc = rbbi.rcChevronLocation;
    BOOL fTabs = (id == BAND_PLACES && g_skin.HasGroup(SKG_TABS));
    BOOL fPressed = (rbbi.uChevronState & STATE_SYSTEM_PRESSED) != 0;
    BOOL fHot = (rbbi.uChevronState & STATE_SYSTEM_HOTTRACKED) != 0;
    if ((fPressed || fHot) && !fTabs && g_skin.HasGroup(SKG_TOOLBAR))
    {
        g_skin.DrawStrip(hdc, fPressed ? SKS_BUTTONPRESSED : SKS_BUTTONHOVER, &rc);
    }
    else if (fPressed || fHot)
    {
        FrameRect(hdc, &rc, g_skin.GetBrush(fTabs ? SKC_TABTEXT : SKC_BORDER));
    }

    // Same as the one of the system, two arrows that are two pixels wide
    HPEN hpen = CreatePen(PS_SOLID, 1, g_skin.GetColor(fTabs ? SKC_TABTEXT : SKC_TOOLBARTEXT));
    if (hpen)
    {
        HPEN hpenOld = SelectPen(hdc, hpen);
        int cxy = ScaleX(2);
        int x = (rc.left + rc.right) / 2 - 2 * cxy;
        int y = (rc.top + rc.bottom) / 2;
        for (int i = 0; i < 4; i++)
        {
            int xArrow = x + (i / 2) * 2 * cxy + (i & 1);
            MoveToEx(hdc, xArrow, y - cxy, NULL);
            LineTo(hdc, xArrow + cxy, y);
            LineTo(hdc, xArrow - 1, y + cxy + 1);
        }
        SelectPen(hdc, hpenOld);
        DeletePen(hpen);
    }
}

// What is behind a toolbar, which has the size of its buttons only
void CFrame::_DrawBarBackground(HWND hwndTB, HDC hdc)
{
    BOOL fCaption = (_fFramed && hwndTB == _menubar.GetWindow());
    if (fCaption || g_skin.HasBars())
    {
        POINT pt = { 0, 0 };
        POINT ptOld;
        MapWindowPoints(hwndTB, fCaption ? _hwnd : _hwndRebar, &pt, 1);
        OffsetViewportOrgEx(hdc, -pt.x, -pt.y, &ptOld);
        if (fCaption)
        {
            _DrawCaption(hdc);
        }
        else
        {
            _DrawRebar(hdc);
        }
        SetViewportOrgEx(hdc, ptOld.x, ptOld.y, NULL);
    }
}

LRESULT CFrame::_DrawToolbar(LPNMTBCUSTOMDRAW ptbcd)
{
    HWND hwndTB = ptbcd->nmcd.hdr.hwndFrom;
    HDC hdc = ptbcd->nmcd.hdc;
    if (!g_skin.HasBars())
    {
        return CDRF_DODEFAULT;
    }

    switch (ptbcd->nmcd.dwDrawStage)
    {
    case CDDS_PREPAINT:
        _DrawBarBackground(hwndTB, hdc);
        return CDRF_NOTIFYITEMDRAW;

    case CDDS_ITEMPREPAINT:
        break;

    default:
        return CDRF_DODEFAULT;
    }

    BOOL fHot = (ptbcd->nmcd.uItemState & CDIS_HOT) != 0;
    BOOL fPressed = (ptbcd->nmcd.uItemState & CDIS_SELECTED) != 0;
    BOOL fChecked = (ptbcd->nmcd.uItemState & CDIS_CHECKED) != 0;
    if (hwndTB == _hwndPlaces && g_skin.HasGroup(SKG_TABS))
    {
        TCHAR szText[80];
        TBBUTTONINFO tbbi = { 0 };
        tbbi.cbSize  = sizeof(tbbi);
        tbbi.dwMask  = TBIF_TEXT | TBIF_IMAGE;
        tbbi.pszText = szText;
        tbbi.cchText = ARRAYSIZE(szText);
        szText[0] = TEXT('\0');
        SendMessage(hwndTB, TB_GETBUTTONINFO, ptbcd->nmcd.dwItemSpec, (LPARAM)&tbbi);

        int iStrip = fChecked ? (fHot ? SKS_TABSELECTEDHOVER : SKS_TABSELECTED) :
                     fPressed ? SKS_TABPRESSED : fHot ? SKS_TABHOVER : SKS_TAB;
        g_skin.DrawTab(hdc, iStrip, (HIMAGELIST)SendMessage(hwndTB, TB_GETIMAGELIST, 0, 0), tbbi.iImage,
                       szText, &ptbcd->nmcd.rc);
        return CDRF_SKIPDEFAULT;
    }

    if (g_skin.HasGroup(SKG_TOOLBAR))
    {
        int iStrip = fPressed ? SKS_BUTTONPRESSED : fHot ? SKS_BUTTONHOVER :
                     fChecked ? SKS_BUTTONCHECKED : SKS_BUTTON;
        g_skin.DrawStrip(hdc, iStrip, &ptbcd->nmcd.rc);
    }
    else if (fPressed || fHot || fChecked)
    {
        // The ones of the visual style don't go with every text color
        SetDCBrushColor(hdc, Util_BlendColors(g_skin.GetColor(SKC_TOOLBAR), g_skin.GetColor(SKC_TOOLBARTEXT),
                                              (fPressed || (fHot && fChecked)) ? PERCENT_DOWN : PERCENT_HOT));
        FillRect(hdc, &ptbcd->nmcd.rc, GetStockBrush(DC_BRUSH));
        FrameRect(hdc, &ptbcd->nmcd.rc, g_skin.GetBrush(SKC_BORDER));
    }

    // The toolbar does the icon and the text, and knows how to draw disabled ones
    ptbcd->clrText = g_skin.GetColor(SKC_TOOLBARTEXT);
    return TBCDRF_USECDCOLORS | TBCDRF_NOEDGES | TBCDRF_NOBACKGROUND;
}

LRESULT CALLBACK CFrame::s_RebarProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
                                     UINT_PTR uIdSubclass, DWORD_PTR dwRef)
{
    switch (uMsg)
    {
    case WM_ERASEBKGND:
        if (g_skin.HasBars())
        {
            ((CFrame *)dwRef)->_DrawRebar((HDC)wParam);
            return TRUE;
        }
        break;

    case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, s_RebarProc, uIdSubclass);
        break;

    default:
        break;
    }
    return DefSubclassProc(hwnd, uMsg, wParam, lParam);
}

//****************************************************************************
//
//  Status bar
//

// Whether we have to draw it
BOOL CFrame::_IsStatusSkinned()
{
    return g_skin.HasGroup(SKG_STATUS) || g_skin.IsColorSet(SKC_PANE) || g_skin.IsColorSet(SKC_STATUSTEXT);
}

// Whether we have to find a place for it.  By itself it always goes to the edges of the
// client area, and has the height of the font.
BOOL CFrame::_IsStatusFixed()
{
    return _fFramed || g_skin.HasGroup(SKG_STATUS);
}

int CFrame::_GetStatusHeight()
{
    TEXTMETRIC tm = { 0 };
    HDC hdc = GetDC(_hwndStatus);
    if (hdc)
    {
        HFONT hfontOld = SelectFont(hdc, g_hfontUI);
        GetTextMetrics(hdc, &tm);
        SelectFont(hdc, hfontOld);
        ReleaseDC(_hwndStatus, hdc);
    }
    int cy = tm.tmHeight + 2 * ScaleX(CY_STATUSMARGIN);
    return g_skin.HasGroup(SKG_STATUS) ? max(cy, g_skin.GetGroupHeight(SKG_STATUS)) : cy;
}

void CFrame::_DrawStatus(HDC hdc)
{
    RECT rc;
    GetClientRect(_hwndStatus, &rc);
    if (g_skin.HasGroup(SKG_STATUS))
    {
        g_skin.DrawStrip(hdc, SKS_STATUS, &rc);
    }
    else
    {
        FillRect(hdc, &rc, g_skin.GetBrush(SKC_PANE));
    }

    const UINT uFormat = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS;
    HFONT hfontOld = SelectFont(hdc, GetWindowFont(_hwndStatus));
    COLORREF clrOld = SetTextColor(hdc, g_skin.GetColor(SKC_STATUSTEXT));
    int iBkModeOld = SetBkMode(hdc, TRANSPARENT);
    if (SendMessage(_hwndStatus, SB_ISSIMPLE, 0, 0))
    {
        rc.left += ScaleX(CX_STATUSMARGIN);
        DrawText(hdc, _szHelp, -1, &rc, uFormat);
    }
    else
    {
        int cParts = 0;
        for (int i = 0; i < PART_MAX; i++)
        {
            RECT rcPart;
            if (!_IsPartVisible(i) || !SendMessage(_hwndStatus, SB_GETRECT, cParts++, (LPARAM)&rcPart))
            {
                continue;
            }

            if (i == PART_UPDATES)
            {
                DRAWITEMSTRUCT dis = { 0 };
                dis.hDC    = hdc;
                dis.rcItem = rcPart;
                _DrawUpdates(&dis);
                continue;
            }

            rcPart.left += ScaleX(CX_STATUSMARGIN);
            if (_rgidIcon[i])
            {
                int cxIcon = GetSystemMetrics(SM_CXSMICON);
                int cyIcon = GetSystemMetrics(SM_CYSMICON);
                DrawIconEx(hdc, rcPart.left, (rcPart.top + rcPart.bottom - cyIcon) / 2,
                           _rghiconStatus[_rgidIcon[i] - IDI_FIRSTSTATUS], cxIcon, cyIcon, 0, NULL, DI_NORMAL);
                rcPart.left += cxIcon + ScaleX(CX_STATUSICONGAP);
            }
            DrawText(hdc, _rgszPart[i], -1, &rcPart, uFormat);
        }
    }
    SetBkMode(hdc, iBkModeOld);
    SetTextColor(hdc, clrOld);
    SelectFont(hdc, hfontOld);
}

LRESULT CALLBACK CFrame::s_StatusProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
                                      UINT_PTR uIdSubclass, DWORD_PTR dwRef)
{
    CFrame *pThis = (CFrame *)dwRef;

    switch (uMsg)
    {
    case WM_ERASEBKGND:
        if (pThis->_IsStatusSkinned())
        {
            return TRUE;
        }
        break;

    case WM_PAINT:
        if (pThis->_IsStatusSkinned())
        {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (hdc)
            {
                pThis->_DrawStatus(hdc);
                EndPaint(hwnd, &ps);
            }
            return 0;
        }
        break;

    case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, s_StatusProc, uIdSubclass);
        break;

    default:
        break;
    }
    return DefSubclassProc(hwnd, uMsg, wParam, lParam);
}
