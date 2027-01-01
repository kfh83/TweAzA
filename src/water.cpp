#include "precomp.h"
#include "water.h"
#include "util.h"

////////////////////////////////////////////////////////////////////////////
//
// water.cpp
//
// The water is a height for every block of 4x4 pixels, at two points in time.  The
// next height is the average of the four neighbors, times two, minus what it was
// one step earlier.  That is all it takes to make waves that move, meet each other
// and come back from the edges.
//
// There is only one step for two frames.  The frame in between shows the average
// of two steps, which makes the waves slow without making them jump.
//
// Where the water is sloped we look at another place of the bitmap, and make it
// lighter or darker.
//
// The credits are a part of the bitmap for all of that.  They move by one pixel in
// every other frame, so there is nothing to do for them in the frames between.
//
// This is meant to be cheap.  There are only small integers that get added and
// shifted, all of the heights fit into the first level cache of an Athlon, and
// everything that can be done for a whole block at once is.  The timer only runs
// while there is something to see.
//
////////////////////////////////////////////////////////////////////////////

#define IDT_WATER           1
#define WATER_DELAY         15      // ms, the system makes that 64 frames per second
#define CALM_FRAMES         4

#define MAX_LIGHT           96      // has to be less than 128, see _Lighten

#define CXY_BLOCK           4       // pixels, larger is coarser and cheaper
#define CXY_PUSH            10      // radius of what the mouse touches, in pixels
#define DEPTH_CLICK         600
#define DEPTH_DRAG          300

#define CY_FADE             36      // credits come and go in here, at 96 DPI
#define CY_LINEGAP          3       // ditto, between two lines of them

const TCHAR c_szWaterClass[] = TEXT("TweAzAWater");

CWater::CWater() : _cx(0), _cy(0), _prgbImage(NULL), _prgbFrame(NULL), _prgbBack(NULL),
                   _hbmText(NULL), _prgbText(NULL), _cyText(0), _yText(0), _cxWater(0), _cyWater(0),
                   _pNow(NULL), _pBefore(NULL), _fRunning(FALSE), _fWaves(FALSE), _fBetween(FALSE),
                   _cCalm(0)
{
    ZeroMemory(&_bmi, sizeof(_bmi));
    ZeroMemory(&_ptLast, sizeof(_ptLast));
}

BOOL CWater::Create(HWND hwndParent, UINT idBitmap, int x, int y)
{
    if (!_LoadImage(idBitmap))
    {
        _Free();
        return FALSE;
    }

    if (!_CreateWindow(c_szWaterClass, NULL, 0, WS_CHILD, WS_EX_CLIENTEDGE, 0, 0, hwndParent, NULL))
    {
        _Free();
        return FALSE;
    }

    RECT rc = { 0, 0, _cx, _cy };
    AdjustWindowRectEx(&rc, WS_CHILD, FALSE, WS_EX_CLIENTEDGE);
    SetWindowPos(_hwnd, NULL, x, y, rc.right - rc.left, rc.bottom - rc.top,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    return TRUE;
}

// Gets the bitmap with 32 bits for every pixel, the top row first.  It is larger if
// the user has a higher DPI.
BOOL CWater::_LoadImage(UINT idBitmap)
{
    HBITMAP hbm = (HBITMAP)LoadImage(g_hinst, MAKEINTRESOURCE(idBitmap), IMAGE_BITMAP, 0, 0,
                                     LR_CREATEDIBSECTION);
    BITMAP bm;
    BOOL fRet = FALSE;
    if (hbm && ScaleX(96) != 96 && GetObject(hbm, sizeof(bm), &bm))
    {
        HBITMAP hbmScaled = (HBITMAP)CopyImage(hbm, IMAGE_BITMAP, ScaleX(bm.bmWidth), ScaleX(bm.bmHeight),
                                               LR_CREATEDIBSECTION);
        if (hbmScaled)
        {
            DeleteBitmap(hbm);
            hbm = hbmScaled;
        }
    }
    if (hbm && GetObject(hbm, sizeof(bm), &bm) && bm.bmWidth >= CXY_BLOCK && bm.bmHeight >= CXY_BLOCK)
    {
        _cx = bm.bmWidth;
        _cy = bm.bmHeight;
        _cxWater = (_cx + CXY_BLOCK - 1) / CXY_BLOCK + 2;
        _cyWater = (_cy + CXY_BLOCK - 1) / CXY_BLOCK + 2;
        _bmi.bmiHeader.biSize        = sizeof(_bmi.bmiHeader);
        _bmi.bmiHeader.biWidth       = _cx;
        _bmi.bmiHeader.biHeight      = -_cy;
        _bmi.bmiHeader.biPlanes      = 1;
        _bmi.bmiHeader.biBitCount    = 32;
        _bmi.bmiHeader.biCompression = BI_RGB;

        SIZE_T cPixels = (SIZE_T)_cx * _cy;
        _prgbImage = (DWORD *)LocalAlloc(LMEM_FIXED, cPixels * sizeof(DWORD));
        _prgbFrame = (DWORD *)LocalAlloc(LMEM_FIXED, cPixels * sizeof(DWORD));
        _pNow      = (short *)LocalAlloc(LPTR, _cxWater * _cyWater * sizeof(short));
        _pBefore   = (short *)LocalAlloc(LPTR, _cxWater * _cyWater * sizeof(short));

        HDC hdc = GetDC(NULL);
        if (hdc && _prgbImage && _prgbFrame && _pNow && _pBefore)
        {
            fRet = (GetDIBits(hdc, hbm, 0, _cy, _prgbImage, &_bmi, DIB_RGB_COLORS) == _cy);
        }
        if (hdc)
        {
            ReleaseDC(NULL, hdc);
        }
    }
    if (hbm)
    {
        DeleteBitmap(hbm);
    }
    return fRet;
}

void CWater::_Free()
{
    LocalFree(_prgbImage);
    LocalFree(_prgbFrame);
    LocalFree(_prgbBack);
    LocalFree(_pNow);
    LocalFree(_pBefore);
    if (_hbmText)
    {
        DeleteBitmap(_hbmText);
        _hbmText = NULL;
    }
    _prgbImage = _prgbFrame = _prgbBack = _prgbText = NULL;
    _pNow = _pBefore = NULL;
}

//****************************************************************************
//
//  Credits
//

//***   CWater::SetCredits
// NOTES
//  The text is white with a black shadow, so that it can be read on every bitmap.
//  In _prgbText green is how much there is of the text, and blue is the same for the
//  shadow.  Drawing one over the other takes care of the pixels that have both.
void CWater::SetCredits(LPCTSTR pszText, HFONT hfont)
{
    // ClearType would have another number for every color
    LOGFONT lf = { 0 };
    GetObject(hfont, sizeof(lf), &lf);
    lf.lfQuality = ANTIALIASED_QUALITY;
    HFONT hfontText = CreateFontIndirect(&lf);
    lf.lfWeight = FW_BOLD;
    HFONT hfontBold = CreateFontIndirect(&lf);

    int cLines = 1;
    for (LPCTSTR psz = pszText; *psz; psz++)
    {
        if (*psz == TEXT('\n'))
        {
            cLines++;
        }
    }

    HDC hdc = CreateCompatibleDC(NULL);
    if (hdc && hfontText && hfontBold)
    {
        TEXTMETRIC tm = { 0 };
        HFONT hfontOld = SelectFont(hdc, hfontBold);
        GetTextMetrics(hdc, &tm);
        int cyLine = tm.tmHeight + ScaleX(CY_LINEGAP);
        _cyText = cLines * cyLine;

        BITMAPINFO bmi = _bmi;
        void *pvBits;
        bmi.bmiHeader.biHeight = -_cyText;
        _hbmText = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &pvBits, NULL, 0);
        _prgbBack = _hbmText ? (DWORD *)LocalAlloc(LMEM_FIXED, (SIZE_T)_cx * _cy * sizeof(DWORD)) : NULL;
        if (_prgbBack)
        {
            HBITMAP hbmOld = SelectBitmap(hdc, _hbmText);
            SetBkMode(hdc, TRANSPARENT);
            LPCTSTR psz = pszText;
            for (int i = 0; i < cLines; i++)
            {
                int cch = StrCSpn(psz, TEXT("\n"));
                LPCTSTR pszNext = psz + cch + 1;    // n.b. the last one doesn't use this
                BOOL fBold = (*psz == TEXT('*'));
                if (fBold)
                {
                    psz++;
                    cch--;
                }
                SelectFont(hdc, fBold ? hfontBold : hfontText);

                RECT rc = { 1, i * cyLine + 1, _cx + 1, (i + 1) * cyLine + 1 };
                const UINT uFormat = DT_CENTER | DT_SINGLELINE | DT_NOPREFIX;
                SetTextColor(hdc, RGB(0, 0, 255));
                DrawText(hdc, psz, cch, &rc, uFormat);
                OffsetRect(&rc, -1, -1);
                SetTextColor(hdc, RGB(0, 255, 0));
                DrawText(hdc, psz, cch, &rc, uFormat);
                psz = pszNext;
            }
            SelectBitmap(hdc, hbmOld);
            GdiFlush();

            // The first time it starts in the middle, nobody wants to wait for it
            CopyMemory(_prgbBack, _prgbImage, (SIZE_T)_cx * _cy * sizeof(DWORD));
            _prgbText = (DWORD *)pvBits;
            _yText = -_cy / 2;
            _DrawCredits();
            InvalidateRect(_hwnd, NULL, FALSE);
            _StartTimer();
        }
        SelectFont(hdc, hfontOld);
    }

    if (hdc)
    {
        DeleteDC(hdc);
    }
    if (hfontText)
    {
        DeleteFont(hfontText);
    }
    if (hfontBold)
    {
        DeleteFont(hfontBold);
    }
}

// Makes a new _prgbImage
void CWater::_DrawCredits()
{
    CopyMemory(_prgbImage, _prgbBack, (SIZE_T)_cx * _cy * sizeof(DWORD));

    int cyFade = min(ScaleX(CY_FADE), _cy / 2);
    int yLast = min(_cy, _cyText - _yText);
    for (int y = max(0, -_yText); y < yLast; y++)
    {
        UINT uFade = min(min(y, _cy - 1 - y) * 256 / cyFade, 256);
        const DWORD *prgbFrom = _prgbText + (_yText + y) * _cx;
        DWORD *prgbTo = _prgbImage + y * _cx;
        for (int x = 0; x < _cx; x++)
        {
            DWORD rgb = prgbFrom[x];
            if (rgb)
            {
                // What is left of the bitmap, two of the colors at once
                UINT uText = (((rgb >> 8) & 0xFF) * uFade) >> 8;
                UINT uShadow = ((rgb & 0xFF) * uFade) >> 8;
                UINT uBack = 256 - min(uText + uShadow, 255);
                DWORD rgbBack = prgbTo[x];
                prgbTo[x] = (((((rgbBack & 0xFF00FF) * uBack) >> 8) & 0xFF00FF) |
                             ((((rgbBack & 0x00FF00) * uBack) >> 8) & 0x00FF00)) + uText * 0x010101;
            }
        }
    }
}

//****************************************************************************
//
//  Mouse
//

// Pushes the water down to a depth, never any further than that.  Otherwise the
// waves would get higher and higher while somebody is dragging.  The outermost
// heights always stay 0, that is what the waves bounce off from.
//
// n.b. x and y are pixels, so that this moves smoothly.  It doesn't have to be as
// cheap as the rest, nobody has that many mice.
void CWater::_Push(int x, int y, int iDepth)
{
    const int c_iSquare = CXY_PUSH * CXY_PUSH;
    int xLast = min((x + CXY_PUSH) / CXY_BLOCK + 1, _cxWater - 2);
    int yLast = min((y + CXY_PUSH) / CXY_BLOCK + 1, _cyWater - 2);
    for (int yTo = max((y - CXY_PUSH) / CXY_BLOCK + 1, 1); yTo <= yLast; yTo++)
    {
        for (int xTo = max((x - CXY_PUSH) / CXY_BLOCK + 1, 1); xTo <= xLast; xTo++)
        {
            // From the middle of the block
            int dx = (xTo - 1) * CXY_BLOCK + CXY_BLOCK / 2 - x;
            int dy = (yTo - 1) * CXY_BLOCK + CXY_BLOCK / 2 - y;
            int iInside = c_iSquare - dx * dx - dy * dy;
            if (iInside > 0)
            {
                short *p = &_pNow[yTo * _cxWater + xTo];
                int iHeight = -iDepth * iInside / c_iSquare;
                if (iHeight < *p)
                {
                    *p = (short)iHeight;
                }
            }
        }
    }
}

// Goes all the way from the last point, the mouse can be a lot faster than we are
void CWater::_Drag(const POINT *ppt)
{
    int dx = ppt->x - _ptLast.x;
    int dy = ppt->y - _ptLast.y;
    if (dx || dy)
    {
        int cSteps = max(abs(dx), abs(dy)) / CXY_BLOCK + 1;
        for (int i = 1; i <= cSteps; i++)
        {
            _Push(_ptLast.x + dx * i / cSteps, _ptLast.y + dy * i / cSteps, DEPTH_DRAG);
        }
        _ptLast = *ppt;
        _Start();
    }
}

//****************************************************************************
//
//  Water
//

// n.b. setting a timer again also starts it over, and the mouse is faster than the
// timer.  It would never get to its end while somebody is dragging.
void CWater::_StartTimer()
{
    if (!_fRunning)
    {
        _fRunning = (SetTimer(_hwnd, IDT_WATER, WATER_DELAY, NULL) != 0);
    }
}

void CWater::_Start()
{
    _cCalm = 0;
    if (!_fWaves)
    {
        // There may be a WM_PAINT before the next frame
        _fWaves = TRUE;
        _Render();
    }
    _StartTimer();
}

void CWater::_Step()
{
    int cx = _cxWater;
    for (int y = 1; y < _cyWater - 1; y++)
    {
        const short *p = _pNow + y * cx + 1;
        short *pNext = _pBefore + y * cx + 1;
        for (int x = cx - 2; x > 0; x--, p++, pNext++)
        {
            int i = ((p[-1] + p[1] + p[-cx] + p[cx]) >> 1) - *pNext;

            // Loses a 32nd of its height, but never less than 1.  It would go on
            // forever otherwise.
            i -= (i > 0) ? (i + 31) >> 5 : i >> 5;
            *pNext = (short)i;
        }
    }

    short *pOld = _pBefore;
    _pBefore = _pNow;
    _pNow = pOld;
}

//***   _Lighten
// NOTES
//  Adds to all three colors at once, and each of them stops at 255.  rgbAdd has the
//  same number below 128 in every byte, so the lower seven bits can't run over into
//  the next color.  If the eighth bit is set in both of them, that color was too
//  much and gets all of its bits.
static __forceinline DWORD _Lighten(DWORD rgb, DWORD rgbAdd)
{
    DWORD rgbSum = (rgb & 0x7F7F7F) + rgbAdd;
    DWORD rgbHigh = rgb & 0x808080;
    DWORD rgbOver = rgbHigh & rgbSum;
    return rgbSum | rgbHigh | ((rgbOver << 1) - (rgbOver >> 7));
}

// returns:
//      FALSE if this is just the bitmap
BOOL CWater::_Render()
{
    BOOL fWaves = FALSE;
    int cx = _cx;
    int cxWater = _cxWater;
    const short *pOther = _fBetween ? _pBefore : _pNow;
    for (int y = 0; y < _cy; y += CXY_BLOCK)
    {
        // The last ones may be cut off
        int cyBlock = min(CXY_BLOCK, _cy - y);
        const short *p1 = _pNow + (y / CXY_BLOCK + 1) * cxWater + 1;
        const short *p2 = pOther + (y / CXY_BLOCK + 1) * cxWater + 1;
        for (int x = 0; x < cx; x += CXY_BLOCK, p1++, p2++)
        {
            int cxBlock = min(CXY_BLOCK, cx - x);

            // The sum of both is twice as high as the average.  n.b. this is not a
            // shift, small slopes have to be the same in both directions.
            int dx = (p1[-1] + p2[-1] - p1[1] - p2[1]) / 32;
            int dy = (p1[-cxWater] + p2[-cxWater] - p1[cxWater] - p2[cxWater]) / 32;
            fWaves |= (dx | dy);

            int xFrom = min(max(x + dx, 0), cx - cxBlock);
            int yFrom = min(max(y + dy, 0), _cy - cyBlock);
            const DWORD *prgbFrom = _prgbImage + yFrom * cx + xFrom;
            DWORD *prgbTo = _prgbFrame + y * cx + x;

            // Darker is lighter for the opposite color
            int iLight = (dx + dy) * 4;
            DWORD rgbFlip = (iLight < 0) ? 0xFFFFFF : 0;
            DWORD rgbAdd = min(abs(iLight), MAX_LIGHT);
            rgbAdd |= (rgbAdd << 8) | (rgbAdd << 16);
            for (int i = cyBlock; i > 0; i--, prgbFrom += cx, prgbTo += cx)
            {
                for (int j = 0; j < cxBlock; j++)
                {
                    prgbTo[j] = _Lighten(prgbFrom[j] ^ rgbFlip, rgbAdd) ^ rgbFlip;
                }
            }
        }
    }
    return fWaves != 0;
}

void CWater::_OnTimer()
{
    _fBetween = !_fBetween;
    BOOL fScroll = _prgbText && !_fBetween;
    if (fScroll)
    {
        _yText++;
        if (_yText >= _cyText)
        {
            _yText = -_cy;
        }
        _DrawCredits();
    }

    if (_fWaves)
    {
        if (_fBetween)
        {
            _Step();
        }

        if (_Render())
        {
            _cCalm = 0;
        }
        else if (++_cCalm >= CALM_FRAMES)
        {
            _fWaves = FALSE;
            ZeroMemory(_pNow, _cxWater * _cyWater * sizeof(short));
            ZeroMemory(_pBefore, _cxWater * _cyWater * sizeof(short));
        }
    }
    else if (!fScroll)
    {
        if (!_prgbText)
        {
            KillTimer(_hwnd, IDT_WATER);
            _fRunning = FALSE;
        }
        return;
    }

    // Not later, that would be after everything that the mouse has to say
    InvalidateRect(_hwnd, NULL, FALSE);
    UpdateWindow(_hwnd);
}

void CWater::_OnPaint()
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(_hwnd, &ps);
    if (hdc)
    {
        SetDIBitsToDevice(hdc, 0, 0, _cx, _cy, 0, 0, 0, _cy, _fWaves ? _prgbFrame : _prgbImage,
                          &_bmi, DIB_RGB_COLORS);
        EndPaint(_hwnd, &ps);
    }
}

LRESULT CWater::v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_DESTROY:
        KillTimer(hwnd, IDT_WATER);
        return 0;

    case WM_NCDESTROY:
        _Free();
        break;

    case WM_ERASEBKGND:
        return 1;       // the frame covers all of it

    case WM_PAINT:
        _OnPaint();
        return 0;

    case WM_TIMER:
        _OnTimer();
        return 0;

    case WM_LBUTTONDOWN:
        SetCapture(hwnd);
        _ptLast.x = GET_X_LPARAM(lParam);
        _ptLast.y = GET_Y_LPARAM(lParam);
        _Push(_ptLast.x, _ptLast.y, DEPTH_CLICK);
        _Start();
        return 0;

    case WM_MOUSEMOVE:
        if (GetCapture() == hwnd)
        {
            POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            _Drag(&pt);
        }
        return 0;

    case WM_LBUTTONUP:
        if (GetCapture() == hwnd)
        {
            ReleaseCapture();
        }
        return 0;

    default:
        break;
    }

    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}
