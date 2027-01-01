//---------------------------------------------------------------------------
// Pictures and colors of a skin, for the window and the alerts.  The icons are up to skin.h.
//
// This works like the skins of Ares.  There is one bitmap for every part of the
// window with all of its pieces in it, and skin.ini says where they are.  skinart.cpp
// has the whole format.
//---------------------------------------------------------------------------
#ifndef _SKINART_H
#define _SKINART_H

#include "alert.h"

// The parts of the window that can have a bitmap
enum
{
    SKG_FRAME = 0,
    SKG_TABS,                       // the buttons for the views
    SKG_TOOLBAR,                    // all other buttons
    SKG_HEADER,                     // of the lists
    SKG_STATUS,
    SKG_MAX
};

// Buttons of the frame.  The last one takes the place of SKB_MAXIMIZE.
enum
{
    SKB_MINIMIZE = 0,
    SKB_MAXIMIZE,
    SKB_CLOSE,
    SKB_MAX,
    SKB_RESTORE = SKB_MAX
};

// If the skin doesn't have one of these, it is the normal one
enum
{
    SKBS_NORMAL = 0,
    SKBS_HOVER,
    SKBS_DOWN,
    SKBS_INACTIVE,                  // the window is not the active one
    SKBS_DISABLED,
    SKBS_MAX
};

// Pieces of the frame
enum
{
    SKP_TOPLEFT = 0,
    SKP_TOP,
    SKP_TOPRIGHT,
    SKP_LEFT,
    SKP_RIGHT,
    SKP_BOTTOMLEFT,
    SKP_BOTTOM,
    SKP_BOTTOMRIGHT,
    SKP_REQUIRED,                   // there is no frame if one of the above is missing
    SKP_LEFTTOP = SKP_REQUIRED,
    SKP_LEFTBOTTOM,
    SKP_RIGHTTOP,
    SKP_RIGHTBOTTOM,
    SKP_DIALOGTOPRIGHT,             // for a window with a close button only
    SKP_DIALOGCLOSE,                // SKBS_MAX of them
    SKP_BUTTONS = SKP_DIALOGCLOSE + SKBS_MAX,   // SKB_* times SKBS_MAX, plus SKBS_*
    SKP_MAX = SKP_BUTTONS + (SKB_RESTORE + 1) * SKBS_MAX
};

// Everything that only gets wider
enum
{
    SKS_TABBACK = 0,
    SKS_TAB,
    SKS_TABHOVER,
    SKS_TABPRESSED,
    SKS_TABSELECTED,
    SKS_TABSELECTEDHOVER,
    SKS_BUTTON,
    SKS_BUTTONHOVER,
    SKS_BUTTONPRESSED,
    SKS_BUTTONCHECKED,
    SKS_HEADER,
    SKS_HEADERHOVER,
    SKS_HEADERPRESSED,
    SKS_STATUS,
    SKS_MAX
};

enum
{
    SKC_LIST = 0,                   // also trees and pages
    SKC_LISTTEXT,
    SKC_LISTGRAY,
    SKC_STRIPE,
    SKC_HEADERTEXT,
    SKC_PANE,                       // captions, and what is between the panes
    SKC_PANETEXT,
    SKC_BORDER,
    SKC_LINK,
    SKC_TABTEXT,
    SKC_TOOLBAR,
    SKC_TOOLBARTEXT,
    SKC_STATUSTEXT,
    SKC_STATUSLINK,
    SKC_TITLE,
    SKC_TITLEINACTIVE,
    SKC_MENUTEXT,
    SKC_PROGRESS,
    SKC_MAX
};

class CSkinArt
{
public:
    CSkinArt();
    ~CSkinArt();

    // Replaces what is in here.  pszFolder is empty for no skin.  A part with
    // something wrong in it looks the same as without a skin, and so does all of it
    // with high contrast.
    void Load(LPCTSTR pszFolder);
    void Unload();

    BOOL HasGroup(int iGroup) const { return _rghbm[iGroup] != NULL; }
    BOOL IsColorSet(int iColor) const { return _rgfColor[iColor]; }

    // Whether the rebar and its buttons look different
    BOOL HasBars() const { return HasGroup(SKG_TABS) || HasGroup(SKG_TOOLBAR) || IsColorSet(SKC_TOOLBAR); }
    BOOL IsEmpty() const { return _fEmpty; }

    // A color of the system if the skin doesn't have it
    COLORREF GetColor(int iColor) const;
    HBRUSH GetBrush(int iColor) const;

    // All of the sizes are for the DPI of the user
    void GetFrameMargins(RECT *prc) const;
    int GetRoundCorner() const;
    void GetIconPos(POINT *ppt) const;
    void GetTitlePos(POINT *ppt) const;
    void GetButtonRect(int iButton, const RECT *prcFrame, RECT *prc) const;
    int GetTabHeight() const;
    int GetTabsLeft() const;
    BOOL HasTabIcons() const { return _fTabIcons; }
    int GetGroupHeight(int iGroup) const;

    // The background of an alert, and what goes on top of it.  NULL if the skin doesn't
    // have one, *pal doesn't change then.  The bitmap still belongs to us.
    HBITMAP GetAlert(int iAlert, ALERTLAYOUT *pal) const;

    // prcFrame is all of the window.  Without the borders there is only the top,
    // that is what a maximized window has.
    void DrawFrame(HDC hdc, const RECT *prcFrame, BOOL fBorders, BOOL fDialog) const;

    // iState is one of the SKBS_* values.  The normal ones may be a part of the top.
    void DrawButton(HDC hdc, int iButton, int iState, BOOL fZoomed, const RECT *prcFrame) const;

    // The same for the only button that a dialog has
    void GetDialogCloseRect(const RECT *prcFrame, RECT *prc) const;
    void DrawDialogClose(HDC hdc, int iState, const RECT *prcFrame) const;

    // If the rectangle has another height than the bitmap, only the middle is stretched
    void DrawStrip(HDC hdc, int iStrip, const RECT *prc) const;

    // One of the SKS_TAB* strips with an icon and a text on it.  iImage is one from himl,
    // if the skin wants to have icons there.
    int GetTabWidth(HIMAGELIST himl, LPCTSTR pszText) const;
    void DrawTab(HDC hdc, int iStrip, HIMAGELIST himl, int iImage, LPCTSTR pszText, const RECT *prc) const;

private:
    typedef struct tagSKINPIECE
    {
        int     x;
        int     y;
        int     cx;
        int     cy;
    } SKINPIECE;

    // Three pieces as high as the bitmap, only the one in the middle is repeated
    typedef struct tagSKINSTRIP
    {
        int     rgx[3];
        int     rgcx[3];
    } SKINSTRIP;

    BOOL _LoadBitmap(LPCTSTR pszFolder, LPCWSTR pwzIni, int iGroup);
    void _UnloadBitmap(int iGroup);
    BOOL _ReadPiece(LPCWSTR pwzIni, LPCWSTR pwzKey, SKINPIECE *ppiece) const;
    BOOL _LoadFrame(LPCWSTR pwzIni);
    BOOL _HasDialogClose() const { return _rgpiece[SKP_DIALOGCLOSE].cx > 0; }
    void _DrawFramePiece(HDC hdc, int iPiece, int x, int y) const;
    BOOL _LoadStrips(LPCWSTR pwzIni, int iGroup);
    void _LoadColors(LPCWSTR pwzIni);
    void _LoadAlerts(LPCTSTR pszFolder, LPCWSTR pwzIni);
    int _FindColor(int iColor) const;

    static void _Tile(HDC hdc, HDC hdcFrom, const SKINPIECE *ppiece, int x, int y, int cx, int cy);
    static void _Draw(HDC hdc, HDC hdcFrom, const SKINPIECE *ppiece, int x, int y);
    static void _DrawColumn(HDC hdc, int x, int cx, const RECT *prc, HDC hdcFrom, int xFrom, int cxFrom,
                            int cyFrom);

    HBITMAP     _rghbm[SKG_MAX];            // NULL if the skin doesn't have the part
    SIZE        _rgsiz[SKG_MAX];
    SKINPIECE   _rgpiece[SKP_MAX];          // cx is 0 for the ones that are missing
    SKINSTRIP   _rgstrip[SKS_MAX];
    BOOL        _rgfColor[SKC_MAX];
    COLORREF    _rgclr[SKC_MAX];
    HBRUSH      _rghbr[SKC_MAX];
    HBITMAP     _rghbmAlert[ALERT_MAX];     // NULL for the ones that the skin doesn't have
    ALERTLAYOUT _rgalert[ALERT_MAX];        // only good for anything together with that
    POINT       _rgptButton[SKB_MAX];       // a negative x is from the right
    POINT       _ptDialogClose;             // ditto
    POINT       _ptIcon;
    POINT       _ptTitle;
    int         _iRoundCorner;
    int         _cyTab;
    int         _xTabs;
    int         _xTabText;
    BOOL        _fTabIcons;
    BOOL        _fEmpty;
};

// The one that the program uses.  Skin_Load takes care of it.
extern CSkinArt g_skin;

// The text of skin.ini, NULL if there is none.  Free it with LocalFree.
LPWSTR SkinIni_Load(LPCTSTR pszFolder);

// FALSE if there is no such value, or if it is empty
BOOL SkinIni_GetValue(LPCWSTR pwzIni, LPCWSTR pwzSection, LPCWSTR pwzKey, LPWSTR pwzValue, int cchValue);

#endif  // _SKINART_H
