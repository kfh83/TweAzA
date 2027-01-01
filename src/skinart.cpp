#include "precomp.h"
#include "skinart.h"
#include "modfile.h"
#include "util.h"

////////////////////////////////////////////////////////////////////////////
//
// skinart.cpp
//
// This is what skin.ini can have in addition to the author, see skin.cpp.  A skin
// doesn't need to have all of the sections.
//
//      [Frame]
//      Bitmap=main.bmp                 a BMP file in the same folder, without alpha
//      RoundCorner=9
//      TopLeft=0,0,4,23                x, y, width and height in the bitmap
//      Top=4,0,5,23                    this and the other sides are repeated
//      TopRight=...                    the height of the top is the title bar
//      Left=  Right=  BottomLeft=  Bottom=  BottomRight=
//      LeftTop=  LeftBottom=  RightTop=  RightBottom=      not needed
//      Minimize=23,0,25,18             also Maximize and Close
//      MinimizeHover=  MinimizeDown=  MinimizeInactive=  MinimizeDisabled=
//                                      not needed, same for the others
//      MinimizeAt=-99,0                also MaximizeAt and CloseAt
//      Restore=                        instead of Maximize in a maximized window, with the
//                                      same states.  Not needed.
//      DialogClose=                    for dialogs, they only have this one.  Also has the
//      DialogCloseAt=                  same states.  Without it, it is the Close above.
//      DialogTopRight=                 the corner that goes with it
//      Icon=5,3
//      Title=25,4
//
//      [Tabs]                          buttons instead of tabs without this one
//      Bitmap=tabs.bmp
//      Height=36
//      Left=5                          in front of the first one
//      TextLeft=14
//      Icons=0
//      Back=0,4,5,13,17,5              x and width for the left, the middle and the
//      Normal=...                      right piece
//      Hover=  Pressed=  Selected=  SelectedHover=
//
//      [Toolbar]   Bitmap, Normal, Hover, Pressed, Checked
//      [Header]    Bitmap, Normal, Hover, Pressed
//      [Status]    Bitmap, Back
//
//      [Colors]
//      List=EEF3FA                     see c_rgColors for the others
//
//      [Alerts]                        the small windows next to the notification area
//      Updates=updates.bmp             the whole background, the window has the same size.
//      Done=done.bmp                   Without one of these it is our own alert, and the
//      Failed=failed.bmp               lines below don't matter for that one.
//      Bitmap=alert.bmp                for all that are not above
//      Icon=16,16                      none of the others are needed.  The icons are
//      IconSize=48                     alertupdates.ico, alertdone.ico and alertfailed.ico,
//                                      0 is for no icon.
//      Text=76,18,145,56               x, y, width and height for the title and the text
//      TextColor=000000
//      TitleColor=000000               same as TextColor without this one
//
////////////////////////////////////////////////////////////////////////////

#define CX_TABICONGAP       6       // between the icon and the text, at 96 DPI
#define CY_STRIPEDGE        4       // rows at the top and bottom of a bitmap with lines or
                                    // round corners in them

CSkinArt g_skin;

// WARNING!  Must be in the same order as the SKG_* values
static const LPCWSTR c_rgpwzGroups[] = { L"Frame", L"Tabs", L"Toolbar", L"Header", L"Status" };
C_ASSERT(ARRAYSIZE(c_rgpwzGroups) == SKG_MAX);

// WARNING!  Must be in the same order as the ALERT_* values
static const LPCWSTR c_rgpwzAlerts[] = { L"Updates", L"Done", L"Failed" };
C_ASSERT(ARRAYSIZE(c_rgpwzAlerts) == ALERT_MAX);

static const WCHAR c_wzAlerts[] = L"Alerts";

// WARNING!  Must be in the same order as the SKP_* values
static const LPCWSTR c_rgpwzPieces[] =
{
    L"TopLeft", L"Top", L"TopRight", L"Left", L"Right", L"BottomLeft", L"Bottom", L"BottomRight",
    L"LeftTop", L"LeftBottom", L"RightTop", L"RightBottom",
    L"DialogTopRight",
    L"DialogClose", L"DialogCloseHover", L"DialogCloseDown", L"DialogCloseInactive", L"DialogCloseDisabled",
    L"Minimize", L"MinimizeHover", L"MinimizeDown", L"MinimizeInactive", L"MinimizeDisabled",
    L"Maximize", L"MaximizeHover", L"MaximizeDown", L"MaximizeInactive", L"MaximizeDisabled",
    L"Close", L"CloseHover", L"CloseDown", L"CloseInactive", L"CloseDisabled",
    L"Restore", L"RestoreHover", L"RestoreDown", L"RestoreInactive", L"RestoreDisabled"
};
C_ASSERT(ARRAYSIZE(c_rgpwzPieces) == SKP_MAX);

// WARNING!  Must be in the same order as the SKB_* values
static const LPCWSTR c_rgpwzButtons[] = { L"MinimizeAt", L"MaximizeAt", L"CloseAt" };
C_ASSERT(ARRAYSIZE(c_rgpwzButtons) == SKB_MAX);

// WARNING!  Must be in the same order as the SKS_* values
static const struct
{
    int     iGroup;
    LPCWSTR pwzKey;
} c_rgStrips[] =
{
    { SKG_TABS,     L"Back" },
    { SKG_TABS,     L"Normal" },
    { SKG_TABS,     L"Hover" },
    { SKG_TABS,     L"Pressed" },
    { SKG_TABS,     L"Selected" },
    { SKG_TABS,     L"SelectedHover" },
    { SKG_TOOLBAR,  L"Normal" },
    { SKG_TOOLBAR,  L"Hover" },
    { SKG_TOOLBAR,  L"Pressed" },
    { SKG_TOOLBAR,  L"Checked" },
    { SKG_HEADER,   L"Normal" },
    { SKG_HEADER,   L"Hover" },
    { SKG_HEADER,   L"Pressed" },
    { SKG_STATUS,   L"Back" },
};
C_ASSERT(ARRAYSIZE(c_rgStrips) == SKS_MAX);

// WARNING!  Must be in the same order as the SKC_* values
static const struct
{
    LPCWSTR pwzKey;
    int     iSystem;                // COLOR_*, if the skin doesn't have it
    int     iInstead;               // but this one comes first if the skin has that, or -1
} c_rgColors[] =
{
    { L"List",          COLOR_WINDOW,       -1 },
    { L"ListText",      COLOR_WINDOWTEXT,   -1 },
    { L"ListGray",      COLOR_GRAYTEXT,     -1 },
    { L"Stripe",        COLOR_WINDOW,       SKC_LIST },
    { L"HeaderText",    COLOR_BTNTEXT,      SKC_LISTTEXT },
    { L"Pane",          COLOR_3DFACE,       -1 },
    { L"PaneText",      COLOR_BTNTEXT,      -1 },
    { L"Border",        COLOR_3DSHADOW,     -1 },
    { L"Link",          COLOR_HOTLIGHT,     -1 },
    { L"TabText",       COLOR_BTNTEXT,      SKC_TOOLBARTEXT },
    { L"Toolbar",       COLOR_3DFACE,       SKC_PANE },
    { L"ToolbarText",   COLOR_BTNTEXT,      SKC_PANETEXT },
    { L"StatusText",    COLOR_BTNTEXT,      SKC_PANETEXT },
    { L"StatusLink",    COLOR_HOTLIGHT,     -1 },
    { L"Title",         COLOR_CAPTIONTEXT,  -1 },
    { L"TitleInactive", COLOR_INACTIVECAPTIONTEXT, SKC_TITLE },
    { L"MenuText",      COLOR_CAPTIONTEXT,  SKC_TITLE },
    { L"Progress",      COLOR_HIGHLIGHT,    -1 },
};
C_ASSERT(ARRAYSIZE(c_rgColors) == SKC_MAX);

//****************************************************************************
//
//  skin.ini
//

// n.b. GetPrivateProfileString doesn't know UTF-8, which is what Notepad makes
LPWSTR SkinIni_Load(LPCTSTR pszFolder)
{
    TCHAR szPath[MAX_PATH];
    MODSOURCE ms;
    LPWSTR pwz = NULL;
    if (PathCombine(szPath, pszFolder, TEXT("skin.ini")) && ModFile_Load(szPath, &ms) == 0)
    {
        pwz = ModSource_GetText(&ms);
        LocalFree(ms.pch);
    }
    return pwz;
}

BOOL SkinIni_GetValue(LPCWSTR pwzIni, LPCWSTR pwzSection, LPCWSTR pwzKey, LPWSTR pwzValue, int cchValue)
{
    BOOL fSection = FALSE;
    int cchSection = lstrlenW(pwzSection);
    int cchKey = lstrlenW(pwzKey);
    pwzValue[0] = L'\0';

    LPCWSTR pwz = pwzIni;
    while (*pwz)
    {
        pwz += StrSpnW(pwz, L" \t\r\n");
        LPCWSTR pwzEnd = pwz + StrCSpnW(pwz, L"\r\n");
        if (*pwz == L'[')
        {
            fSection = (StrCmpNIW(pwz + 1, pwzSection, cchSection) == 0 && pwz[1 + cchSection] == L']');
        }
        else if (fSection && StrCmpNIW(pwz, pwzKey, cchKey) == 0)
        {
            LPCWSTR pwzFrom = pwz + cchKey;
            pwzFrom += StrSpnW(pwzFrom, L" \t");
            if (*pwzFrom == L'=')
            {
                pwzFrom++;
                StrCpyNW(pwzValue, pwzFrom, min(cchValue, (int)(pwzEnd - pwzFrom) + 1));
                StrTrimW(pwzValue, L" \t");
                break;
            }
        }
        pwz = pwzEnd;
    }
    return pwzValue[0] != L'\0';
}

// returns:
//      FALSE if these are not exactly ci numbers.  Nobody else would use the ones that
//      are not there.
static BOOL _ReadNumbers(LPCWSTR pwzIni, LPCWSTR pwzSection, LPCWSTR pwzKey, int *prgi, int ci)
{
    WCHAR wzValue[80];
    if (!SkinIni_GetValue(pwzIni, pwzSection, pwzKey, wzValue, ARRAYSIZE(wzValue)))
    {
        return FALSE;
    }

    LPCWSTR pwz = wzValue;
    for (int i = 0; i < ci; i++)
    {
        pwz += StrSpnW(pwz, (i > 0) ? L" \t," : L" \t");
        if (!StrToIntExW(pwz, STIF_DEFAULT, &prgi[i]) || abs(prgi[i]) > 4096)
        {
            return FALSE;
        }
        pwz += StrSpnW(pwz, L"+-0123456789");
    }
    return !*pwz;
}

static int _ReadNumber(LPCWSTR pwzIni, LPCWSTR pwzSection, LPCWSTR pwzKey, int iDefault, int iMin, int iMax)
{
    int i;
    return _ReadNumbers(pwzIni, pwzSection, pwzKey, &i, 1) ? min(max(i, iMin), iMax) : iDefault;
}

// This one and the next one don't change anything if there is no such value
static void _ReadPoint(LPCWSTR pwzIni, LPCWSTR pwzSection, LPCWSTR pwzKey, POINT *ppt)
{
    int rgi[2];
    if (_ReadNumbers(pwzIni, pwzSection, pwzKey, rgi, ARRAYSIZE(rgi)))
    {
        ppt->x = rgi[0];
        ppt->y = rgi[1];
    }
}

static BOOL _ReadColor(LPCWSTR pwzIni, LPCWSTR pwzSection, LPCWSTR pwzKey, COLORREF *pclr)
{
    WCHAR wzValue[20];
    WCHAR wzHex[20];
    int iColor;
    if (!SkinIni_GetValue(pwzIni, pwzSection, pwzKey, wzValue, ARRAYSIZE(wzValue)))
    {
        return FALSE;
    }
    wnsprintfW(wzHex, ARRAYSIZE(wzHex), L"0x%s", (wzValue[0] == L'#') ? wzValue + 1 : wzValue);
    if (lstrlenW(wzHex) != 8 || StrSpnW(wzHex + 2, L"0123456789abcdefABCDEF") != 6 ||
        !StrToIntExW(wzHex, STIF_SUPPORT_HEX, &iColor))
    {
        return FALSE;
    }

    // The file has them in the same order as a web page
    *pclr = RGB((iColor >> 16) & 0xFF, (iColor >> 8) & 0xFF, iColor & 0xFF);
    return TRUE;
}

// A rectangle in a bitmap.  FALSE if it is missing, or not a part of the bitmap.
static BOOL _ReadRect(LPCWSTR pwzIni, LPCWSTR pwzSection, LPCWSTR pwzKey, const SIZE *psiz, RECT *prc)
{
    int rgi[4];
    if (!_ReadNumbers(pwzIni, pwzSection, pwzKey, rgi, ARRAYSIZE(rgi)) ||
        rgi[0] < 0 || rgi[1] < 0 || rgi[2] <= 0 || rgi[3] <= 0 ||
        rgi[0] + rgi[2] > psiz->cx || rgi[1] + rgi[3] > psiz->cy)
    {
        return FALSE;
    }
    SetRect(prc, rgi[0], rgi[1], rgi[0] + rgi[2], rgi[1] + rgi[3]);
    return TRUE;
}

// The value is the name of a BMP file in the folder of the skin.  NULL if there is none.
static HBITMAP _ReadBitmap(LPCTSTR pszFolder, LPCWSTR pwzIni, LPCWSTR pwzSection, LPCWSTR pwzKey, SIZE *psiz)
{
    WCHAR wzName[MAX_PATH];
    TCHAR szPath[MAX_PATH];
    BITMAP bm;
    HBITMAP hbm = NULL;
    if (SkinIni_GetValue(pwzIni, pwzSection, pwzKey, wzName, ARRAYSIZE(wzName)) &&
        PathIsFileSpecW(wzName) && PathCombine(szPath, pszFolder, wzName))
    {
        hbm = (HBITMAP)LoadImage(NULL, szPath, IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE | LR_CREATEDIBSECTION);
        if (hbm && GetObject(hbm, sizeof(bm), &bm))
        {
            psiz->cx = bm.bmWidth;
            psiz->cy = bm.bmHeight;
        }
    }
    return hbm;
}

//****************************************************************************
//
//  Loading
//

CSkinArt::CSkinArt() : _iRoundCorner(0), _cyTab(0), _xTabs(0), _xTabText(0), _fTabIcons(FALSE),
                       _fEmpty(TRUE)
{
    ZeroMemory(_rghbm, sizeof(_rghbm));
    ZeroMemory(_rgsiz, sizeof(_rgsiz));
    ZeroMemory(_rgpiece, sizeof(_rgpiece));
    ZeroMemory(_rgstrip, sizeof(_rgstrip));
    ZeroMemory(_rgfColor, sizeof(_rgfColor));
    ZeroMemory(_rgclr, sizeof(_rgclr));
    ZeroMemory(_rghbr, sizeof(_rghbr));
    ZeroMemory(_rghbmAlert, sizeof(_rghbmAlert));
    ZeroMemory(_rgalert, sizeof(_rgalert));
    ZeroMemory(_rgptButton, sizeof(_rgptButton));
    ZeroMemory(&_ptDialogClose, sizeof(_ptDialogClose));
    ZeroMemory(&_ptIcon, sizeof(_ptIcon));
    ZeroMemory(&_ptTitle, sizeof(_ptTitle));
}

CSkinArt::~CSkinArt()
{
    Unload();
}

void CSkinArt::Unload()
{
    for (int i = 0; i < SKG_MAX; i++)
    {
        _UnloadBitmap(i);
    }
    for (int i = 0; i < SKC_MAX; i++)
    {
        if (_rghbr[i])
        {
            DeleteBrush(_rghbr[i]);
            _rghbr[i] = NULL;
        }
        _rgfColor[i] = FALSE;
    }
    for (int i = 0; i < ALERT_MAX; i++)
    {
        if (_rghbmAlert[i])
        {
            DeleteBitmap(_rghbmAlert[i]);
            _rghbmAlert[i] = NULL;
        }
    }
    _fEmpty = TRUE;
}

void CSkinArt::Load(LPCTSTR pszFolder)
{
    Unload();

    // Nobody who needs that can use the colors of somebody else
    HIGHCONTRAST hc = { sizeof(hc) };
    BOOL fHighContrast = SystemParametersInfo(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) &&
                         (hc.dwFlags & HCF_HIGHCONTRASTON);
    LPWSTR pwzIni = (pszFolder[0] && !fHighContrast) ? SkinIni_Load(pszFolder) : NULL;
    if (!pwzIni)
    {
        return;
    }

    _LoadColors(pwzIni);
    _LoadAlerts(pszFolder, pwzIni);
    for (int i = 0; i < SKG_MAX; i++)
    {
        if (_LoadBitmap(pszFolder, pwzIni, i) &&
            !((i == SKG_FRAME) ? _LoadFrame(pwzIni) : _LoadStrips(pwzIni, i)))
        {
            _UnloadBitmap(i);
        }
        if (HasGroup(i))
        {
            _fEmpty = FALSE;
        }
    }
    LocalFree(pwzIni);
}

BOOL CSkinArt::_LoadBitmap(LPCTSTR pszFolder, LPCWSTR pwzIni, int iGroup)
{
    _rghbm[iGroup] = _ReadBitmap(pszFolder, pwzIni, c_rgpwzGroups[iGroup], L"Bitmap", &_rgsiz[iGroup]);
    return HasGroup(iGroup);
}

void CSkinArt::_UnloadBitmap(int iGroup)
{
    if (_rghbm[iGroup])
    {
        DeleteBitmap(_rghbm[iGroup]);
        _rghbm[iGroup] = NULL;
    }
}

// Same as _ReadRect
BOOL CSkinArt::_ReadPiece(LPCWSTR pwzIni, LPCWSTR pwzKey, SKINPIECE *ppiece) const
{
    RECT rc;
    ZeroMemory(ppiece, sizeof(*ppiece));
    if (!_ReadRect(pwzIni, c_rgpwzGroups[SKG_FRAME], pwzKey, &_rgsiz[SKG_FRAME], &rc))
    {
        return FALSE;
    }
    ppiece->x  = rc.left;
    ppiece->y  = rc.top;
    ppiece->cx = rc.right - rc.left;
    ppiece->cy = rc.bottom - rc.top;
    return TRUE;
}

BOOL CSkinArt::_LoadFrame(LPCWSTR pwzIni)
{
    LPCWSTR pwzFrame = c_rgpwzGroups[SKG_FRAME];
    for (int i = 0; i < SKP_MAX; i++)
    {
        if (!_ReadPiece(pwzIni, c_rgpwzPieces[i], &_rgpiece[i]) && i < SKP_REQUIRED)
        {
            return FALSE;
        }
    }

    // Nobody could close the window without these
    for (int i = 0; i < SKB_MAX; i++)
    {
        _rgptButton[i].x = 0;
        _ReadPoint(pwzIni, pwzFrame, c_rgpwzButtons[i], &_rgptButton[i]);
        if (_rgptButton[i].x == 0 || _rgpiece[SKP_BUTTONS + i * SKBS_MAX].cx == 0)
        {
            return FALSE;
        }
    }

    // One of these without the other would show two buttons, or none
    _ptDialogClose = _rgptButton[SKB_CLOSE];
    _ReadPoint(pwzIni, pwzFrame, L"DialogCloseAt", &_ptDialogClose);
    if (_rgpiece[SKP_DIALOGTOPRIGHT].cx == 0 || _ptDialogClose.x == 0)
    {
        _rgpiece[SKP_DIALOGCLOSE].cx = 0;
    }

    _ptIcon.x = _ptIcon.y = 4;
    _ptTitle.x = 24;
    _ptTitle.y = 4;
    _ReadPoint(pwzIni, pwzFrame, L"Icon", &_ptIcon);
    _ReadPoint(pwzIni, pwzFrame, L"Title", &_ptTitle);
    _iRoundCorner = _ReadNumber(pwzIni, pwzFrame, L"RoundCorner", 0, 0, 64);
    return TRUE;
}

BOOL CSkinArt::_LoadStrips(LPCWSTR pwzIni, int iGroup)
{
    LPCWSTR pwzGroup = c_rgpwzGroups[iGroup];
    int iFirst = -1;
    for (int i = 0; i < SKS_MAX; i++)
    {
        if (c_rgStrips[i].iGroup != iGroup)
        {
            continue;
        }

        int rgi[6];
        SKINSTRIP *pstrip = &_rgstrip[i];
        BOOL fOK = _ReadNumbers(pwzIni, pwzGroup, c_rgStrips[i].pwzKey, rgi, ARRAYSIZE(rgi));
        for (int j = 0; j < 3 && fOK; j++)
        {
            pstrip->rgx[j]  = rgi[2 * j];
            pstrip->rgcx[j] = rgi[2 * j + 1];
            fOK = (rgi[2 * j] >= 0 && rgi[2 * j + 1] >= 0 && rgi[2 * j] + rgi[2 * j + 1] <= _rgsiz[iGroup].cx);
        }

        // The first one has to be there, and stands in for the others
        if (!fOK && iFirst < 0)
        {
            return FALSE;
        }
        if (!fOK)
        {
            *pstrip = _rgstrip[iFirst];
        }
        if (iFirst < 0)
        {
            iFirst = i;
        }
    }

    if (iGroup == SKG_TABS)
    {
        _cyTab     = _ReadNumber(pwzIni, pwzGroup, L"Height", _rgsiz[iGroup].cy, 20, 100);
        _xTabs     = _ReadNumber(pwzIni, pwzGroup, L"Left", 0, 0, 200);
        _xTabText  = _ReadNumber(pwzIni, pwzGroup, L"TextLeft", 14, 0, 100);
        _fTabIcons = _ReadNumber(pwzIni, pwzGroup, L"Icons", 0, 0, 1);
    }
    return iFirst >= 0;
}

void CSkinArt::_LoadColors(LPCWSTR pwzIni)
{
    for (int i = 0; i < SKC_MAX; i++)
    {
        if (_ReadColor(pwzIni, L"Colors", c_rgColors[i].pwzKey, &_rgclr[i]))
        {
            _rghbr[i]    = CreateSolidBrush(_rgclr[i]);
            _rgfColor[i] = (_rghbr[i] != NULL);
            _fEmpty = FALSE;
        }
    }
}

// n.b. this has nothing to do with _fEmpty, that is about the window
void CSkinArt::_LoadAlerts(LPCTSTR pszFolder, LPCWSTR pwzIni)
{
    for (int i = 0; i < ALERT_MAX; i++)
    {
        SIZE siz = { 0 };
        _rghbmAlert[i] = _ReadBitmap(pszFolder, pwzIni, c_wzAlerts, c_rgpwzAlerts[i], &siz);
        if (!_rghbmAlert[i])
        {
            _rghbmAlert[i] = _ReadBitmap(pszFolder, pwzIni, c_wzAlerts, L"Bitmap", &siz);
        }
        if (_rghbmAlert[i])
        {
            ALERTLAYOUT *pal = &_rgalert[i];
            Alert_GetLayout(siz.cx, siz.cy, pal);
            _ReadPoint(pwzIni, c_wzAlerts, L"Icon", &pal->ptIcon);
            pal->cxIcon = _ReadNumber(pwzIni, c_wzAlerts, L"IconSize", pal->cxIcon, 0, 256);
            _ReadRect(pwzIni, c_wzAlerts, L"Text", &siz, &pal->rcText);
            _ReadColor(pwzIni, c_wzAlerts, L"TextColor", &pal->clrText);

            // Most of the time both are the same
            pal->clrTitle = pal->clrText;
            _ReadColor(pwzIni, c_wzAlerts, L"TitleColor", &pal->clrTitle);
        }
    }
}

HBITMAP CSkinArt::GetAlert(int iAlert, ALERTLAYOUT *pal) const
{
    if (_rghbmAlert[iAlert])
    {
        *pal = _rgalert[iAlert];
    }
    return _rghbmAlert[iAlert];
}

//****************************************************************************
//
//  Colors and sizes
//

// returns:
//      the color to use instead of this one, or -1 for the one of the system
int CSkinArt::_FindColor(int iColor) const
{
    while (iColor >= 0 && !_rgfColor[iColor])
    {
        iColor = c_rgColors[iColor].iInstead;
    }
    return iColor;
}

COLORREF CSkinArt::GetColor(int iColor) const
{
    int iFound = _FindColor(iColor);
    return (iFound >= 0) ? _rgclr[iFound] : GetSysColor(c_rgColors[iColor].iSystem);
}

HBRUSH CSkinArt::GetBrush(int iColor) const
{
    int iFound = _FindColor(iColor);
    return (iFound >= 0) ? _rghbr[iFound] : GetSysColorBrush(c_rgColors[iColor].iSystem);
}

void CSkinArt::GetFrameMargins(RECT *prc) const
{
    prc->left   = ScaleX(_rgpiece[SKP_LEFT].cx);
    prc->top    = ScaleX(_rgpiece[SKP_TOP].cy);
    prc->right  = ScaleX(_rgpiece[SKP_RIGHT].cx);
    prc->bottom = ScaleX(_rgpiece[SKP_BOTTOM].cy);
}

int CSkinArt::GetRoundCorner() const
{
    return ScaleX(_iRoundCorner);
}

void CSkinArt::GetIconPos(POINT *ppt) const
{
    ppt->x = ScaleX(_ptIcon.x);
    ppt->y = ScaleX(_ptIcon.y);
}

void CSkinArt::GetTitlePos(POINT *ppt) const
{
    ppt->x = ScaleX(_ptTitle.x);
    ppt->y = ScaleX(_ptTitle.y);
}

void CSkinArt::GetButtonRect(int iButton, const RECT *prcFrame, RECT *prc) const
{
    const SKINPIECE *ppiece = &_rgpiece[SKP_BUTTONS + iButton * SKBS_MAX];
    const POINT *ppt = &_rgptButton[iButton];
    prc->left   = ((ppt->x < 0) ? prcFrame->right : prcFrame->left) + ScaleX(ppt->x);
    prc->top    = prcFrame->top + ScaleX(ppt->y);
    prc->right  = prc->left + ScaleX(ppiece->cx);
    prc->bottom = prc->top + ScaleX(ppiece->cy);
}

int CSkinArt::GetTabHeight() const
{
    return ScaleX(_cyTab);
}

int CSkinArt::GetTabsLeft() const
{
    return ScaleX(_xTabs);
}

int CSkinArt::GetGroupHeight(int iGroup) const
{
    return ScaleX(_rgsiz[iGroup].cy);
}

//****************************************************************************
//
//  Drawing
//

// Fills the rectangle with copies of the piece, and stretches it in the direction that
// already has the right size.  Everything is larger with a higher DPI.
void CSkinArt::_Tile(HDC hdc, HDC hdcFrom, const SKINPIECE *ppiece, int x, int y, int cx, int cy)
{
    if (ppiece->cx <= 0 || ppiece->cy <= 0 || cx <= 0 || cy <= 0)
    {
        return;
    }

    // The sides go down and all of the others go to the right.  A single row or column
    // looks the same if it is stretched, and that is a lot faster.
    BOOL fDown = (cy > cx);
    int cFrom = fDown ? ppiece->cy : ppiece->cx;
    int cTo = fDown ? cy : cx;
    int cStep = (cFrom == 1) ? cTo : max(ScaleX(cFrom), 1);
    for (int i = 0; i < cTo; i += cStep)
    {
        int c = min(cStep, cTo - i);
        int cPart = max(MulDiv(c, cFrom, cStep), 1);
        if (fDown)
        {
            StretchBlt(hdc, x, y + i, cx, c, hdcFrom, ppiece->x, ppiece->y, ppiece->cx, cPart, SRCCOPY);
        }
        else
        {
            StretchBlt(hdc, x + i, y, c, cy, hdcFrom, ppiece->x, ppiece->y, cPart, ppiece->cy, SRCCOPY);
        }
    }
}

void CSkinArt::_Draw(HDC hdc, HDC hdcFrom, const SKINPIECE *ppiece, int x, int y)
{
    if (ppiece->cx > 0)
    {
        StretchBlt(hdc, x, y, ScaleX(ppiece->cx), ScaleX(ppiece->cy),
                   hdcFrom, ppiece->x, ppiece->y, ppiece->cx, ppiece->cy, SRCCOPY);
    }
}

void CSkinArt::DrawFrame(HDC hdc, const RECT *prcFrame, BOOL fBorders, BOOL fDialog) const
{
    HDC hdcFrom = CreateCompatibleDC(hdc);
    if (!hdcFrom)
    {
        return;
    }
    HBITMAP hbmOld = SelectBitmap(hdcFrom, _rghbm[SKG_FRAME]);
    int iModeOld = SetStretchBltMode(hdc, COLORONCOLOR);

    const SKINPIECE *prg = _rgpiece;
    const SKINPIECE *ppieceRight = &prg[(fDialog && _HasDialogClose()) ? SKP_DIALOGTOPRIGHT : SKP_TOPRIGHT];
    int cxLeft = ScaleX(prg[SKP_TOPLEFT].cx);
    int cxRight = ScaleX(ppieceRight->cx);
    _Tile(hdc, hdcFrom, &prg[SKP_TOP], prcFrame->left + cxLeft, prcFrame->top,
          prcFrame->right - prcFrame->left - cxLeft - cxRight, ScaleX(prg[SKP_TOP].cy));
    _Draw(hdc, hdcFrom, ppieceRight, prcFrame->right - cxRight, prcFrame->top);
    if (fDialog && !_HasDialogClose())
    {
        // The other buttons may be a part of the corner, and have to go
        RECT rcClose;
        GetDialogCloseRect(prcFrame, &rcClose);
        int x = prcFrame->right - cxRight;
        _Tile(hdc, hdcFrom, &prg[SKP_TOP], x, prcFrame->top, rcClose.left - x, ScaleX(prg[SKP_TOP].cy));
    }
    _Draw(hdc, hdcFrom, &prg[SKP_TOPLEFT], prcFrame->left, prcFrame->top);

    if (fBorders)
    {
        RECT rcMargins;
        GetFrameMargins(&rcMargins);
        int yTop = prcFrame->top + rcMargins.top;
        int yBottom = prcFrame->bottom - rcMargins.bottom;
        int xRight = prcFrame->right - rcMargins.right;
        _Tile(hdc, hdcFrom, &prg[SKP_LEFT], prcFrame->left, yTop, rcMargins.left, yBottom - yTop);
        _Tile(hdc, hdcFrom, &prg[SKP_RIGHT], xRight, yTop, rcMargins.right, yBottom - yTop);
        _Draw(hdc, hdcFrom, &prg[SKP_LEFTTOP], prcFrame->left, yTop);
        _Draw(hdc, hdcFrom, &prg[SKP_RIGHTTOP], xRight, yTop);
        _Draw(hdc, hdcFrom, &prg[SKP_LEFTBOTTOM], prcFrame->left, yBottom - ScaleX(prg[SKP_LEFTBOTTOM].cy));
        _Draw(hdc, hdcFrom, &prg[SKP_RIGHTBOTTOM], xRight, yBottom - ScaleX(prg[SKP_RIGHTBOTTOM].cy));

        cxLeft = ScaleX(prg[SKP_BOTTOMLEFT].cx);
        cxRight = ScaleX(prg[SKP_BOTTOMRIGHT].cx);
        _Tile(hdc, hdcFrom, &prg[SKP_BOTTOM], prcFrame->left + cxLeft, yBottom,
              prcFrame->right - prcFrame->left - cxLeft - cxRight, rcMargins.bottom);
        _Draw(hdc, hdcFrom, &prg[SKP_BOTTOMLEFT], prcFrame->left,
              prcFrame->bottom - ScaleX(prg[SKP_BOTTOMLEFT].cy));
        _Draw(hdc, hdcFrom, &prg[SKP_BOTTOMRIGHT], prcFrame->right - cxRight,
              prcFrame->bottom - ScaleX(prg[SKP_BOTTOMRIGHT].cy));
    }

    SetStretchBltMode(hdc, iModeOld);
    SelectBitmap(hdcFrom, hbmOld);
    DeleteDC(hdcFrom);
}

void CSkinArt::DrawButton(HDC hdc, int iButton, int iState, BOOL fZoomed, const RECT *prcFrame) const
{
    int iFrom = (iButton == SKB_MAXIMIZE && fZoomed &&
                 _rgpiece[SKP_BUTTONS + SKB_RESTORE * SKBS_MAX].cx > 0) ? SKB_RESTORE : iButton;
    const SKINPIECE *ppiece = &_rgpiece[SKP_BUTTONS + iFrom * SKBS_MAX + iState];
    if (ppiece->cx == 0)
    {
        ppiece = &_rgpiece[SKP_BUTTONS + iFrom * SKBS_MAX];
    }

    RECT rc;
    GetButtonRect(iButton, prcFrame, &rc);
    _DrawFramePiece(hdc, (int)(ppiece - _rgpiece), rc.left, rc.top);
}

void CSkinArt::_DrawFramePiece(HDC hdc, int iPiece, int x, int y) const
{
    HDC hdcFrom = CreateCompatibleDC(hdc);
    if (hdcFrom)
    {
        HBITMAP hbmOld = SelectBitmap(hdcFrom, _rghbm[SKG_FRAME]);
        int iModeOld = SetStretchBltMode(hdc, COLORONCOLOR);
        _Draw(hdc, hdcFrom, &_rgpiece[iPiece], x, y);
        SetStretchBltMode(hdc, iModeOld);
        SelectBitmap(hdcFrom, hbmOld);
        DeleteDC(hdcFrom);
    }
}

void CSkinArt::GetDialogCloseRect(const RECT *prcFrame, RECT *prc) const
{
    if (!_HasDialogClose())
    {
        GetButtonRect(SKB_CLOSE, prcFrame, prc);
        return;
    }
    prc->left   = ((_ptDialogClose.x < 0) ? prcFrame->right : prcFrame->left) + ScaleX(_ptDialogClose.x);
    prc->top    = prcFrame->top + ScaleX(_ptDialogClose.y);
    prc->right  = prc->left + ScaleX(_rgpiece[SKP_DIALOGCLOSE].cx);
    prc->bottom = prc->top + ScaleX(_rgpiece[SKP_DIALOGCLOSE].cy);
}

void CSkinArt::DrawDialogClose(HDC hdc, int iState, const RECT *prcFrame) const
{
    if (!_HasDialogClose())
    {
        DrawButton(hdc, SKB_CLOSE, iState, FALSE, prcFrame);
        return;
    }

    RECT rc;
    GetDialogCloseRect(prcFrame, &rc);
    int iPiece = SKP_DIALOGCLOSE + iState;
    _DrawFramePiece(hdc, (_rgpiece[iPiece].cx > 0) ? iPiece : SKP_DIALOGCLOSE, rc.left, rc.top);
}

int CSkinArt::GetTabWidth(HIMAGELIST himl, LPCTSTR pszText) const
{
    SIZE siz = { 0 };
    HDC hdc = GetDC(NULL);
    if (hdc)
    {
        HFONT hfontOld = SelectFont(hdc, g_hfontUI);
        GetTextExtentPoint32(hdc, pszText, lstrlen(pszText), &siz);
        SelectFont(hdc, hfontOld);
        ReleaseDC(NULL, hdc);
    }

    int cx;
    int cy;
    if (_fTabIcons && ImageList_GetIconSize(himl, &cx, &cy))
    {
        siz.cx += cx + ScaleX(CX_TABICONGAP);
    }
    return siz.cx + 2 * ScaleX(_xTabText);
}

void CSkinArt::DrawTab(HDC hdc, int iStrip, HIMAGELIST himl, int iImage, LPCTSTR pszText,
                       const RECT *prc) const
{
    DrawStrip(hdc, iStrip, prc);

    RECT rc = *prc;
    rc.left += ScaleX(_xTabText);
    int cx;
    int cy;
    if (_fTabIcons && ImageList_GetIconSize(himl, &cx, &cy))
    {
        ImageList_Draw(himl, iImage, hdc, rc.left, rc.top + (rc.bottom - rc.top - cy) / 2, ILD_TRANSPARENT);
        rc.left += cx + ScaleX(CX_TABICONGAP);
    }

    HFONT hfontOld = SelectFont(hdc, g_hfontUI);
    COLORREF clrOld = SetTextColor(hdc, GetColor(SKC_TABTEXT));
    int iBkModeOld = SetBkMode(hdc, TRANSPARENT);
    DrawText(hdc, pszText, -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SetBkMode(hdc, iBkModeOld);
    SetTextColor(hdc, clrOld);
    SelectFont(hdc, hfontOld);
}

//***   CSkinArt::_DrawColumn
// NOTES
//  One piece of a strip, from the top to the bottom of prc.  Most of the time a button
//  is only a few pixels higher or lower than its bitmap.  Stretching all of it would
//  double one of the rows or leave it out, and that could be the line around the button.
void CSkinArt::_DrawColumn(HDC hdc, int x, int cx, const RECT *prc, HDC hdcFrom, int xFrom, int cxFrom,
                           int cyFrom)
{
    int cy = prc->bottom - prc->top;
    int cyEdgeFrom = (cy == ScaleX(cyFrom)) ? 0 : min(CY_STRIPEDGE, cyFrom / 3);
    int cyEdge = min(ScaleX(cyEdgeFrom), cy / 2);
    if (cyEdge > 0)
    {
        StretchBlt(hdc, x, prc->top, cx, cyEdge, hdcFrom, xFrom, 0, cxFrom, cyEdgeFrom, SRCCOPY);
        StretchBlt(hdc, x, prc->bottom - cyEdge, cx, cyEdge,
                   hdcFrom, xFrom, cyFrom - cyEdgeFrom, cxFrom, cyEdgeFrom, SRCCOPY);
    }
    if (cy > 2 * cyEdge)
    {
        StretchBlt(hdc, x, prc->top + cyEdge, cx, cy - 2 * cyEdge,
                   hdcFrom, xFrom, cyEdgeFrom, cxFrom, cyFrom - 2 * cyEdgeFrom, SRCCOPY);
    }
}

void CSkinArt::DrawStrip(HDC hdc, int iStrip, const RECT *prc) const
{
    int iGroup = c_rgStrips[iStrip].iGroup;
    const SKINSTRIP *pstrip = &_rgstrip[iStrip];
    HDC hdcFrom = CreateCompatibleDC(hdc);
    if (!hdcFrom)
    {
        return;
    }
    HBITMAP hbmOld = SelectBitmap(hdcFrom, _rghbm[iGroup]);
    int iModeOld = SetStretchBltMode(hdc, COLORONCOLOR);

    // Both of the ends get smaller if there is no room for them
    int cx = prc->right - prc->left;
    int cyFrom = _rgsiz[iGroup].cy;
    int cxLeft = min(ScaleX(pstrip->rgcx[0]), cx / 2);
    int cxRight = min(ScaleX(pstrip->rgcx[2]), cx - cxLeft);
    if (cxLeft > 0)
    {
        _DrawColumn(hdc, prc->left, cxLeft, prc, hdcFrom, pstrip->rgx[0], pstrip->rgcx[0], cyFrom);
    }
    if (cxRight > 0)
    {
        _DrawColumn(hdc, prc->right - cxRight, cxRight, prc, hdcFrom, pstrip->rgx[2], pstrip->rgcx[2], cyFrom);
    }

    // n.b. this doesn't use _Tile, a narrow button is higher than it is wide
    int cxStep = (pstrip->rgcx[1] == 1) ? cx : max(ScaleX(pstrip->rgcx[1]), 1);
    int xEnd = prc->right - cxRight;
    for (int x = prc->left + cxLeft; x < xEnd && pstrip->rgcx[1] > 0; x += cxStep)
    {
        int c = min(cxStep, xEnd - x);
        _DrawColumn(hdc, x, c, prc, hdcFrom, pstrip->rgx[1], max(MulDiv(c, pstrip->rgcx[1], cxStep), 1), cyFrom);
    }

    SetStretchBltMode(hdc, iModeOld);
    SelectBitmap(hdcFrom, hbmOld);
    DeleteDC(hdcFrom);
}
