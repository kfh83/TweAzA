#include "precomp.h"
#include "pane.h"
#include "skinart.h"
#include "util.h"

const TCHAR c_szPaneClass[] = TEXT("TweAzAPane");
const WCHAR c_wzToolbarTheme[] = L"Toolbar";

CPane::CPane() : _hwndChild(NULL), _hTheme(NULL), _idCmdClose(0), _cyCaption(0),
                 _fHot(FALSE), _fPressed(FALSE)
{
    _szTitle[0] = TEXT('\0');
}

BOOL CPane::Create(HWND hwndParent, UINT idsTitle, UINT idCmdClose)
{
    ASSERT(idsTitle || !idCmdClose);    // the button is part of the caption

    _idCmdClose = idCmdClose;
    if (idsTitle)
    {
        LoadString(g_hinst, idsTitle, _szTitle, ARRAYSIZE(_szTitle));
    }

    // n.b. no CS_HREDRAW.  It repaints the child too, every time we are sized.
    return _CreateWindow(c_szPaneClass, _szTitle, 0,
                         WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                         WS_EX_CONTROLPARENT | WS_EX_CLIENTEDGE,
                         0, 0, hwndParent, NULL) != NULL;
}

void CPane::SetChild(HWND hwndChild)
{
    _hwndChild = hwndChild;
    _Layout();
}

int CPane::GetHeightFor(int cyChild) const
{
    RECT rc = { 0, 0, 0, _cyCaption + cyChild };
    AdjustWindowRectEx(&rc, GetWindowStyle(_hwnd), FALSE, GetWindowExStyle(_hwnd));
    return rc.bottom - rc.top;
}

void CPane::_CloseTheme()
{
    if (_hTheme)
    {
        CloseThemeData(_hTheme);
        _hTheme = NULL;
    }
}

void CPane::_OpenTheme()
{
    _CloseTheme();
    _hTheme = OpenThemeData(_hwnd, c_wzToolbarTheme);
}

void CPane::_UpdateMetrics()
{
    HDC hdc = _szTitle[0] ? GetDC(_hwnd) : NULL;
    if (hdc)
    {
        TEXTMETRIC tm;
        HFONT hfontOld = SelectFont(hdc, g_hfontUI);
        GetTextMetrics(hdc, &tm);
        SelectFont(hdc, hfontOld);
        ReleaseDC(_hwnd, hdc);

        _cyCaption = tm.tmHeight + ScaleX(6);
    }
}

void CPane::_Layout()
{
    RECT rc;
    GetClientRect(_hwnd, &rc);

    // The close button has moved
    RECT rcCaption = rc;
    rcCaption.bottom = rcCaption.top + _cyCaption;
    InvalidateRect(_hwnd, &rcCaption, FALSE);

    if (_hwndChild)
    {
        rc.top += _cyCaption;
        SetWindowRect(_hwndChild, &rc);
    }
}

void CPane::_GetCloseRect(RECT *prc)
{
    GetClientRect(_hwnd, prc);
    prc->bottom = prc->top + _cyCaption;
    InflateRect(prc, -ScaleX(1), -ScaleX(1));
    prc->left = prc->right - (prc->bottom - prc->top);
}

void CPane::_InvalidateCloseButton()
{
    RECT rc;
    _GetCloseRect(&rc);
    InvalidateRect(_hwnd, &rc, FALSE);
}

void CPane::_DrawCloseButton(HDC hdc)
{
    RECT rc;
    _GetCloseRect(&rc);

    BOOL fDown = _fPressed && _fHot;

    if (_hTheme)
    {
        if (_fHot)
        {
            DrawThemeBackground(_hTheme, hdc, TP_BUTTON, fDown ? TS_PRESSED : TS_HOT, &rc, NULL);
        }
    }
    else if (_fHot)
    {
        DrawEdge(hdc, &rc, fDown ? BDR_SUNKENOUTER : BDR_RAISEDINNER, BF_RECT);
    }

    //
    // The glyph is 8 pixels wide and 7 high, with two pixel wide strokes
    //
    int cy = ScaleX(7);
    int x = rc.left + ((rc.right - rc.left) - cy - 1) / 2;
    int y = rc.top + ((rc.bottom - rc.top) - cy) / 2;
    if (fDown)
    {
        x++;
        y++;
    }

    HPEN hpen = CreatePen(PS_SOLID, 1, g_skin.GetColor(SKC_PANETEXT));
    if (hpen)
    {
        HPEN hpenOld = SelectPen(hdc, hpen);
        for (int i = 0; i < 2; i++)
        {
            MoveToEx(hdc, x + i, y, NULL);
            LineTo(hdc, x + i + cy, y + cy);
            MoveToEx(hdc, x + i, y + cy - 1, NULL);
            LineTo(hdc, x + i + cy, y - 1);
        }
        SelectPen(hdc, hpenOld);
        DeletePen(hpen);
    }
}

void CPane::_DrawCaption(HDC hdc, const RECT *prc)
{
    RECT rc = *prc;
    FillRect(hdc, &rc, g_skin.GetBrush(SKC_PANE));

    if (_idCmdClose)
    {
        RECT rcClose;
        _GetCloseRect(&rcClose);
        _DrawCloseButton(hdc);
        rc.right = rcClose.left;
    }
    rc.left += ScaleX(5);

    HFONT hfontOld = SelectFont(hdc, g_hfontUI);
    int iBkModeOld = SetBkMode(hdc, TRANSPARENT);
    COLORREF clrOld = SetTextColor(hdc, g_skin.GetColor(SKC_PANETEXT));
    DrawText(hdc, _szTitle, -1, &rc,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    SetTextColor(hdc, clrOld);
    SetBkMode(hdc, iBkModeOld);
    SelectFont(hdc, hfontOld);
}

// A flat line instead of the client edge.  What is left of the edge has the color of
// the list, which is next to most of it.
void CPane::_DrawEdge()
{
    HDC hdc = GetWindowDC(_hwnd);
    if (hdc)
    {
        RECT rc;
        GetWindowRect(_hwnd, &rc);
        OffsetRect(&rc, -rc.left, -rc.top);
        FrameRect(hdc, &rc, g_skin.GetBrush(SKC_BORDER));
        for (int i = GetSystemMetrics(SM_CXEDGE); i > 1; i--)
        {
            InflateRect(&rc, -1, -1);
            FrameRect(hdc, &rc, g_skin.GetBrush(SKC_LIST));
        }
        ReleaseDC(_hwnd, hdc);
    }
}

void CPane::_OnPaint()
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(_hwnd, &ps);
    if (hdc)
    {
        RECT rc;
        GetClientRect(_hwnd, &rc);
        rc.bottom = rc.top + _cyCaption;

        if (!IsRectEmpty(&rc))
        {
            // Off screen, o.w. the text blinks while the frame is being sized
            HDC hdcBuffer;
            HPAINTBUFFER hpb = BeginBufferedPaint(hdc, &rc, BPBF_COMPATIBLEBITMAP, NULL, &hdcBuffer);
            _DrawCaption(hpb ? hdcBuffer : hdc, &rc);
            if (hpb)
            {
                EndBufferedPaint(hpb, TRUE);
            }
        }

        EndPaint(_hwnd, &ps);
    }
}

void CPane::_OnMouseMove(POINT pt)
{
    RECT rc;
    _GetCloseRect(&rc);

    BOOL fHot = _idCmdClose && PtInRect(&rc, pt);
    if (fHot != _fHot)
    {
        _fHot = fHot;
        _InvalidateCloseButton();

        if (fHot)
        {
            TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, _hwnd, 0 };
            TrackMouseEvent(&tme);
        }
    }
}

void CPane::_OnButtonUp(POINT pt)
{
    if (_fPressed)
    {
        RECT rc;
        _GetCloseRect(&rc);

        _fPressed = FALSE;
        ReleaseCapture();
        _InvalidateCloseButton();

        if (PtInRect(&rc, pt))
        {
            _fHot = FALSE;
            SendCommand(_hwnd, _idCmdClose);
        }
    }
}

LRESULT CPane::v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };

    switch (uMsg)
    {
    case WM_CREATE:
        _OpenTheme();
        _UpdateMetrics();
        return 0;

    case WM_DESTROY:
        _CloseTheme();
        return 0;

    case WM_THEMECHANGED:
        _OpenTheme();
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;

    case WM_NCPAINT:
        if (g_skin.IsColorSet(SKC_BORDER))
        {
            _DrawEdge();
            return 0;
        }
        break;

    case WM_SETTINGCHANGE:
        _UpdateMetrics();
        _Layout();
        return 0;

    case WM_SIZE:
        _Layout();
        return 0;

    case WM_SETFOCUS:
        SetFocus(_hwndChild);
        return 0;

    case WM_ERASEBKGND:
        return 1;   // the child and the caption cover everything

    case WM_PAINT:
        _OnPaint();
        return 0;

    case WM_MOUSEMOVE:
        _OnMouseMove(pt);
        return 0;

    case WM_MOUSELEAVE:
        if (_fHot)
        {
            _fHot = FALSE;
            _InvalidateCloseButton();
        }
        return 0;

    case WM_LBUTTONDOWN:
        _OnMouseMove(pt);
        if (_fHot)
        {
            _fPressed = TRUE;
            SetCapture(hwnd);
            _InvalidateCloseButton();
        }
        else if (pt.y < _cyCaption)
        {
            SendMessage(GetParent(hwnd), PM_CAPTIONDOWN, (WPARAM)hwnd, lParam);
        }
        return 0;

    case WM_LBUTTONUP:
        _OnButtonUp(pt);
        return 0;

    case WM_CAPTURECHANGED:
        if (_fPressed)
        {
            _fPressed = FALSE;
            _InvalidateCloseButton();
        }
        return 0;

    case WM_COMMAND:
    case WM_NOTIFY:
    case WM_CONTEXTMENU:
        // The view that owns us is the one that knows about our child.
        // n.b. DefWindowProc would pass on WM_CONTEXTMENU as well, but with
        // our window in wParam instead of the child's
        return SendMessage(GetParent(hwnd), uMsg, wParam, lParam);

    default:
        break;
    }

    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}
