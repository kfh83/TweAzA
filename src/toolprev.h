//---------------------------------------------------------------------------
// Small copy of the toolbars in the frame, to try out a skin.  If the skin has pictures
// for the window, it is a small copy of all of that.
//---------------------------------------------------------------------------
#ifndef _TOOLPREV_H
#define _TOOLPREV_H

#include "skinart.h"

class CToolbarPreview
{
public:
    CToolbarPreview();

    // The rebar has to be empty.  It should be disabled too, nothing happens when
    // somebody clicks the buttons.  The other one is an owner drawn static control at
    // the same place, only one of them is visible.
    BOOL Create(HWND hwndRebar, HWND hwndArt);

    // Call this while the rebar is still there
    void Destroy();

    // pszSkin is empty for our own icons
    void Update(LPCTSTR pszSkin, BOOL fCompact);

    // For the WM_DRAWITEM of the static control
    void Draw(const DRAWITEMSTRUCT *pdis);

private:
    enum
    {
        ROW_PLACES = 0,
        ROW_TOOLS,
        ROW_MAX
    };

    void _FillRow(int iRow, HIMAGELIST himl);
    void _DrawTitle(HDC hdc, const RECT *prcFrame);
    void _DrawRow(HDC hdc, int iRow, RECT *prc);

    HWND        _hwndRebar;
    HWND        _rghwndTB[ROW_MAX];
    HIMAGELIST  _rghiml[ROW_MAX];
    HWND        _hwndArt;
    HICON       _hicon;             // for the title bar
    CSkinArt    _art;
};

#endif  // _TOOLPREV_H
