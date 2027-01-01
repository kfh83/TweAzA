//---------------------------------------------------------------------------
// The small window that slides out next to the notification area
//
// It goes away by itself, and never takes the focus from anybody.
//---------------------------------------------------------------------------
#ifndef _ALERT_H
#define _ALERT_H

#include "cwndproc.h"

#define FM_ALERTCLICKED     (WM_APP + 15)   // posted, wParam = ALERT_*

// What an alert can be about.  Every one has its own background, icon and title.
enum
{
    ALERT_UPDATES = 0,
    ALERT_DONE,                     // the queue has installed everything
    ALERT_FAILED,                   // or not
    ALERT_MAX
};

// What goes on top of the background, in the pixels of its bitmap
typedef struct tagALERTLAYOUT
{
    POINT       ptIcon;
    int         cxIcon;             // 0 for none
    RECT        rcText;             // the title, and the text below it
    COLORREF    clrTitle;
    COLORREF    clrText;
} ALERTLAYOUT;

// The one for our own bitmaps, and for everything that a skin doesn't say.  The parameters
// are the size of the bitmap.
void Alert_GetLayout(int cx, int cy, ALERTLAYOUT *pal);

// Whether the user wants to have them
BOOL Alert_IsEnabled();

class CAlert : public CImpWndProc
{
public:
    CAlert();

    // hwndNotify gets FM_ALERTCLICKED
    void Initialize(HWND hwndNotify) { _hwndNotify = hwndNotify; }
    void Destroy();

    // There is only one at a time, the others have to wait.  An alert replaces the
    // one that is waiting with the same iAlert, that is old news then.
    void Show(int iAlert, LPCTSTR pszText);

protected:
    // *** CImpWndProc override ***
    LRESULT v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _ShowNext();
    BOOL _Start(int iAlert);
    BOOL _Draw(int iAlert);
    void _DrawContents(HDC hdc, int iAlert, const ALERTLAYOUT *pal);
    void _FindPlace();
    void _Slide(int cyVisible);
    void _SetPhase(int iPhase);
    void _OnTimer();
    void _OnPaint();
    void _Close();

    HWND        _hwndNotify;
    TCHAR       _rgszWaiting[ALERT_MAX][256];   // text of the ones that have to wait, or empty
    int         _iAlert;            // the one that is showing
    int         _iPhase;            // PHASE_*
    DWORD       _dwPhaseStart;
    HBITMAP     _hbm;               // all of it, sliding only shows a part
    int         _cx;
    int         _cy;
    int         _x;
    int         _yEdge;             // where it slides out from
    BOOL        _fDown;             // the taskbar is at the top
};

#endif  // _ALERT_H
