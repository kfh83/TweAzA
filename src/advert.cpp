#include "precomp.h"
#include "advert.h"
#include "resource.h"
#include "skinart.h"
#include "util.h"

// NO Localize
static const TCHAR c_szAdvertClass[] = TEXT("TweAzAAdvert");

CAdvert::CAdvert() : _hbm(NULL), _cx(0), _cy(0)
{
}

BOOL CAdvert::Create(HWND hwndParent)
{
    BITMAP bm;
    _hbm = (HBITMAP)LoadImage(g_hinst, MAKEINTRESOURCE(IDB_ADVERT), IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION);
    if (!_hbm || !GetObject(_hbm, sizeof(bm), &bm))
    {
        return FALSE;
    }
    _cx = ScaleX(bm.bmWidth);
    _cy = ScaleX(bm.bmHeight);

    // The picture moves when the window gets another size
    return _CreateWindow(c_szAdvertClass, NULL, CS_HREDRAW | CS_VREDRAW, WS_CHILD | WS_VISIBLE, 0,
                         0, 0, hwndParent, NULL) != NULL;
}

// The picture goes in the middle.  If there is no room for all of it, both sides are
// cut off.
void CAdvert::_OnPaint()
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(_hwnd, &ps);
    if (hdc)
    {
        RECT rc;
        GetClientRect(_hwnd, &rc);
        int x = (rc.right - _cx) / 2;
        int y = (rc.bottom - _cy) / 2;

        BITMAP bm;
        HDC hdcMem = CreateCompatibleDC(hdc);
        if (hdcMem && GetObject(_hbm, sizeof(bm), &bm))
        {
            HGDIOBJ hbmOld = SelectObject(hdcMem, _hbm);
            SetStretchBltMode(hdc, HALFTONE);
            SetBrushOrgEx(hdc, 0, 0, NULL);
            StretchBlt(hdc, x, y, _cx, _cy, hdcMem, 0, 0, bm.bmWidth, bm.bmHeight, SRCCOPY);
            SelectObject(hdcMem, hbmOld);

            // Only what is around it, o.w. it blinks while somebody drags the splitter
            ExcludeClipRect(hdc, x, y, x + _cx, y + _cy);
        }
        DeleteDC(hdcMem);
        FillRect(hdc, &rc, g_skin.GetBrush(SKC_LIST));
        EndPaint(_hwnd, &ps);
    }
}

LRESULT CAdvert::v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_PAINT:
        _OnPaint();
        return 0;

    case WM_ERASEBKGND:
        return TRUE;

    case WM_DESTROY:
        DeleteObject(_hbm);
        _hbm = NULL;
        return 0;

    default:
        break;
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}
