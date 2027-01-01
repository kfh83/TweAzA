//---------------------------------------------------------------------------
// Our icon in the notification area
//
// This has nothing to do with the one that Windhawk itself has there.
//---------------------------------------------------------------------------
#ifndef _TRAY_H
#define _TRAY_H

// Whether the user wants to have it.  Saved for the user, not in Windhawk's
// options.
BOOL Tray_IsEnabled();
LONG Tray_Enable(BOOL fEnable);

class CTrayIcon
{
public:
    CTrayIcon();

    //
    // hwnd gets uMsg for everything that happens to the icon.  lParam is a
    // message for the mouse, WM_CONTEXTMENU, or one of the NIN_* values.
    //
    void Create(HWND hwnd, UINT uMsg);
    void Destroy();

    // Adds or removes the icon, call this after Tray_Enable
    void Update();

    // Call this when there is another skin
    void UpdateIcon();

    // FALSE also if the system doesn't want to have it
    BOOL IsVisible() const { return _fVisible; }

    void ShowTip(LPCTSTR pszText);

    // Says where the window has gone, but only the very first time
    void ShowFirstTip();

    // Adds the icon again if the taskbar has been started again.  Returns FALSE
    // if uMsg is about something else.
    BOOL OnMessage(UINT uMsg);

private:
    void _InitData(NOTIFYICONDATA *pnid);

    HWND        _hwnd;
    UINT        _uMsg;
    UINT        _uTaskbarCreated;
    HICON       _hicon;
    BOOL        _fVisible;
};

#endif  // _TRAY_H
