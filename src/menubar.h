//---------------------------------------------------------------------------
// Menu bar that is really a toolbar, so that it can be a band in the rebar
//
// The popups belong to the owner.  It gets WM_INITMENUPOPUP, WM_MENUSELECT and
// WM_COMMAND the same way as with a real menu bar.
//
// If there is no room for all of the menus, it can also be a single one that has the
// others as submenus.  Their access keys still work with ALT.
//---------------------------------------------------------------------------
#ifndef _MENUBAR_H
#define _MENUBAR_H

// Posted to the owner, which has to call OpenMenu
#define FM_OPENMENU         (WM_APP + 5)    // wParam = index of the menu

// Sent to the owner when somebody starts to use the menu bar, and again when he is
// done.  The owner can have it hidden in the meantime.
#define FM_MENUACTIVE       (WM_APP + 19)   // wParam = TRUE or FALSE

class CMenuBar
{
public:
    CMenuBar();
    ~CMenuBar();

    // The toolbar starts out as a child of hwndOwner, a toolbar sends its
    // notifications to the window that it was created with
    BOOL Create(HWND hwndOwner, UINT idMenu, UINT idControl);
    HWND GetWindow() const { return _hwnd; }

    // SKC_* value, or -1 for a menu bar that looks like all others.  The owner has to
    // draw the background if there is a color.
    void SetTextColor(int iColor) { _iTextColor = iColor; }

    // Call this when the system settings have changed
    void UpdateFont();

    // Only one menu, with all of the others in it.  GetFullWidth is how many pixels they
    // need without that.
    void SetCompact(BOOL fCompact);
    int GetFullWidth() const { return _cxFull; }

    // The owner has to pass these on.  The ones that return a BOOL return TRUE
    // if the message has been taken care of.
    void OnThemeChanged();                      // WM_THEMECHANGED
    LRESULT OnCustomDraw(LPNMTBCUSTOMDRAW ptbcd);
    void OnDropDown(UINT idButton);             // TBN_DROPDOWN
    void OpenMenu(int iItem);                   // FM_OPENMENU
    void OnMenuSelect(UINT uFlags, HMENU hmenu);    // WM_MENUSELECT
    BOOL OnKeyMenu(TCHAR ch);                   // WM_SYSCOMMAND with SC_KEYMENU
    void OnDeactivate();
    BOOL IsMenuMessage(MSG *pmsg);              // for the message loop

protected:
    BOOL _CreateCompactMenu();
    void _FillBar(HMENU hmenuBar);
    void _SetKeyboardMode(int iItem);
    void _UpdateActive();
    void _ShowAccessKeys(BOOL fShow);
    void _TrackMenus(int iItem, BOOL fKeyboard);
    void _TrackMenu(int iItem, BOOL fKeyboard, UINT uFlags);
    void _SwitchTo(int iItem, BOOL fKeyboard);
    int _GetNextItem(int iItem, UINT vk);
    int _FindAccessKey(TCHAR ch);
    int _HitTest(POINT pt);
    BOOL _OnMenuMessage(const MSG *pmsg);

    static LRESULT CALLBACK s_MsgFilterProc(int nCode, WPARAM wParam, LPARAM lParam);
    static CMenuBar *s_pmbTracking;             // the one with an open popup

    HWND        _hwnd;
    HWND        _hwndOwner;
    HMENU       _hmenu;             // all of them
    HMENU       _hmenuCompact;      // a menu bar with only one, the submenus are from _hmenu
    HMENU       _hmenuBar;          // the one of these that is in the toolbar
    int         _cxFull;            // for _hmenu
    TCHAR       _chSubmenu;         // open this one in the compact menu, or 0
    HFONT       _hfont;
    HTHEME      _hTheme;            // NULL if the menu bar has no visual style
    int         _cItems;
    int         _iTextColor;        // see SetTextColor
    BOOL        _fAccessKeys;       // show the underlines
    BOOL        _fActive;           // from the last FM_MENUACTIVE
    BOOL        _fTracking;         // in _TrackMenus

    // The arrow keys are for us, but no popup is open.  That is what ALT does.
    BOOL        _fKeyboardMode;

    // While a popup is open
    int         _iOpen;
    int         _iNext;             // open this one when it is closed, or -1
    BOOL        _fNextKeyboard;
    BOOL        _fEscape;
    BOOL        _fOnSubmenu;        // the selected item opens one
    BOOL        _fInSubmenu;        // the selected item is in one
    POINT       _ptMouse;
};

#endif  // _MENUBAR_H
