//
//  Window with up to four panes and the splitters between them.  This is where they are
//  until the user moves them:
//
//          +------+----------------+
//          |      |      main      |
//          | side |                |
//          |      +----------------+
//          +------+      info      |
//          |  ad  |                |
//          +------+----------------+
//
//  The side pane can also be on the right, and info on any side of main.  The side pane
//  always has the whole height, and info gets what is left of it.
//
//  The ad goes wherever the side pane is.  It always has the same height, so there is no
//  splitter above it.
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
    SP_SIDE = 0,                    // optional
    SP_MAIN,                        // always visible
    SP_INFO,
    SP_AD,                          // only together with SP_SIDE, and if there is room
    SP_MAX
};

// Where a pane is, seen from SP_MAIN.  WARNING!  These are saved for the user, and have to be
// in the same order as the IDM_PANE_* commands.
enum
{
    PS_LEFT = 0,
    PS_RIGHT,
    PS_TOP,                         // the last two are only for SP_INFO
    PS_BOTTOM,
    PS_MAX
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

    // PS_* value, only for SP_SIDE and SP_INFO.  The view remembers it for the user.
    int GetPaneSide(int iPane) const { return _rgiSide[iPane]; }
    void MovePane(int iPane, int iSide);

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
    // pszName is for saving them, and NULL if there is only SP_MAIN.
    CSplitView(LPCTSTR pszName, int cxSide, int cyInfo);

    // *** CImpWndProc override ***
    LRESULT v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    virtual BOOL v_OnCreate() PURE;
    virtual LRESULT v_OnNotify(LPNMHDR pnmh) PURE;

    // Right click or SHIFT+F10.  pt is in screen coordinates, or -1, -1 for the
    // keyboard.  Returns FALSE if hwndFrom doesn't have a menu.
    virtual BOOL v_OnContextMenu(HWND hwndFrom, POINT pt) PURE;

    // For the views that want to have SP_AD.  It goes away if the side pane would get
    // less than cySideMin pixels.
    BOOL _CreateAd(int cySideMin);

    HWND        _rghwndPane[SP_MAX];

private:
    enum
    {
        DRAG_NONE = 0,
        DRAG_SIZE,                  // the splitter next to _iDragPane
        DRAG_MOVE                   // the caption of it
    };

    BOOL _IsHorizontal(int iPane) const { return _rgiSide[iPane] == PS_LEFT || _rgiSide[iPane] == PS_RIGHT; }
    int *_GetPaneSize(int iPane);
    int _GetMinSize(int iPane) const;
    int _GetDistance(int iPane, const RECT *prcPane, POINT pt) const;
    void _GetPaneRects(RECT *prgrc);
    int _HitTest(POINT pt);
    int _FindPane(HWND hwndPane) const;
    int _FindSide(POINT pt);
    void _Layout();
    void _StartSizing(int iPane, POINT pt);
    void _StartMoving(int iPane, POINT pt);
    void _OnDragSize(POINT pt);
    void _OnDragMove(POINT pt);
    void _OnDragDone();
    void _ShowPaneMenu(int iPane, POINT pt);
    int _ReadOption(LPCTSTR pszFormat, int iDefault);
    void _WriteOption(LPCTSTR pszFormat, int iValue);
    void _LoadOptions();

    BOOL        _rgfVisible[SP_MAX];
    int         _rgiSide[SP_MAX];   // PS_*
    LPCTSTR     _pszName;
    int         _cxSide;            // 96 DPI until WM_CREATE, pixels after
    int         _cxInfo;            // ditto, on the left or right
    int         _cyInfo;            // ditto, at the top or bottom
    int         _cySideMin;         // pixels, see _CreateAd
    CPane       _paneAd;
    CAdvert     _advert;
    int         _iDrag;             // DRAG_*
    int         _iDragPane;
    int         _dDrag;             // DRAG_SIZE: from the mouse to the edge of the pane
    POINT       _ptDrag;            // DRAG_MOVE: where the mouse was at the start, the pane,
    RECT        _rcDrag;            // and its PS_* value.  It goes back there when the mouse
    int         _iDragSide;         // does.
    BOOL        _fMoving;           // o.w. it may just be a click
};

#endif  // _SPLITVW_H
