//---------------------------------------------------------------------------
// Pane with a client edge, an optional caption strip with a close button, and
// one child window
//
// The edge goes around the caption too, so the child must not have its own.
//---------------------------------------------------------------------------
#ifndef _PANE_H
#define _PANE_H

#include "cwndproc.h"

// Sent to the parent when the user may be about to drag the caption.  wParam = HWND of the
// pane, lParam = where the mouse is in it.
#define PM_CAPTIONDOWN      (WM_APP + 100)

class CPane : public CImpWndProc
{
public:
    CPane();

    // idsTitle is the text of the caption.  0 = no caption
    // idCmdClose is sent to the frame by the close button.  0 = no button
    BOOL Create(HWND hwndParent, UINT idsTitle, UINT idCmdClose);
    void SetChild(HWND hwndChild);

    // How high the pane has to be for a child with this height
    int GetHeightFor(int cyChild) const;

protected:
    // *** CImpWndProc override ***
    LRESULT v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _OnPaint();
    void _DrawEdge();
    void _DrawCaption(HDC hdc, const RECT *prc);
    void _OnMouseMove(POINT pt);
    void _OnButtonUp(POINT pt);
    void _OpenTheme();
    void _CloseTheme();
    void _UpdateMetrics();
    void _Layout();
    void _DrawCloseButton(HDC hdc);
    void _GetCloseRect(RECT *prc);
    void _InvalidateCloseButton();

    HWND        _hwndChild;
    HTHEME      _hTheme;            // toolbar button, for the close button
    UINT        _idCmdClose;
    int         _cyCaption;
    TCHAR       _szTitle[80];

    BOOL        _fHot;
    BOOL        _fPressed;
};

#endif  // _PANE_H
