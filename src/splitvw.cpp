#include "precomp.h"
#include "splitvw.h"
#include "resource.h"
#include "util.h"

#define CX_SPLITTER         4       // all of these are at 96 DPI
#define CX_LEFTMIN          120
#define CX_RIGHTMIN         200
#define CY_PANEMIN          80
#define CY_BOTTOMROOM       130     // with less than this there is only the top pane

const TCHAR c_szViewClass[] = TEXT("TweAzAView");

// NO Localize: options with the sizes, %s is the name of the view
static const TCHAR c_szLeftOption[]   = TEXT("%sPaneWidth");
static const TCHAR c_szBottomOption[] = TEXT("%sPaneHeight");

CSplitView::CSplitView(LPCTSTR pszName, int cxLeft, int cyBottom)
    : _pszName(pszName), _cxLeft(cxLeft), _cyBottom(cyBottom), _cyLeftMin(0), _iDrag(DRAG_NONE), _dDrag(0)
{
    for (int i = 0; i < SP_MAX; i++)
    {
        _rghwndPane[i] = NULL;
        _rgfVisible[i] = TRUE;
    }
}

BOOL CSplitView::Create(HWND hwndParent)
{
    // The frame shows the view when the user switches to it
    return _CreateWindow(c_szViewClass, NULL, 0,
                         WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                         WS_EX_CONTROLPARENT, 0, 0, hwndParent, NULL) != NULL;
}

BOOL CSplitView::_CreateAd(int cyLeftMin)
{
    if (!_paneAd.Create(_hwnd, IDS_ADVERTISEMENT, 0) || !_advert.Create(_paneAd.GetWindow()))
    {
        return FALSE;
    }
    _paneAd.SetChild(_advert.GetWindow());
    _cyLeftMin = cyLeftMin;
    _rgfVisible[SP_AD] = !UserOption_Read(SZ_OPTHIDEAD, FALSE);
    _rghwndPane[SP_AD] = _paneAd.GetWindow();
    return TRUE;
}

void CSplitView::ShowPane(int iPane, BOOL fShow)
{
    ASSERT(iPane != SP_TOP);

    if (_rghwndPane[iPane])
    {
        //
        // Don't leave the focus in a hidden window, o.w. IsDialogMessage
        // has nowhere to start from when the user hits TAB.
        //
        if (!fShow && IsChild(_rghwndPane[iPane], GetFocus()))
        {
            SetFocus(_rghwndPane[SP_TOP]);
        }

        _rgfVisible[iPane] = fShow;
        _Layout();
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

    int cxSplitter = ScaleX(CX_SPLITTER);

    SetRectEmpty(&prgrc[SP_LEFT]);
    SetRectEmpty(&prgrc[SP_BOTTOM]);
    SetRectEmpty(&prgrc[SP_AD]);

    if (IsPaneVisible(SP_LEFT) && rc.right >= ScaleX(CX_LEFTMIN + CX_RIGHTMIN) + cxSplitter)
    {
        int cx = min(_cxLeft, rc.right - ScaleX(CX_RIGHTMIN));
        cx = max(cx, ScaleX(CX_LEFTMIN));

        SetRect(&prgrc[SP_LEFT], 0, 0, cx, rc.bottom);
        rc.left = cx + cxSplitter;

        if (IsPaneVisible(SP_AD))
        {
            int yAd = rc.bottom - _paneAd.GetHeightFor(_advert.GetPictureHeight());
            if (yAd - cxSplitter >= _cyLeftMin)
            {
                SetRect(&prgrc[SP_AD], 0, yAd, cx, rc.bottom);
                prgrc[SP_LEFT].bottom = yAd - cxSplitter;
            }
        }
    }

    if (IsPaneVisible(SP_BOTTOM) && rc.bottom >= ScaleX(CY_PANEMIN + CY_BOTTOMROOM) + cxSplitter)
    {
        int cy = min(_cyBottom, rc.bottom - cxSplitter - ScaleX(CY_PANEMIN));
        cy = max(cy, ScaleX(CY_PANEMIN));

        SetRect(&prgrc[SP_BOTTOM], rc.left, rc.bottom - cy, rc.right, rc.bottom);
        rc.bottom -= cy + cxSplitter;
    }

    prgrc[SP_TOP] = rc;
}

void CSplitView::_Layout()
{
    RECT rgrc[SP_MAX];
    _GetPaneRects(rgrc);

    // Same reason as in ShowPane, this is for the ones that there is no room for
    HWND hwndFocus = GetFocus();
    for (int i = 0; i < SP_MAX; i++)
    {
        if (i != SP_TOP && IsPaneShown(i) && IsRectEmpty(&rgrc[i]) && IsChild(_rghwndPane[i], hwndFocus))
        {
            SetFocus(_rghwndPane[SP_TOP]);
        }
    }

    HDWP hdwp = BeginDeferWindowPos(SP_MAX);
    for (int i = 0; i < SP_MAX && hdwp; i++)
    {
        if (IsPaneVisible(i) && (i == SP_TOP || !IsRectEmpty(&rgrc[i])))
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

// The panes cover everything but the splitters, so we only have to find out
// which one it is.  The gap above the ad looks like one too, but isn't.
int CSplitView::_HitTest(POINT pt)
{
    RECT rgrc[SP_MAX];
    _GetPaneRects(rgrc);

    if (IsPaneVisible(SP_LEFT) && pt.x < rgrc[SP_TOP].left)
    {
        return (pt.x >= rgrc[SP_LEFT].right) ? DRAG_LEFT : DRAG_NONE;
    }
    if (IsPaneVisible(SP_BOTTOM) && pt.y >= rgrc[SP_TOP].bottom)
    {
        return DRAG_BOTTOM;
    }
    return DRAG_NONE;
}

void CSplitView::_OnDrag(POINT pt)
{
    RECT rc;
    GetClientRect(_hwnd, &rc);

    if (_iDrag == DRAG_LEFT)
    {
        int cxMax = rc.right - ScaleX(CX_RIGHTMIN);
        _cxLeft = max(min(pt.x + _dDrag, cxMax), ScaleX(CX_LEFTMIN));
    }
    else
    {
        int cyMax = rc.bottom - ScaleX(CX_SPLITTER) - ScaleX(CY_PANEMIN);
        _cyBottom = max(min(rc.bottom - pt.y + _dDrag, cyMax), ScaleX(CY_PANEMIN));
    }

    _Layout();
    UpdateWindow(_hwnd);
}

// n.b. _GetPaneRects takes care of the ones that make no sense
void CSplitView::_LoadSizes()
{
    if (_pszName)
    {
        TCHAR szOption[40];
        wnsprintf(szOption, ARRAYSIZE(szOption), c_szLeftOption, _pszName);
        _cxLeft = UserOption_Read(szOption, _cxLeft);
        wnsprintf(szOption, ARRAYSIZE(szOption), c_szBottomOption, _pszName);
        _cyBottom = UserOption_Read(szOption, _cyBottom);
    }
    _cxLeft = ScaleX(_cxLeft);
    _cyBottom = ScaleX(_cyBottom);
}

// Only the one that the user has just changed.  Failure is nonfatal, the pane just has
// the old size the next time.
void CSplitView::_SaveSizes()
{
    if (_pszName)
    {
        TCHAR szOption[40];
        BOOL fLeft = (_iDrag == DRAG_LEFT);
        wnsprintf(szOption, ARRAYSIZE(szOption), fLeft ? c_szLeftOption : c_szBottomOption, _pszName);
        UserOption_Write(szOption, UnscaleX(fLeft ? _cxLeft : _cyBottom));
    }
}

LRESULT CSplitView::v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };

    switch (uMsg)
    {
    case WM_CREATE:
        _LoadSizes();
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

            int iHit = _HitTest(pt);
            if (iHit != DRAG_NONE)
            {
                SetCursor(LoadCursor(NULL, (iHit == DRAG_LEFT) ? IDC_SIZEWE : IDC_SIZENS));
                return TRUE;
            }
        }
        break;

    case WM_LBUTTONDOWN:
        _iDrag = _HitTest(pt);
        if (_iDrag != DRAG_NONE)
        {
            RECT rgrc[SP_MAX];
            _GetPaneRects(rgrc);

            if (_iDrag == DRAG_LEFT)
            {
                _dDrag = rgrc[SP_LEFT].right - pt.x;
            }
            else
            {
                _dDrag = pt.y - rgrc[SP_BOTTOM].top;
            }
            SetCapture(hwnd);
        }
        return 0;

    case WM_MOUSEMOVE:
        if (_iDrag != DRAG_NONE)
        {
            _OnDrag(pt);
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
            _SaveSizes();
            _iDrag = DRAG_NONE;
        }
        return 0;

    case WM_NOTIFY:
        ListView_RedrawBackground((LPNMHDR)lParam);
        return v_OnNotify((LPNMHDR)lParam);

    case WM_CONTEXTMENU:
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
