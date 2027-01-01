//---------------------------------------------------------------------------
// A bitmap that turns into water when somebody touches it
//---------------------------------------------------------------------------
#ifndef _WATER_H
#define _WATER_H

#include "cwndproc.h"

class CWater : public CImpWndProc
{
public:
    CWater();

    // The window has a client edge around the bitmap, which can have any size and
    // any number of colors.  FALSE if there is no memory for it.
    BOOL Create(HWND hwndParent, UINT idBitmap, int x, int y);

    // Lets some text move up over the bitmap, again and again.  The water bends that
    // too.  Lines that start with a * are bold.  Call this only once.
    void SetCredits(LPCTSTR pszText, HFONT hfont);

protected:
    // *** CImpWndProc override ***
    LRESULT v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    BOOL _LoadImage(UINT idBitmap);
    void _Free();
    void _DrawCredits();
    void _Push(int x, int y, int iDepth);
    void _Drag(const POINT *ppt);
    void _StartTimer();
    void _Start();
    void _Step();
    BOOL _Render();
    void _OnTimer();
    void _OnPaint();

    int         _cx;                // of the bitmap, for the DPI of the user
    int         _cy;
    BITMAPINFO  _bmi;               // for both of the images
    DWORD       *_prgbImage;        // the bitmap, with the credits on top of it
    DWORD       *_prgbFrame;        // the same with waves, only good if there are any
    DWORD       *_prgbBack;         // the bitmap without credits, NULL if it has none
    HBITMAP     _hbmText;           // all of the credits, as wide as the bitmap
    DWORD       *_prgbText;         // its pixels, see SetCredits
    int         _cyText;
    int         _yText;             // row of it that is at the top, can be negative
    int         _cxWater;           // one height for every block of pixels, and
    int         _cyWater;           // one more on every side that nobody sees
    short       *_pNow;             // height of the water
    short       *_pBefore;          // one step earlier
    BOOL        _fRunning;          // the timer is
    BOOL        _fWaves;            // the water is moving
    BOOL        _fBetween;          // the last frame was between two steps
    int         _cCalm;             // frames in a row without anything to see
    POINT       _ptLast;            // of the mouse, while it is dragging
};

#endif  // _WATER_H
