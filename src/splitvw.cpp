#include "precomp.h"
#include "splitvw.h"
#include "resource.h"
#include "util.h"

#define CX_SPLITTER         4       // all of these are at 96 DPI
#define CX_SIDEMIN          120
#define CX_MAINMIN          200
#define CX_INFO             340     // on the left or right, for the first time
#define CX_INFOMIN          240
#define CY_PANEMIN          80
#define CY_INFOROOM         130     // for SP_MAIN, with less than this there is no SP_INFO

const TCHAR c_szViewClass[] = TEXT("TweAzAView");

// NO Localize: options of the user, %s is the name of the view
static const TCHAR c_szSideWidth[]  = TEXT("%sPaneWidth");
static const TCHAR c_szInfoHeight[] = TEXT("%sPaneHeight");
static const TCHAR c_szInfoWidth[]  = TEXT("%sInfoWidth");
static const TCHAR c_szSideSide[]   = TEXT("%sPaneSide");
static const TCHAR c_szInfoSide[]   = TEXT("%sInfoSide");

CSplitView::CSplitView(LPCTSTR pszName, int cxSide, int cyInfo)
    : _pszName(pszName), _cxSide(cxSide), _cxInfo(CX_INFO), _cyInfo(cyInfo), _cySideMin(0),
      _iDrag(DRAG_NONE), _iDragPane(SP_SIDE), _dDrag(0), _iDragSide(PS_LEFT), _fMoving(FALSE)
{
    for (int i = 0; i < SP_MAX; i++)
    {
        _rghwndPane[i] = NULL;
        _rgfVisible[i] = TRUE;
        _rgiSide[i] = (i == SP_INFO) ? PS_BOTTOM : PS_LEFT;
    }
    _ptDrag.x = _ptDrag.y = 0;
    SetRectEmpty(&_rcDrag);
}

BOOL CSplitView::Create(HWND hwndParent)
{
    // The frame shows the view when the user switches to it
    return _CreateWindow(c_szViewClass, NULL, 0,
                         WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                         WS_EX_CONTROLPARENT, 0, 0, hwndParent, NULL) != NULL;
}

BOOL CSplitView::_CreateAd(int cySideMin)
{
    if (!_paneAd.Create(_hwnd, IDS_ADVERTISEMENT, 0) || !_advert.Create(_paneAd.GetWindow()))
    {
        return FALSE;
    }
    _paneAd.SetChild(_advert.GetWindow());
    _cySideMin = cySideMin;
    _rgfVisible[SP_AD] = !UserOption_Read(SZ_OPTHIDEAD, FALSE);
    _rghwndPane[SP_AD] = _paneAd.GetWindow();
    return TRUE;
}

void CSplitView::ShowPane(int iPane, BOOL fShow)
{
    ASSERT(iPane != SP_MAIN);

    if (_rghwndPane[iPane])
    {
        //
        // Don't leave the focus in a hidden window, o.w. IsDialogMessage
        // has nowhere to start from when the user hits TAB.
        //
        if (!fShow && IsChild(_rghwndPane[iPane], GetFocus()))
        {
            SetFocus(_rghwndPane[SP_MAIN]);
        }

        _rgfVisible[iPane] = fShow;
        _Layout();
    }
}

void CSplitView::MovePane(int iPane, int iSide)
{
    ASSERT(iPane == SP_INFO || (iPane == SP_SIDE && iSide <= PS_RIGHT));

    _rgiSide[iPane] = iSide;
    _Layout();
    _WriteOption((iPane == SP_SIDE) ? c_szSideSide : c_szInfoSide, iSide);
}

//****************************************************************************
//
//  Layout
//

// The one of the sizes that counts for where the pane is now
int *CSplitView::_GetPaneSize(int iPane)
{
    return (iPane == SP_SIDE) ? &_cxSide : _IsHorizontal(iPane) ? &_cxInfo : &_cyInfo;
}

int CSplitView::_GetMinSize(int iPane) const
{
    return ScaleX((iPane == SP_SIDE) ? CX_SIDEMIN : _IsHorizontal(iPane) ? CX_INFOMIN : CY_PANEMIN);
}

// Takes a pane with this size from one side of *prc, and the splitter next to it
static void _CutPane(RECT *prc, int iSide, int cPane, RECT *prcPane)
{
    int cSplitter = ScaleX(CX_SPLITTER);
    *prcPane = *prc;
    switch (iSide)
    {
    case PS_LEFT:
        prcPane->right = prc->left + cPane;
        prc->left = prcPane->right + cSplitter;
        break;

    case PS_RIGHT:
        prcPane->left = prc->right - cPane;
        prc->right = prcPane->left - cSplitter;
        break;

    case PS_TOP:
        prcPane->bottom = prc->top + cPane;
        prc->top = prcPane->bottom + cSplitter;
        break;

    default:
        prcPane->top = prc->bottom - cPane;
        prc->bottom = prcPane->top - cSplitter;
        break;
    }
}

//  --------------------------------------------------------------------------
//  CSplitView::_GetPaneRects
//
//  Arguments:  prgrc   =   Receives SP_MAX rectangles in client coordinates.
//                          Hidden panes get an empty rectangle, and so do the
//                          ones that there is no room for.
//
//  Returns:    <none>
//
//  Purpose:    Computes where the panes go.  The sizes the user picked are
//              only clamped here and never changed, so that making the frame
//              small and big again brings them back.
//
//  History:    2026-12-31  kfh         created
//  --------------------------------------------------------------------------

void CSplitView::_GetPaneRects(RECT *prgrc)
{
    RECT rc;
    GetClientRect(_hwnd, &rc);

    int cSplitter = ScaleX(CX_SPLITTER);

    SetRectEmpty(&prgrc[SP_SIDE]);
    SetRectEmpty(&prgrc[SP_INFO]);
    SetRectEmpty(&prgrc[SP_AD]);

    if (IsPaneVisible(SP_SIDE) && rc.right >= ScaleX(CX_SIDEMIN + CX_MAINMIN) + cSplitter)
    {
        int cx = min(_cxSide, rc.right - ScaleX(CX_MAINMIN));
        _CutPane(&rc, _rgiSide[SP_SIDE], max(cx, _GetMinSize(SP_SIDE)), &prgrc[SP_SIDE]);

        if (IsPaneVisible(SP_AD))
        {
            int yAd = rc.bottom - _paneAd.GetHeightFor(_advert.GetPictureHeight());
            if (yAd - cSplitter >= _cySideMin)
            {
                prgrc[SP_AD] = prgrc[SP_SIDE];
                prgrc[SP_AD].top = yAd;
                prgrc[SP_SIDE].bottom = yAd - cSplitter;
            }
        }
    }

    // What SP_MAIN needs to have left.  It is a list, so a few rows aren't enough if the other
    // one is going to stay that small too.
    BOOL fHorizontal = _IsHorizontal(SP_INFO);
    int cRoom = (fHorizontal ? rc.right - rc.left : rc.bottom - rc.top) - cSplitter;
    int cMin = _GetMinSize(SP_INFO);
    if (IsPaneVisible(SP_INFO) && cRoom >= cMin + ScaleX(fHorizontal ? CX_MAINMIN : CY_INFOROOM))
    {
        int c = min(*_GetPaneSize(SP_INFO), cRoom - ScaleX(fHorizontal ? CX_MAINMIN : CY_PANEMIN));
        _CutPane(&rc, _rgiSide[SP_INFO], max(c, cMin), &prgrc[SP_INFO]);
    }

    prgrc[SP_MAIN] = rc;
}

void CSplitView::_Layout()
{
    RECT rgrc[SP_MAX];
    _GetPaneRects(rgrc);

    // Same reason as in ShowPane, this is for the ones that there is no room for
    HWND hwndFocus = GetFocus();
    for (int i = 0; i < SP_MAX; i++)
    {
        if (i != SP_MAIN && IsPaneShown(i) && IsRectEmpty(&rgrc[i]) && IsChild(_rghwndPane[i], hwndFocus))
        {
            SetFocus(_rghwndPane[SP_MAIN]);
        }
    }

    HDWP hdwp = BeginDeferWindowPos(SP_MAX);
    for (int i = 0; i < SP_MAX && hdwp; i++)
    {
        if (IsPaneVisible(i) && (i == SP_MAIN || !IsRectEmpty(&rgrc[i])))
        {
            hdwp = DeferWindowPos(hdwp, _rghwndPane[i], NULL,
                                  rgrc[i].left, rgrc[i].top,
                                  max(rgrc[i].right - rgrc[i].left, 0),
                                  max(rgrc[i].bottom - rgrc[i].top, 0),
                                  SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
        else if (_rghwndPane[i])
        {
            hdwp = DeferWindowPos(hdwp, _rghwndPane[i], NULL, 0, 0, 0, 0,
                                  SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_HIDEWINDOW);
        }
    }

    if (hdwp)
    {
        EndDeferWindowPos(hdwp);
    }
}

//****************************************************************************
//
//  Dragging
//

// From the side of the pane that doesn't move while it is being sized
int CSplitView::_GetDistance(int iPane, const RECT *prcPane, POINT pt) const
{
    switch (_rgiSide[iPane])
    {
    case PS_LEFT:   return pt.x - prcPane->left;
    case PS_RIGHT:  return prcPane->right - pt.x;
    case PS_TOP:    return pt.y - prcPane->top;
    default:        return prcPane->bottom - pt.y;
    }
}

// returns:
//      the pane that the splitter at this place belongs to, or -1.  The gap above the ad
//      looks like one too, but isn't.
int CSplitView::_HitTest(POINT pt)
{
    RECT rgrc[SP_MAX];
    RECT rcClient;
    _GetPaneRects(rgrc);
    GetClientRect(_hwnd, &rcClient);

    static const int c_rgiPanes[] = { SP_SIDE, SP_INFO };
    for (int i = 0; i < ARRAYSIZE(c_rgiPanes); i++)
    {
        int iPane = c_rgiPanes[i];
        RECT rc = rgrc[iPane];
        if (IsRectEmpty(&rc))
        {
            continue;
        }
        if (iPane == SP_SIDE)
        {
            rc.bottom = rcClient.bottom;    // also next to the ad
        }

        int d = _GetDistance(iPane, &rc, pt);
        int cPane = _IsHorizontal(iPane) ? rc.right - rc.left : rc.bottom - rc.top;
        BOOL fBeside = _IsHorizontal(iPane) ? (pt.y >= rc.top && pt.y < rc.bottom) :
                                              (pt.x >= rc.left && pt.x < rc.right);

        // n.b. a pixel is part of what is right of it or below it
        int dFirst = cPane + (_rgiSide[iPane] == PS_RIGHT || _rgiSide[iPane] == PS_BOTTOM);
        if (fBeside && d >= dFirst && d < dFirst + ScaleX(CX_SPLITTER))
        {
            return iPane;
        }
    }
    return -1;
}

// returns:
//      SP_SIDE or SP_INFO, or -1 for the ones that can't be moved
int CSplitView::_FindPane(HWND hwndPane) const
{
    return (hwndPane == _rghwndPane[SP_SIDE]) ? SP_SIDE : (hwndPane == _rghwndPane[SP_INFO]) ? SP_INFO : -1;
}

// Where _iDragPane goes if the user lets go of it here.  This only looks at where everything
// was at the start, o.w. the pane would jump back and forth.
int CSplitView::_FindSide(POINT pt)
{
    if (PtInRect(&_rcDrag, pt))
    {
        return _iDragSide;
    }

    // The closest one.  The window is usually wider than it is high, so that is in percent.
    RECT rc;
    GetClientRect(_hwnd, &rc);
    int x = MulDiv(pt.x, 100, max(rc.right, 1));
    int y = MulDiv(pt.y, 100, max(rc.bottom, 1));
    const int rgd[] = { x, 100 - x, y, 100 - y };
    C_ASSERT(ARRAYSIZE(rgd) == PS_MAX);

    int iSide = PS_LEFT;
    for (int i = 1; i < ((_iDragPane == SP_SIDE) ? PS_TOP : PS_MAX); i++)
    {
        if (rgd[i] < rgd[iSide])
        {
            iSide = i;
        }
    }
    return iSide;
}

void CSplitView::_StartSizing(int iPane, POINT pt)
{
    RECT rgrc[SP_MAX];
    _GetPaneRects(rgrc);
    const RECT *prc = &rgrc[iPane];

    _iDrag = DRAG_SIZE;
    _iDragPane = iPane;
    _dDrag = (_IsHorizontal(iPane) ? prc->right - prc->left : prc->bottom - prc->top) -
             _GetDistance(iPane, prc, pt);
    SetCapture(_hwnd);
}

void CSplitView::_StartMoving(int iPane, POINT pt)
{
    RECT rgrc[SP_MAX];
    _GetPaneRects(rgrc);

    _iDrag = DRAG_MOVE;
    _iDragPane = iPane;
    _iDragSide = _rgiSide[iPane];
    _ptDrag = pt;
    _rcDrag = rgrc[iPane];
    _fMoving = FALSE;
    SetCapture(_hwnd);
}

void CSplitView::_OnDragSize(POINT pt)
{
    RECT rgrc[SP_MAX];
    _GetPaneRects(rgrc);
    const RECT *prc = &rgrc[_iDragPane];
    const RECT *prcMain = &rgrc[SP_MAIN];

    // It can only take something from SP_MAIN
    BOOL fHorizontal = _IsHorizontal(_iDragPane);
    int cMax = fHorizontal ? (prc->right - prc->left) + (prcMain->right - prcMain->left) - ScaleX(CX_MAINMIN) :
                             (prc->bottom - prc->top) + (prcMain->bottom - prcMain->top) - ScaleX(CY_PANEMIN);
    int c = min(_GetDistance(_iDragPane, prc, pt) + _dDrag, cMax);
    *_GetPaneSize(_iDragPane) = max(c, _GetMinSize(_iDragPane));

    _Layout();
    UpdateWindow(_hwnd);
}

// The pane goes there right away, the same way as the bands of a rebar
void CSplitView::_OnDragMove(POINT pt)
{
    if (!_fMoving && abs(pt.x - _ptDrag.x) <= GetSystemMetrics(SM_CXDRAG) &&
        abs(pt.y - _ptDrag.y) <= GetSystemMetrics(SM_CYDRAG))
    {
        return;
    }
    _fMoving = TRUE;
    SetCursor(LoadCursor(NULL, IDC_SIZEALL));

    int iSide = _FindSide(pt);
    if (iSide != _rgiSide[_iDragPane])
    {
        _rgiSide[_iDragPane] = iSide;
        _Layout();
        UpdateWindow(_hwnd);
    }
}

// Only saves what the user has just changed
void CSplitView::_OnDragDone()
{
    BOOL fSide = (_iDragPane == SP_SIDE);
    if (_iDrag == DRAG_SIZE)
    {
        _WriteOption(fSide ? c_szSideWidth : _IsHorizontal(SP_INFO) ? c_szInfoWidth : c_szInfoHeight,
                     UnscaleX(*_GetPaneSize(_iDragPane)));
    }
    else if (_rgiSide[_iDragPane] != _iDragSide)
    {
        _WriteOption(fSide ? c_szSideSide : c_szInfoSide, _rgiSide[_iDragPane]);
    }
    _iDrag = DRAG_NONE;
}

// For a right click on the caption, the same as in the View menu of the frame
void CSplitView::_ShowPaneMenu(int iPane, POINT pt)
{
    // WARNING!  Must be in the same order as the PS_* values
    static const UINT c_rgids[] = { IDS_PANE_LEFT, IDS_PANE_RIGHT, IDS_PANE_TOP, IDS_PANE_BOTTOM };
    C_ASSERT(ARRAYSIZE(c_rgids) == PS_MAX);

    HMENU hmenu = CreatePopupMenu();
    if (!hmenu)
    {
        return;
    }

    // n.b. the commands start at 1, 0 is for none
    int cSides = (iPane == SP_SIDE) ? PS_TOP : PS_MAX;
    for (int i = 0; i < cSides; i++)
    {
        TCHAR szText[40];
        LoadString(g_hinst, c_rgids[i], szText, ARRAYSIZE(szText));
        AppendMenu(hmenu, MF_STRING, i + 1, szText);
    }
    CheckMenuRadioItem(hmenu, 1, cSides, _rgiSide[iPane] + 1, MF_BYCOMMAND);

    // The frame doesn't know these commands, so it doesn't get to see them
    int idCmd = TrackPopupMenu(hmenu, TPM_LEFTALIGN | TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
                               pt.x, pt.y, 0, GetAncestor(_hwnd, GA_ROOT), NULL);
    DestroyMenu(hmenu);
    if (idCmd > 0)
    {
        MovePane(iPane, idCmd - 1);
    }
}

//****************************************************************************
//
//  Options
//

int CSplitView::_ReadOption(LPCTSTR pszFormat, int iDefault)
{
    TCHAR szOption[40];
    wnsprintf(szOption, ARRAYSIZE(szOption), pszFormat, _pszName);
    return UserOption_Read(szOption, iDefault);
}

// Failure is nonfatal, the pane just is where it was before the next time
void CSplitView::_WriteOption(LPCTSTR pszFormat, int iValue)
{
    TCHAR szOption[40];
    wnsprintf(szOption, ARRAYSIZE(szOption), pszFormat, _pszName);
    UserOption_Write(szOption, iValue);
}

// n.b. _GetPaneRects takes care of the sizes that make no sense
void CSplitView::_LoadOptions()
{
    if (_pszName)
    {
        _cxSide = _ReadOption(c_szSideWidth, _cxSide);
        _cxInfo = _ReadOption(c_szInfoWidth, _cxInfo);
        _cyInfo = _ReadOption(c_szInfoHeight, _cyInfo);

        int iSide = _ReadOption(c_szSideSide, PS_LEFT);
        int iInfo = _ReadOption(c_szInfoSide, PS_BOTTOM);
        _rgiSide[SP_SIDE] = (iSide == PS_RIGHT) ? PS_RIGHT : PS_LEFT;
        _rgiSide[SP_INFO] = (iInfo >= 0 && iInfo < PS_MAX) ? iInfo : PS_BOTTOM;
    }
    _cxSide = ScaleX(_cxSide);
    _cxInfo = ScaleX(_cxInfo);
    _cyInfo = ScaleX(_cyInfo);
}

LRESULT CSplitView::v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };

    switch (uMsg)
    {
    case WM_CREATE:
        _LoadOptions();
        return v_OnCreate() ? 0 : -1;

    case WM_SIZE:
        _Layout();
        return 0;

    case WM_ERASEBKGND:
        return Util_EraseBackground(hwnd, (HDC)wParam);

    case WM_SETTINGCHANGE:
        // The caption of the ad may need more room now.  The frame tells the panes
        // too, but only after us.
        if (_rghwndPane[SP_AD])
        {
            SendMessage(_rghwndPane[SP_AD], uMsg, wParam, lParam);
            _Layout();
        }
        return 0;

    case WM_SETCURSOR:
        if ((HWND)wParam == hwnd && LOWORD(lParam) == HTCLIENT)
        {
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);

            int iPane = _HitTest(pt);
            if (iPane >= 0)
            {
                SetCursor(LoadCursor(NULL, _IsHorizontal(iPane) ? IDC_SIZEWE : IDC_SIZENS));
                return TRUE;
            }
        }
        break;

    case WM_LBUTTONDOWN:
        {
            int iPane = _HitTest(pt);
            if (iPane >= 0)
            {
                _StartSizing(iPane, pt);
            }
        }
        return 0;

    case PM_CAPTIONDOWN:
        {
            int iPane = _FindPane((HWND)wParam);
            if (iPane >= 0)
            {
                MapWindowPoints((HWND)wParam, hwnd, &pt, 1);
                _StartMoving(iPane, pt);
            }
        }
        return 0;

    case WM_MOUSEMOVE:
        if (_iDrag == DRAG_SIZE)
        {
            _OnDragSize(pt);
        }
        else if (_iDrag == DRAG_MOVE)
        {
            _OnDragMove(pt);
        }
        return 0;

    case WM_LBUTTONUP:
        if (_iDrag != DRAG_NONE)
        {
            ReleaseCapture();
        }
        return 0;

    case WM_CAPTURECHANGED:
        if (_iDrag != DRAG_NONE)
        {
            _OnDragDone();
        }
        return 0;

    case WM_NOTIFY:
        ListView_RedrawBackground((LPNMHDR)lParam);
        return v_OnNotify((LPNMHDR)lParam);

    case WM_CONTEXTMENU:
        // n.b. this only comes from the pane itself if it was the caption
        if (_FindPane((HWND)wParam) >= 0)
        {
            _ShowPaneMenu(_FindPane((HWND)wParam), pt);
            return 0;
        }
        if (v_OnContextMenu((HWND)wParam, pt))
        {
            return 0;
        }
        break;

    default:
        break;
    }

    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}
