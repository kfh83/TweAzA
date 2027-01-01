#include "precomp.h"
#include "menubar.h"
#include "resource.h"
#include "skinart.h"
#include "util.h"

#define CX_ITEMPADDING      8       // the toolbar adds some more to these
#define CY_ITEMPADDING      4

CMenuBar *CMenuBar::s_pmbTracking = NULL;

CMenuBar::CMenuBar() : _hwnd(NULL), _hwndOwner(NULL), _hmenu(NULL), _hmenuCompact(NULL),
                       _hmenuBar(NULL), _cxFull(0), _chSubmenu(0), _hfont(NULL),
                       _hTheme(NULL), _cItems(0), _iTextColor(-1), _fAccessKeys(FALSE), _fActive(FALSE),
                       _fTracking(FALSE), _fKeyboardMode(FALSE),
                       _iOpen(-1), _iNext(-1), _fNextKeyboard(FALSE), _fEscape(FALSE),
                       _fOnSubmenu(FALSE), _fInSubmenu(FALSE)
{
    _ptMouse.x = _ptMouse.y = 0;
}

CMenuBar::~CMenuBar()
{
    // n.b. the toolbar is gone already, it goes away with the owner
    if (_hmenuCompact)
    {
        // The submenus would go away with it, but they belong to the other one
        HMENU hmenuPopup = GetSubMenu(_hmenuCompact, 0);
        while (hmenuPopup && RemoveMenu(hmenuPopup, 0, MF_BYPOSITION))
        {
            // keep going until they are all gone
        }
        DestroyMenu(_hmenuCompact);
    }
    if (_hmenu)
    {
        DestroyMenu(_hmenu);
    }
    if (_hfont)
    {
        DeleteFont(_hfont);
    }
    if (_hTheme)
    {
        CloseThemeData(_hTheme);
    }
}

BOOL CMenuBar::Create(HWND hwndOwner, UINT idMenu, UINT idControl)
{
    _hwndOwner = hwndOwner;
    _hmenu = LoadMenu(g_hinst, MAKEINTRESOURCE(idMenu));

    // n.b. TBSTYLE_LIST would leave room for an image on one side of the text,
    // even though there is none
    _hwnd = CreateControl(TOOLBARCLASSNAME,
                          WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | TBSTYLE_FLAT |
                          CCS_NODIVIDER | CCS_NORESIZE | CCS_NOPARENTALIGN,
                          0, hwndOwner, idControl);
    if (!_hmenu || !_hwnd || !_CreateCompactMenu())
    {
        return FALSE;
    }

    SendMessage(_hwnd, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
    SendMessage(_hwnd, TB_SETEXTENDEDSTYLE, 0, TBSTYLE_EX_DOUBLEBUFFER);
    SendMessage(_hwnd, TB_SETBITMAPSIZE, 0, 0);
    SendMessage(_hwnd, TB_SETPADDING, 0,
                MAKELPARAM(ScaleX(CX_ITEMPADDING), ScaleX(CY_ITEMPADDING)));
    _ShowAccessKeys(FALSE);
    _hmenuBar = _hmenu;

    OnThemeChanged();
    UpdateFont();
    return TRUE;
}

BOOL CMenuBar::_CreateCompactMenu()
{
    HMENU hmenuPopup = CreatePopupMenu();
    _hmenuCompact = CreateMenu();
    if (!hmenuPopup || !_hmenuCompact)
    {
        if (hmenuPopup)
        {
            DestroyMenu(hmenuPopup);
        }
        return FALSE;
    }

    TCHAR szText[40];
    for (int i = 0; i < GetMenuItemCount(_hmenu); i++)
    {
        GetMenuString(_hmenu, i, szText, ARRAYSIZE(szText), MF_BYPOSITION);
        AppendMenu(hmenuPopup, MF_POPUP, (UINT_PTR)GetSubMenu(_hmenu, i), szText);
    }
    LoadString(g_hinst, IDS_MENU, szText, ARRAYSIZE(szText));
    return AppendMenu(_hmenuCompact, MF_POPUP, (UINT_PTR)hmenuPopup, szText);
}

// Replaces the buttons with the menus of this one
void CMenuBar::_FillBar(HMENU hmenuBar)
{
    while (SendMessage(_hwnd, TB_DELETEBUTTON, 0, 0))
    {
        // keep going until they are all gone
    }

    _hmenuBar = hmenuBar;
    _cItems = GetMenuItemCount(_hmenuBar);
    for (int i = 0; i < _cItems; i++)
    {
        TCHAR szText[40];
        GetMenuString(_hmenuBar, i, szText, ARRAYSIZE(szText), MF_BYPOSITION);

        // A drop down button opens as soon as the mouse button is down
        TBBUTTON tbb = { 0 };
        tbb.iBitmap   = I_IMAGENONE;
        tbb.idCommand = IDM_MENUBARFIRST + i;
        tbb.fsState   = TBSTATE_ENABLED;
        tbb.fsStyle   = BTNS_DROPDOWN | BTNS_AUTOSIZE;
        tbb.iString   = (INT_PTR)szText;
        SendMessage(_hwnd, TB_ADDBUTTONS, 1, (LPARAM)&tbb);
    }
    SendMessage(_hwnd, TB_AUTOSIZE, 0, 0);
}

// n.b. not while one of them is open, the numbers would be different ones then
void CMenuBar::SetCompact(BOOL fCompact)
{
    HMENU hmenuBar = fCompact ? _hmenuCompact : _hmenu;
    if (hmenuBar != _hmenuBar && !_fTracking)
    {
        OnDeactivate();
        _FillBar(hmenuBar);
    }
}

void CMenuBar::OnThemeChanged()
{
    if (_hTheme)
    {
        CloseThemeData(_hTheme);
    }

    // Not every visual style has something for menus, they are newer than the
    // rest.  OnCustomDraw uses the system colors then.
    _hTheme = OpenThemeData(_hwndOwner, L"Menu");
    if (_hTheme && !IsThemePartDefined(_hTheme, MENU_BARITEM, 0))
    {
        CloseThemeData(_hTheme);
        _hTheme = NULL;
    }
    InvalidateRect(_hwnd, NULL, TRUE);
}

void CMenuBar::UpdateFont()
{
    // This isn't always the same font as g_hfontUI
    NONCLIENTMETRICS ncm = { 0 };
    ncm.cbSize = sizeof(ncm);
    if (SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0))
    {
        HFONT hfontNew = CreateFontIndirect(&ncm.lfMenuFont);
        if (hfontNew)
        {
            SetWindowFont(_hwnd, hfontNew, TRUE);
            if (_hfont)
            {
                DeleteFont(_hfont);
            }
            _hfont = hfontNew;
        }
    }

    _ShowAccessKeys(_fKeyboardMode);

    // All of the menus have to be there for a moment to find this out
    SIZE siz = { 0 };
    HMENU hmenuBar = _hmenuBar;
    _FillBar(_hmenu);
    SendMessage(_hwnd, TB_GETMAXSIZE, 0, (LPARAM)&siz);
    _cxFull = siz.cx;
    if (hmenuBar != _hmenu)
    {
        _FillBar(hmenuBar);
    }
}

//***   CMenuBar::OnCustomDraw
// NOTES
//  Same as in Explorer, the items look like the ones in a menu and not like the
//  buttons of the visual style.  The toolbar only does the background.
LRESULT CMenuBar::OnCustomDraw(LPNMTBCUSTOMDRAW ptbcd)
{
    switch (ptbcd->nmcd.dwDrawStage)
    {
    case CDDS_PREPAINT:
        return CDRF_NOTIFYITEMDRAW;

    case CDDS_ITEMPREPAINT:
        {
            HDC hdc = ptbcd->nmcd.hdc;
            RECT rc = ptbcd->nmcd.rc;
            COLORREF clrText = GetSysColor(COLOR_MENUTEXT);

            // n.b. the open one is selected, the one below the mouse is hot
            int iState = (ptbcd->nmcd.uItemState & CDIS_SELECTED) ? MBI_PUSHED :
                         (ptbcd->nmcd.uItemState & CDIS_HOT) ? MBI_HOT : MBI_NORMAL;

            // Only the items that look like the ones of the system have its color
            BOOL fSkin = _iTextColor >= 0 && (iState == MBI_NORMAL || g_skin.HasGroup(SKG_TOOLBAR));
            if (fSkin && iState != MBI_NORMAL)
            {
                g_skin.DrawStrip(hdc, (iState == MBI_PUSHED) ? SKS_BUTTONPRESSED : SKS_BUTTONHOVER, &rc);
                clrText = g_skin.GetColor(SKC_TOOLBARTEXT);
            }
            else if (fSkin)
            {
                clrText = g_skin.GetColor(_iTextColor);
            }
            else if (iState != MBI_NORMAL && _hTheme)
            {
                DrawThemeBackground(_hTheme, hdc, MENU_BARITEM, iState, &rc, NULL);
            }
            else if (iState != MBI_NORMAL)
            {
                BOOL fFlat = FALSE;
                SystemParametersInfo(SPI_GETFLATMENU, 0, &fFlat, 0);
                if (fFlat)
                {
                    FillRect(hdc, &rc, GetSysColorBrush(COLOR_MENUHILIGHT));
                    FrameRect(hdc, &rc, GetSysColorBrush(COLOR_HIGHLIGHT));
                    clrText = GetSysColor(COLOR_HIGHLIGHTTEXT);
                }
                else
                {
                    DrawEdge(hdc, &rc, (iState == MBI_PUSHED) ? BDR_SUNKENOUTER : BDR_RAISEDINNER,
                             BF_RECT);
                    if (iState == MBI_PUSHED)
                    {
                        // Same as a button that is pressed
                        OffsetRect(&rc, 1, 1);
                    }
                }
            }

            // n.b. the toolbar would put the text a pixel too low
            TCHAR szText[40];
            GetMenuString(_hmenuBar, (UINT)(ptbcd->nmcd.dwItemSpec - IDM_MENUBARFIRST),
                          szText, ARRAYSIZE(szText), MF_BYPOSITION);

            UINT uFormat = DT_CENTER | DT_VCENTER | DT_SINGLELINE |
                           (_fAccessKeys ? 0 : DT_HIDEPREFIX);
            HFONT hfontOld = SelectFont(hdc, _hfont);
            COLORREF clrOld = ::SetTextColor(hdc, clrText);
            int iModeOld = SetBkMode(hdc, TRANSPARENT);
            if (_hTheme && !fSkin)
            {
                // This has its own color for the text
                DrawThemeTextEx(_hTheme, hdc, MENU_BARITEM, iState, szText, -1, uFormat, &rc, NULL);
            }
            else
            {
                DrawText(hdc, szText, -1, &rc, uFormat);
            }
            SetBkMode(hdc, iModeOld);
            ::SetTextColor(hdc, clrOld);
            SelectFont(hdc, hfontOld);
        }
        return CDRF_SKIPDEFAULT;

    default:
        return CDRF_DODEFAULT;
    }
}

//****************************************************************************
//
//  Keyboard
//

// The underlines stay hidden until somebody uses the keyboard, unless the user
// always wants to see them
void CMenuBar::_ShowAccessKeys(BOOL fShow)
{
    BOOL fAlways = FALSE;
    SystemParametersInfo(SPI_GETKEYBOARDCUES, 0, &fAlways, 0);

    _fAccessKeys = fShow || fAlways;
    InvalidateRect(_hwnd, NULL, TRUE);
}

//***   CMenuBar::_SetKeyboardMode
// NOTES
//  iItem is the one to highlight, or -1 to leave the keyboard mode.  The focus
//  stays where it is, a real menu bar doesn't take it either.
void CMenuBar::_SetKeyboardMode(int iItem)
{
    _fKeyboardMode = (iItem >= 0);
    _UpdateActive();
    _ShowAccessKeys(_fKeyboardMode);

    // O.w. the highlight goes away when the mouse leaves the toolbar
    SendMessage(_hwnd, TB_SETANCHORHIGHLIGHT, _fKeyboardMode, 0);
    SendMessage(_hwnd, TB_SETHOTITEM, iItem, 0);
}

void CMenuBar::_UpdateActive()
{
    BOOL fActive = _fKeyboardMode || _fTracking;
    if (fActive != _fActive)
    {
        _fActive = fActive;
        SendMessage(_hwndOwner, FM_MENUACTIVE, fActive, 0);
    }
}

int CMenuBar::_GetNextItem(int iItem, UINT vk)
{
    return (iItem + ((vk == VK_LEFT) ? _cItems - 1 : 1)) % _cItems;
}

// returns:
//      index of the menu with this access key, or -1 if there is none.  In the compact
//      menu _TrackMenu goes on to the submenu that has it.
int CMenuBar::_FindAccessKey(TCHAR ch)
{
    if (_hmenuBar == _hmenuCompact)
    {
        for (int i = 0; i < GetMenuItemCount(_hmenu); i++)
        {
            TCHAR szText[40];
            GetMenuString(_hmenu, i, szText, ARRAYSIZE(szText), MF_BYPOSITION);
            LPCTSTR psz = StrChr(szText, TEXT('&'));
            if (psz && ChrCmpI(psz[1], ch) == 0)
            {
                _chSubmenu = ch;
                return 0;
            }
        }
        return -1;
    }

    UINT id;
    return SendMessage(_hwnd, TB_MAPACCELERATOR, ch, (LPARAM)&id) ? (int)(id - IDM_MENUBARFIRST) : -1;
}

// ALT and F10 come without a character.  They only get here if we are not in
// the keyboard mode, IsMenuMessage takes them otherwise.
BOOL CMenuBar::OnKeyMenu(TCHAR ch)
{
    if (ch == 0)
    {
        _SetKeyboardMode(0);
        return TRUE;
    }

    // n.b. this doesn't find ALT+SPACE, which is for the system menu
    int iItem = _FindAccessKey(ch);
    if (iItem >= 0)
    {
        _TrackMenus(iItem, TRUE);
    }
    return iItem >= 0;
}

void CMenuBar::OnDeactivate()
{
    if (_fKeyboardMode)
    {
        _SetKeyboardMode(-1);
    }
}

BOOL CMenuBar::IsMenuMessage(MSG *pmsg)
{
    if (!_fKeyboardMode)
    {
        return FALSE;
    }

    // The mouse can change this too
    int iItem = max((int)SendMessage(_hwnd, TB_GETHOTITEM, 0, 0), 0);

    switch (pmsg->message)
    {
    case WM_KEYDOWN:
        switch (pmsg->wParam)
        {
        case VK_LEFT:
        case VK_RIGHT:
            _SetKeyboardMode(_GetNextItem(iItem, (UINT)pmsg->wParam));
            break;

        case VK_UP:
        case VK_DOWN:
        case VK_RETURN:
            _TrackMenus(iItem, TRUE);
            break;

        case VK_ESCAPE:
        case VK_TAB:
            _SetKeyboardMode(-1);
            break;

        default:
            // Comes back as WM_CHAR if it is a character
            TranslateMessage(pmsg);
            break;
        }
        return TRUE;

    case WM_CHAR:
        // The access keys don't need ALT here
        iItem = _FindAccessKey((TCHAR)pmsg->wParam);
        if (iItem >= 0)
        {
            _TrackMenus(iItem, TRUE);
        }
        else
        {
            MessageBeep(0);
        }
        return TRUE;

    case WM_SYSKEYDOWN:
        // If DefWindowProc doesn't see ALT or F10 going down, it doesn't send
        // another SC_KEYMENU when the key goes up
        _SetKeyboardMode(-1);
        return pmsg->wParam == VK_MENU || pmsg->wParam == VK_F10;

    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
    case WM_NCLBUTTONDOWN:
    case WM_NCRBUTTONDOWN:
    case WM_NCMBUTTONDOWN:
        _SetKeyboardMode(-1);
        break;

    default:
        break;
    }
    return FALSE;
}

//****************************************************************************
//
//  Popups
//

// The toolbar draws the button as an open one until we return from this, even
// if the user has gone on to another menu.  So don't open it in here.
void CMenuBar::OnDropDown(UINT idButton)
{
    PostMessage(_hwndOwner, FM_OPENMENU, idButton - IDM_MENUBARFIRST, 0);
}

void CMenuBar::OpenMenu(int iItem)
{
    _TrackMenus(iItem, FALSE);
}

//-----------------------------------------------------------------------------
// DESCRIPTION:  Opens a menu, and then every other one that the user goes to
//               with the mouse or the arrow keys.  Returns when all of them are
//               closed.  The command is posted to the owner.
//
// PARAMETERS:   1. iItem     - index of the first menu
//               2. fKeyboard - TRUE to select the first command in it
//-----------------------------------------------------------------------------
void CMenuBar::_TrackMenus(int iItem, BOOL fKeyboard)
{
    _fTracking = TRUE;
    _SetKeyboardMode(-1);
    _ShowAccessKeys(fKeyboard);

    // The menu has its own message loop, this is the only way to get in there
    s_pmbTracking = this;
    HHOOK hhook = SetWindowsHookEx(WH_MSGFILTER, s_MsgFilterProc, NULL, GetCurrentThreadId());
    GetCursorPos(&_ptMouse);

    UINT uFlags = 0;
    while (iItem >= 0)
    {
        _TrackMenu(iItem, fKeyboard, uFlags);
        iItem = _iNext;
        fKeyboard = _fNextKeyboard;
        uFlags = TPM_NOANIMATION;       // only for the first one
    }

    if (hhook)
    {
        UnhookWindowsHookEx(hhook);
    }
    s_pmbTracking = NULL;

    // ESC only goes back by one level
    _fTracking = FALSE;
    _SetKeyboardMode(_fEscape ? _iOpen : -1);
}

void CMenuBar::_TrackMenu(int iItem, BOOL fKeyboard, UINT uFlags)
{
    _iOpen = iItem;
    _iNext = -1;
    _fNextKeyboard = FALSE;
    _fEscape = FALSE;
    _fOnSubmenu = FALSE;
    _fInSubmenu = FALSE;

    // Keep the menu off the button if there is no room below it
    TPMPARAMS tpm;
    tpm.cbSize = sizeof(tpm);
    SendMessage(_hwnd, TB_GETITEMRECT, iItem, (LPARAM)&tpm.rcExclude);
    MapWindowRect(_hwnd, HWND_DESKTOP, &tpm.rcExclude);

    int x = tpm.rcExclude.left;
    if (GetSystemMetrics(SM_MENUDROPALIGNMENT))
    {
        x = tpm.rcExclude.right;
        uFlags |= TPM_RIGHTALIGN;
    }

    if (fKeyboard && _chSubmenu)
    {
        // The same as if the user had pressed it in there
        PostMessage(_hwndOwner, WM_CHAR, _chSubmenu, 0);
    }
    else if (fKeyboard)
    {
        // The menu picks this up and selects the first command
        PostMessage(_hwndOwner, WM_KEYDOWN, VK_DOWN, 0);
    }
    _chSubmenu = 0;

    SendMessage(_hwnd, TB_PRESSBUTTON, IDM_MENUBARFIRST + iItem, TRUE);
    TrackPopupMenuEx(GetSubMenu(_hmenuBar, iItem), uFlags | TPM_VERTICAL,
                     x, tpm.rcExclude.bottom, _hwndOwner, &tpm);
    SendMessage(_hwnd, TB_PRESSBUTTON, IDM_MENUBARFIRST + iItem, FALSE);
}

// n.b. this also comes for shortcut menus, nobody looks at these flags then
void CMenuBar::OnMenuSelect(UINT uFlags, HMENU hmenu)
{
    if (hmenu)
    {
        _fOnSubmenu = (uFlags & MF_POPUP) && !(uFlags & (MF_GRAYED | MF_DISABLED));
        _fInSubmenu = (hmenu != GetSubMenu(_hmenuBar, _iOpen));
    }
}

// Closes the popup, and has _TrackMenus open another one
void CMenuBar::_SwitchTo(int iItem, BOOL fKeyboard)
{
    _iNext = iItem;
    _fNextKeyboard = fKeyboard;
    EndMenu();
}

// returns:
//      index of the button at a point on the screen, or -1 if there is none
int CMenuBar::_HitTest(POINT pt)
{
    if (WindowFromPoint(pt) != _hwnd)
    {
        return -1;
    }

    // n.b. TB_HITTEST returns other negative values for the empty space
    ScreenToClient(_hwnd, &pt);
    return max((int)SendMessage(_hwnd, TB_HITTEST, 0, (LPARAM)&pt), -1);
}

//***   CMenuBar::_OnMenuMessage
// NOTES
//  Sees all of the input while a popup is open.  Returns TRUE to keep it from
//  the menu.  The left and right arrow keys switch to another popup, unless the
//  menu needs them to open or close a submenu.
BOOL CMenuBar::_OnMenuMessage(const MSG *pmsg)
{
    // In here the mouse messages have screen coordinates
    POINT pt = { GET_X_LPARAM(pmsg->lParam), GET_Y_LPARAM(pmsg->lParam) };

    switch (pmsg->message)
    {
    case WM_MOUSEMOVE:
        // The menu gets one of these when it opens, even if the mouse is just
        // lying there while the user is on the keyboard
        if (pt.x != _ptMouse.x || pt.y != _ptMouse.y)
        {
            _ptMouse = pt;
            int iItem = _HitTest(pt);
            if (iItem >= 0 && iItem != _iOpen)
            {
                _SwitchTo(iItem, FALSE);
                return TRUE;
            }
        }
        break;

    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        // A second click closes the menu.  Without this the click would go on
        // to the toolbar, which would open it again.
        if (_HitTest(pt) == _iOpen)
        {
            EndMenu();
            return TRUE;
        }
        break;

    case WM_KEYDOWN:
        switch (pmsg->wParam)
        {
        case VK_LEFT:
        case VK_RIGHT:
            if (_cItems < 2 || ((pmsg->wParam == VK_LEFT) ? _fInSubmenu : _fOnSubmenu))
            {
                break;
            }
            _SwitchTo(_GetNextItem(_iOpen, (UINT)pmsg->wParam), TRUE);
            return TRUE;

        case VK_ESCAPE:
            // O.w. this only closes the submenu
            _fEscape = !_fInSubmenu;
            break;

        default:
            break;
        }
        break;

    default:
        break;
    }
    return FALSE;
}

LRESULT CALLBACK CMenuBar::s_MsgFilterProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode == MSGF_MENU && s_pmbTracking->_OnMenuMessage((const MSG *)lParam))
    {
        return TRUE;
    }
    return CallNextHookEx(NULL, nCode, wParam, lParam);
}
