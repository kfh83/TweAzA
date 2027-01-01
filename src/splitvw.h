//
//  Window with up to four panes and the splitters between them.
//
//          +------+----------------+
//          |      |      top       |
//          | left |                |
//          |      +----------------+
//          +------+     bottom     |
//          |  ad  |                |
//          +------+----------------+
//
//  The ad always has the same height, so there is no splitter above it.
//
//  All of the views derive from this class.  They create their panes in
//  v_OnCreate and store them in _rghwndPane.
//
#ifndef _SPLITVW_H
#define _SPLITVW_H

#include "advert.h"
#include "cwndproc.h"
#include "pane.h"

enum
{
    SP_LEFT = 0,                    // optional
    SP_TOP,                         // always visible
    SP_BOTTOM,
    SP_AD,                          // only together with SP_LEFT, and if there is room
    SP_MAX
};

// Sent to the frame when v_GetStatusText or v_IsCommandEnabled would return
// something else than before
#define FM_UPDATESTATUS             (WM_APP + 1)

class CSplitView : public CImpWndProc
{
public:
    BOOL Create(HWND hwndParent);

    BOOL HasPane(int iPane) const { return _rghwndPane[iPane] != NULL; }

    // Whether the user wants to see it.  It still goes away as long as there is no room for
    // it, that is what the second one is for.
    BOOL IsPaneVisible(int iPane) const { return _rghwndPane[iPane] && _rgfVisible[iPane]; }
    BOOL IsPaneShown(int iPane) const
    {
        return IsPaneVisible(iPane) && (GetWindowStyle(_rghwndPane[iPane]) & WS_VISIBLE);
    }
    void ShowPane(int iPane, BOOL fShow);

    virtual void v_GetStatusText(LPTSTR pszText, int cchText) PURE;
    virtual void v_SetFocus() PURE;

    // The list that Choose Columns is for, or NULL
    virtual HWND v_GetList() PURE;

    //
    // Commands that depend on what is selected in the view.  v_OnCommand
    // returns FALSE for the ones it doesn't know.
    //
    virtual BOOL v_IsCommandEnabled(UINT idCmd) PURE;
    virtual BOOL v_OnCommand(UINT idCmd) PURE;

protected:
    // The sizes are for the first time, after that the user has his own ones.  NO Localize:
    // pszName is for saving them, and NULL if there is no splitter.
    CSplitView(LPCTSTR pszName, int cxLeft, int cyBottom);

    // *** CImpWndProc override ***
    LRESULT v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    virtual BOOL v_OnCreate() PURE;
    virtual LRESULT v_OnNotify(LPNMHDR pnmh) PURE;

    // Right click or SHIFT+F10.  pt is in screen coordinates, or -1, -1 for the
    // keyboard.  Returns FALSE if hwndFrom doesn't have a menu.
    virtual BOOL v_OnContextMenu(HWND hwndFrom, POINT pt) PURE;

    // For the views that want to have SP_AD.  It goes away if the left pane would get
    // less than cyLeftMin pixels.
    BOOL _CreateAd(int cyLeftMin);

    HWND        _rghwndPane[SP_MAX];

private:
    enum
    {
        DRAG_NONE = 0,
        DRAG_LEFT,                  // between the left pane and the rest
        DRAG_BOTTOM                 // between the top and bottom panes
    };

    void _GetPaneRects(RECT *prgrc);
    int _HitTest(POINT pt);
    void _Layout();
    void _OnDrag(POINT pt);
    void _LoadSizes();
    void _SaveSizes();

    BOOL        _rgfVisible[SP_MAX];
    LPCTSTR     _pszName;
    int         _cxLeft;            // 96 DPI until WM_CREATE, pixels after
    int         _cyBottom;          // ditto
    int         _cyLeftMin;         // pixels, see _CreateAd
    CPane       _paneAd;
    CAdvert     _advert;
    int         _iDrag;             // DRAG_*
    int         _dDrag;             // from the mouse to the edge of the pane
};

#endif  // _SPLITVW_H
