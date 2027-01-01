//---------------------------------------------------------------------------
// Main window: menu, toolbars, status bar and the current view
//---------------------------------------------------------------------------
#ifndef _FRAME_H
#define _FRAME_H

#include "alert.h"
#include "installer.h"
#include "menubar.h"
#include "tray.h"
#include "update.h"
#include "views.h"

// Also for the second instance, which looks for the window of the first one
extern const TCHAR c_szFrameClass[];

// dwData of a WM_COPYDATA with the full path of a modpack, from somebody who has opened one
// while we were running already
#define FCD_OPENFILE        0x50575401

// Status bar parts, from left to right.  Only the ones with something to say are
// there, see CFrame::_SetStatusParts.
enum
{
    PART_CONNECTION = 0,
    PART_VIEW,
    PART_UPDATES,
    PART_QUEUE,
    PART_PROGRESS,
    PART_ENGINE,
    PART_MAX
};

enum
{
    VIEW_NEWS = 0,                  // same order as IDM_VIEW_*
    VIEW_MODS,
    VIEW_SEARCH,
    VIEW_QUEUE,
    VIEW_MAX
};

// Rebar bands
enum
{
    BAND_MENU = 1,                  // not there if the menu is in the title bar
    BAND_PLACES,
    BAND_QUICKSEARCH,
    BAND_TOOLS
};

typedef struct tagTOOLDEF
{
    UINT    idCmd;                  // 0 for a separator
    UINT    ids;                    // label
    int     iImage;                 // II_*
    BYTE    fsStyle;                // BTNS_*
} TOOLDEF;

class CFrame : public CImpWndProc
{
public:
    CFrame();

    // fBackground is for only the icon in the notification area.  If the user doesn't have
    // that one, there is a window anyway.
    BOOL Create(int nCmdShow, BOOL fBackground);

    // Imports a modpack, as soon as nobody is busy with something else
    void OpenFile(LPCTSTR pszPath);

    // For the message loop.  TRUE if the message was for the menu bar.
    BOOL IsMenuMessage(MSG *pmsg) { return _menubar.IsMenuMessage(pmsg); }

protected:
    // *** CImpWndProc override ***
    LRESULT v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    BOOL _OnCreate();
    void _OnCommand(UINT idCmd);
    LRESULT _OnNotify(LPNMHDR pnmh);
    void _OnInitMenuPopup(HMENU hmenu);
    void _OnMenuSelect(UINT idCmd, UINT uFlags, HMENU hmenu);
    void _OnSettingChange(UINT uMsg, WPARAM wParam, LPARAM lParam);

    HWND _CreateToolbar(UINT id, HIMAGELIST himl);
    void _SetButtons(HWND hwndTB, const TOOLDEF *ptd, int ctd);
    void _SetButtonText(HWND hwndTB, UINT idCmd, UINT ids);
    BOOL _CreateBars();
    void _UpdatePlaces();
    void _AddBand(int iBand, UINT id, HWND hwndChild, UINT fStyle, LPCTSTR pszText);
    void _UpdateBand(UINT id, HWND hwndTB);
    void _UpdateOverflow();
    void _ShowOverflow(const NMREBARCHEVRON *pnmrc);
    BOOL _CreateStatusBar();
    BOOL _IsPartVisible(int iPart);
    void _SetStatusParts();
    void _SetStatusText(int iPart, LPCTSTR pszText, UINT idIcon = 0);
    void _DrawUpdates(const DRAWITEMSTRUCT *pdis);
    int _HitTestStatus(POINT pt);
    void _OnStatusClick(POINT pt);
    void _UpdateConnectionStatus();
    void _OnConnection(BOOL fConnected);
    void _Ping();
    void _UpdateStatus();
    void _UpdateQueueStatus();
    void _UpdateUpdatesStatus(BOOL fChecked);
    void _UpdateEngineStatus();
    void _OnQueueChanged();
    void _OnQueueProgress();
    void _OnQueueDone(int cWorked, int cFailed);
    void _OnLibraryChanged();
    int _GetUpdatesText(LPTSTR pszText, int cchText);
    void _ShowUpdates();
    void _TellUpdates();
    BOOL _IsBusy();
    void _OpenNextFile();
    void _CheckWindhawk();
    void _OfferWindhawk();
    void _CheckAppUpdate();
    void _OnAppUpdate(DOWNLOAD *pdl);
    void _OfferAppUpdate();
    void _ShowAppUpdate(const APPUPDATE *pau);
    void _ShowOptions();
    void _ApplyOptions();
    void _ApplyViewOptions();
    void _ToggleViewOption(LPCTSTR pszName);
    void _UpdateIcons();
    void _ShowFirst(int nCmdShow);
    int _LoadPlacement(int nCmdShow);
    void _SavePlacement();
    void _ShowFrame();
    void _OnTray(UINT uMsg);
    void _OnAlertClicked(int iAlert);

    // The skin, see frameart.cpp
    void _UpdateSkin();
    void _UpdateBars();
    void _UpdateMenuBar();
    void _UpdateRegion();
    void _UpdateTitleWidth();
    void _GetFrameMargins(RECT *prc);
    void _GetInnerRect(RECT *prc);
    void _GetCaptionRect(RECT *prc);
    void _InvalidateCaption();
    int _GetCaptionRight();
    void _PositionMenuBar();
    void _DrawCaption(HDC hdc);
    void _DrawFrame(HDC hdc, const RECT *prcPaint);
    void _DrawBarBackground(HWND hwndTB, HDC hdc);
    LRESULT _DrawToolbar(LPNMTBCUSTOMDRAW ptbcd);
    BOOL _GetTabRowRect(RECT *prc);
    void _DrawRebar(HDC hdc);
    LRESULT _DrawBand(const NMCUSTOMDRAW *pnmcd);
    void _DrawOverflowButton(HDC hdc, UINT id);
    BOOL _IsStatusSkinned();
    BOOL _IsStatusFixed();
    int _GetStatusHeight();
    void _DrawStatus(HDC hdc);
    void _OnNcCalcSize(RECT *prc);
    LRESULT _OnNcHitTest(POINT pt);
    int _HitTestButton(POINT pt);
    void _SetHotButton(int iButton);
    void _OnFrameButtonUp(POINT pt);
    BOOL _OnFrameMessage(UINT uMsg, WPARAM wParam, LPARAM lParam, LRESULT *plres);
    static LRESULT CALLBACK s_RebarProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
                                        UINT_PTR uIdSubclass, DWORD_PTR dwRef);
    static LRESULT CALLBACK s_StatusProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
                                         UINT_PTR uIdSubclass, DWORD_PTR dwRef);

    void _GetEdgeRect(RECT *prc);
    void _OnPaint();
    void _Layout();
    void _SizeQuickSearch();
    void _SetView(int iView);
    static LPCTSTR s_GetPaneOption(int iView, int iPane);
    void _LoadPanes();
    void _TogglePane(int iPane);
    void _UpdatePaneMenu(HMENU hmenu);
    void _ToggleStatusBar();
    void _UpdateButtons();
    void _QuickSearch();
    void _UpdateQuickSearch();

    CMenuBar        _menubar;
    HWND            _hwndRebar;
    HWND            _hwndPlaces;            // switches between the views
    HWND            _hwndTools;             // commands of the current view
    HWND            _hwndQuickSearch;
    HWND            _hwndStatus;
    HWND            _hwndProgress;          // child of the status bar
    TCHAR           _rgszPart[PART_MAX][160];   // text of the parts, may be empty
    UINT            _rgidIcon[PART_MAX];    // IDI_* in front of the text, or 0
    BOOL            _fUpdates;              // PART_UPDATES is a link
    RECT            _rcUpdates;             // the text of it, in the status bar
    UINT            _idConnection;          // IDI_* for the last download from SZ_MODSHOST
    BOOL            _fPingDue;              // as soon as somebody looks at us again
    int             _iEngine;               // WHS_*
    HICON           _rghicon[2];            // ICON_SMALL and ICON_BIG, for the frame itself
    HICON           _rghiconStatus[IDI_LASTSTATUS - IDI_FIRSTSTATUS + 1];
    BOOL            _fFramed;               // the skin has the frame of the window
    BOOL            _fRegion;               // the window has one
    BOOL            _fActive;               // only kept up to date with _fFramed
    int             _iHotButton;            // SKB_* below the mouse, or -1
    int             _iPressedButton;        // ditto, while the mouse button is down
    int             _cxTitle;               // the longest one, in the title bar of the skin
    BOOL            _fHideMenu;             // until somebody uses the keyboard to get there
    BOOL            _fMenuActive;
    TCHAR           _szHelp[128];           // for a menu, in the status bar

    BOOL            _fShown;                // the window has been visible
    int             _nFirstShow;            // how to show it the first time, before that
    BOOL            _fQuiet;                // nobody has asked for the updates
    LPTSTR          _pszOpenFile;           // from OpenFile, NULL if there is none
    HWND            _hwndFocus;             // to restore on activation
    BOOL            _fWatching;             // FM_MODSCHANGED is going to come
    UINT            _idAppUpdate;           // from Update_Check, or 0
    BOOL            _fOfferUpdate;          // as soon as nobody is busy with something else
    APPUPDATE       _au;                    // ditto, the new version

    CTrayIcon       _tray;
    CAlert          _alert;
    CInstaller      _installer;
    CNewsView       _viewNews;
    CModsView       _viewMods;
    CSearchView     _viewSearch;
    CQueueView      _viewQueue;
    CSplitView      *_rgpView[VIEW_MAX];
    int             _iView;                 // VIEW_*, or -1 before the first one
};

#endif  // _FRAME_H
