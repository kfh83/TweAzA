//---------------------------------------------------------------------------
// Picture for the Advertisement pane.  It doesn't advertise anything, and nothing
// happens when somebody clicks it.
//---------------------------------------------------------------------------
#ifndef _ADVERT_H
#define _ADVERT_H

#include "cwndproc.h"

class CAdvert : public CImpWndProc
{
public:
    CAdvert();
    BOOL Create(HWND hwndParent);

    // In pixels of the screen
    int GetPictureHeight() const { return _cy; }

protected:
    // *** CImpWndProc override ***
    LRESULT v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _OnPaint();

    HBITMAP     _hbm;
    int         _cx;                // of the picture on the screen
    int         _cy;
};

#endif  // _ADVERT_H
