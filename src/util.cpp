#include "precomp.h"
#include <sddl.h>       // for ConvertSidToStringSid
#include "columns.h"
#include "resource.h"
#include "skin.h"
#include "skinart.h"
#include "skindlg.h"
#include "util.h"

HINSTANCE   g_hinst = NULL;
HFONT       g_hfontUI = NULL;
HFONT       g_hfontCode = NULL;
HIMAGELIST  g_himlSmall = NULL;
HIMAGELIST  g_himlLarge = NULL;
HIMAGELIST  g_himlInfo = NULL;

static int  s_iLogPixels = 96;
static COLORREF s_clrStripe;

// Part of the selection color in the stripes, in percent
#define PERCENT_STRIPE      10

// Between the check box of a row and its icon, in every list
#define CX_CHECKBOXGAP      3

#define PT_CODE             10      // size of g_hfontCode

// Space in front of the text in a list, at 96 DPI
#define CX_CELLMARGIN       6

C_ASSERT(IDI_LASTIMAGE - IDI_FIRSTIMAGE + 1 == II_MAX);

//-----------------------------------------------------------------------------
// DESCRIPTION:  Puts all of the II_* images into an image list.  Everybody who
//               uses the list has the new ones right away.
//
// PARAMETERS:   1. himl - the image list
//               2. pszSkin - see Skin_LoadIcon
//               3. fNew - TRUE if it is still empty
//
// RETURN:       FALSE if one of the icons can't be loaded.  The list keeps the
//               old one in that case.
//-----------------------------------------------------------------------------
static BOOL _FillImageList(HIMAGELIST himl, LPCTSTR pszSkin, BOOL fNew)
{
    int cx;
    int cy;
    BOOL fRet = ImageList_GetIconSize(himl, &cx, &cy);
    for (int i = 0; i < II_MAX; i++)
    {
        HICON hicon;
        if (SUCCEEDED(Skin_LoadIcon(pszSkin, IDI_FIRSTIMAGE + i, cx, &hicon)))
        {
            fRet = (ImageList_ReplaceIcon(himl, fNew ? -1 : i, hicon) == i) && fRet;
            DestroyIcon(hicon);
        }
        else
        {
            fRet = FALSE;
        }
    }
    return fRet;
}

HIMAGELIST Util_CreateImageList(LPCTSTR pszSkin, int cx)
{
    // The mask is for icons that don't have an alpha channel
    HIMAGELIST himl = ImageList_Create(cx, cx, ILC_COLOR32 | ILC_MASK, II_MAX, 0);
    if (himl && !_FillImageList(himl, pszSkin, TRUE))
    {
        ImageList_Destroy(himl);
        himl = NULL;
    }
    return himl;
}

BOOL Util_LoadSkin()
{
    BOOL fRet = Skin_Load();
    if (fRet)
    {
        _FillImageList(g_himlSmall, NULL, FALSE);
        _FillImageList(g_himlLarge, NULL, FALSE);
        _FillImageList(g_himlInfo, NULL, FALSE);
    }
    return fRet;
}

static COLORREF s_clrAlert = 0;

COLORREF Util_GetAlertColor()
{
    return s_clrAlert;
}

static int _Blend(int iFrom, int iTo, int iPercent)
{
    return iFrom + MulDiv(iTo - iFrom, iPercent, 100);
}

COLORREF Util_BlendColors(COLORREF clrFrom, COLORREF clrTo, int iPercent)
{
    return RGB(_Blend(GetRValue(clrFrom), GetRValue(clrTo), iPercent),
               _Blend(GetGValue(clrFrom), GetGValue(clrTo), iPercent),
               _Blend(GetBValue(clrFrom), GetBValue(clrTo), iPercent));
}

void Util_UpdateColors()
{
    s_clrStripe = g_skin.GetColor(SKC_LIST);
    s_clrAlert = GetSysColor(COLOR_HOTLIGHT);

    // With high contrast there are no other colors than the ones the user has
    // picked, so the stripes look the same as the other rows
    HIGHCONTRAST hc = { sizeof(hc) };
    if (!SystemParametersInfo(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) ||
        !(hc.dwFlags & HCF_HIGHCONTRASTON))
    {
        s_clrAlert = RGB(192, 0, 0);
        s_clrStripe = Util_BlendColors(s_clrStripe, GetSysColor(COLOR_HIGHLIGHT), PERCENT_STRIPE);
    }

    // n.b. there is no skin with high contrast
    if (g_skin.IsColorSet(SKC_STRIPE))
    {
        s_clrStripe = g_skin.GetColor(SKC_STRIPE);
    }
}

LRESULT Util_EraseBackground(HWND hwnd, HDC hdc)
{
    RECT rc;
    GetClientRect(hwnd, &rc);
    FillRect(hdc, &rc, g_skin.GetBrush(SKC_PANE));
    return TRUE;
}

void Progress_UpdateColor(HWND hwndProgress)
{
    // The visual style has its own color, which can't be changed
    BOOL fColor = g_skin.IsColorSet(SKC_PROGRESS);
    SetWindowTheme(hwndProgress, fColor ? L"" : NULL, fColor ? L"" : NULL);
    SendMessage(hwndProgress, PBM_SETBARCOLOR, 0, fColor ? g_skin.GetColor(SKC_PROGRESS) : CLR_DEFAULT);
    SendMessage(hwndProgress, PBM_SETBKCOLOR, 0, fColor ? g_skin.GetColor(SKC_LIST) : CLR_DEFAULT);
}

BOOL Util_Initialize(HINSTANCE hinst)
{
    g_hinst = hinst;

    HDC hdc = GetDC(NULL);
    if (hdc)
    {
        s_iLogPixels = GetDeviceCaps(hdc, LOGPIXELSX);
        ReleaseDC(NULL, hdc);
    }

    BOOL fSkin = Skin_Load();
    Util_UpdateColors();
    g_hfontUI   = CreateUIFont(FALSE);
    g_hfontCode = CreateFont(-MulDiv(PT_CODE, s_iLogPixels, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                             FIXED_PITCH | FF_MODERN, TEXT("Courier New"));    // NO Localize
    if (fSkin)
    {
        g_himlSmall = Util_CreateImageList(NULL, ScaleX(16));
        g_himlLarge = Util_CreateImageList(NULL, ScaleX(24));
        g_himlInfo  = Util_CreateImageList(NULL, ScaleX(32));
    }
    if (!g_himlSmall || !g_himlLarge || !g_himlInfo)
    {
        ShowMessage(NULL, IDS_BADDEFAULTSKIN, NULL);
        return FALSE;
    }

    // Failure is nonfatal, BeginBufferedPaint is just slower without it
    BufferedPaintInit();

    return g_hfontUI && g_hfontCode;
}

void Util_Terminate()
{
    BufferedPaintUnInit();

    if (g_hfontUI)
    {
        DeleteFont(g_hfontUI);
        g_hfontUI = NULL;
    }
    if (g_hfontCode)
    {
        DeleteFont(g_hfontCode);
        g_hfontCode = NULL;
    }

    // ImageList_Destroy ignores NULL
    ImageList_Destroy(g_himlSmall);
    ImageList_Destroy(g_himlLarge);
    ImageList_Destroy(g_himlInfo);
    g_himlSmall = g_himlLarge = g_himlInfo = NULL;
}

int UserOption_Read(LPCTSTR pszName, int iDefault)
{
    DWORD dw;
    DWORD cb = sizeof(dw);
    return (RegGetValue(HKEY_CURRENT_USER, SZ_USERKEY, pszName, RRF_RT_REG_DWORD, NULL,
                        &dw, &cb) == ERROR_SUCCESS) ? (int)dw : iDefault;
}

LONG UserOption_Write(LPCTSTR pszName, int i)
{
    return RegSetKeyValue(HKEY_CURRENT_USER, SZ_USERKEY, pszName, REG_DWORD, &i, sizeof(i));
}

void UserOption_ReadText(LPCTSTR pszName, LPTSTR pszText, int cchText)
{
    DWORD cb = cchText * sizeof(TCHAR);
    if (RegGetValue(HKEY_CURRENT_USER, SZ_USERKEY, pszName, RRF_RT_REG_SZ, NULL,
                    pszText, &cb) != ERROR_SUCCESS)
    {
        pszText[0] = TEXT('\0');
    }
}

LONG UserOption_WriteText(LPCTSTR pszName, LPCTSTR pszText)
{
    return RegSetKeyValue(HKEY_CURRENT_USER, SZ_USERKEY, pszName, REG_SZ, pszText,
                          (lstrlen(pszText) + 1) * sizeof(TCHAR));
}

BOOL UserOption_ReadData(LPCTSTR pszName, void *pv, DWORD cb)
{
    DWORD cbRead = cb;
    return RegGetValue(HKEY_CURRENT_USER, SZ_USERKEY, pszName, RRF_RT_REG_BINARY, NULL,
                       pv, &cbRead) == ERROR_SUCCESS && cbRead == cb;
}

LONG UserOption_WriteData(LPCTSTR pszName, const void *pv, DWORD cb)
{
    return RegSetKeyValue(HKEY_CURRENT_USER, SZ_USERKEY, pszName, REG_BINARY, pv, cb);
}

// NO Localize.  There is a value for every one of them, with its id as the name.
static const TCHAR c_szHeldKey[] = SZ_USERKEY TEXT("\\HeldMods");

BOOL UserOption_IsModHeld(LPCTSTR pszId)
{
    return RegGetValue(HKEY_CURRENT_USER, c_szHeldKey, pszId, RRF_RT_REG_DWORD, NULL,
                       NULL, NULL) == ERROR_SUCCESS;
}

LONG UserOption_HoldMod(LPCTSTR pszId, BOOL fHold)
{
    if (fHold)
    {
        DWORD dw = 1;
        return RegSetKeyValue(HKEY_CURRENT_USER, c_szHeldKey, pszId, REG_DWORD, &dw, sizeof(dw));
    }
    LONG lRet = RegDeleteKeyValue(HKEY_CURRENT_USER, c_szHeldKey, pszId);
    return (lRet == ERROR_FILE_NOT_FOUND) ? ERROR_SUCCESS : lRet;
}

BOOL Util_GetUserSid(LPTSTR pszSid, int cchSid)
{
    BOOL fRet = FALSE;
    HANDLE hToken;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken))
    {
        union
        {
            TOKEN_USER  tu;
            BYTE        rgb[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
        } user;
        DWORD cb;
        LPTSTR psz;
        if (GetTokenInformation(hToken, TokenUser, &user, sizeof(user), &cb) &&
            ConvertSidToStringSid(user.tu.User.Sid, &psz))
        {
            fRet = (lstrlen(psz) < cchSid);
            StrCpyN(pszSid, psz, cchSid);
            LocalFree(psz);
        }
        CloseHandle(hToken);
    }
    return fRet;
}

BOOL Util_GetUserFolder(LPTSTR pszPath)
{
    // NO Localize
    return SUCCEEDED(SHGetFolderPath(NULL, CSIDL_APPDATA | CSIDL_FLAG_CREATE, NULL,
                                     SHGFP_TYPE_CURRENT, pszPath)) &&
           PathAppend(pszPath, TEXT("TweAzA"));
}

int ScaleX(int x)
{
    return MulDiv(x, s_iLogPixels, 96);
}

int UnscaleX(int x)
{
    return MulDiv(x, 96, s_iLogPixels);
}

HFONT CreateUIFont(BOOL fBold)
{
    NONCLIENTMETRICS ncm = { 0 };
    ncm.cbSize = sizeof(ncm);
    if (!SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0))
    {
        return NULL;
    }

    if (fBold)
    {
        ncm.lfMessageFont.lfWeight = FW_BOLD;
    }
    return CreateFontIndirect(&ncm.lfMessageFont);
}

HWND CreateControl(LPCTSTR pszClass, DWORD dwStyle, DWORD dwExStyle, HWND hwndParent, UINT id)
{
    HWND hwnd = CreateWindowEx(dwExStyle, pszClass, NULL, WS_CHILD | dwStyle,
                               0, 0, 0, 0,
                               hwndParent, (HMENU)(UINT_PTR)id, g_hinst, NULL);
    if (hwnd)
    {
        SetWindowFont(hwnd, g_hfontUI, FALSE);
    }
    return hwnd;
}

void ListView_AddColumns(HWND hwndList, const COLUMNDEF *pcd, int ccd)
{
    for (int i = 0; i < ccd; i++)
    {
        TCHAR szTitle[80];
        LoadString(g_hinst, pcd[i].ids, szTitle, ARRAYSIZE(szTitle));

        LVCOLUMN lvc;
        lvc.mask     = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT | LVCF_SUBITEM;
        lvc.pszText  = szTitle;
        lvc.cx       = ScaleX(pcd[i].cx);
        lvc.fmt      = pcd[i].fmt;
        lvc.iSubItem = i;
        ListView_InsertColumn(hwndList, i, &lvc);
    }
}

HWND CreateReportView(HWND hwndParent, UINT id, DWORD dwExtendedStyle,
                      const COLUMNDEF *pcd, int ccd, LPCTSTR pszOption)
{
    HWND hwndList = CreateControl(WC_LISTVIEW,
                                  WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS | LVS_REPORT |
                                  LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_SHAREIMAGELISTS,
                                  0, hwndParent, id);
    if (hwndList)
    {
        dwExtendedStyle |= LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP |
                           LVS_EX_HEADERDRAGDROP;
        ListView_SetExtendedListViewStyle(hwndList, dwExtendedStyle);
        ListView_AddColumns(hwndList, pcd, ccd);
        ListColumns_Attach(hwndList, pcd, ccd, pszOption);
    }
    return hwndList;
}

void ListView_AddRow(HWND hwndList, int iItem, int iImage, LPARAM lParam,
                     const LPCTSTR *ppszText, int cText)
{
    LVITEM lvi = { 0 };
    lvi.mask    = LVIF_TEXT | LVIF_IMAGE | LVIF_PARAM;
    lvi.iItem   = iItem;
    lvi.iImage  = iImage;
    lvi.lParam  = lParam;
    lvi.pszText = (LPTSTR)ppszText[0];

    iItem = ListView_InsertItem(hwndList, &lvi);
    if (iItem >= 0)
    {
        for (int i = 1; i < cText; i++)
        {
            ListView_SetItemText(hwndList, iItem, i, (LPTSTR)ppszText[i]);
        }
    }
}

LPARAM ListView_GetParam(HWND hwndList, int iItem)
{
    LVITEM lvi = { 0 };
    lvi.mask  = LVIF_PARAM;
    lvi.iItem = iItem;
    ListView_GetItem(hwndList, &lvi);
    return lvi.lParam;
}

int ListView_FindParam(HWND hwndList, LPARAM lParam)
{
    LVFINDINFO lvfi = { 0 };
    lvfi.flags  = LVFI_PARAM;
    lvfi.lParam = lParam;
    return ListView_FindItem(hwndList, -1, &lvfi);
}

// What is behind the whole row.  n.b. CDIS_SELECTED is always set with LVS_SHOWSELALWAYS.
static COLORREF _GetRowColor(HWND hwndList, int iItem)
{
    if (ListView_GetItemState(hwndList, iItem, LVIS_SELECTED))
    {
        return GetSysColor((GetFocus() == hwndList) ? COLOR_HIGHLIGHT : COLOR_BTNFACE);
    }
    return (iItem & 1) ? s_clrStripe : g_skin.GetColor(SKC_LIST);
}

static void _FillRow(HDC hdc, const RECT *prc, COLORREF clr)
{
    SetDCBrushColor(hdc, clr);
    FillRect(hdc, prc, GetStockBrush(DC_BRUSH));
}

// On the right side of the rectangle
static void _DrawRowImage(HDC hdc, HIMAGELIST himl, int iImage, UINT uStyle, const RECT *prc)
{
    int cx;
    int cy;
    if (himl && iImage >= 0 && ImageList_GetIconSize(himl, &cx, &cy))
    {
        ImageList_Draw(himl, iImage, hdc, prc->right - cx, prc->top + (prc->bottom - prc->top - cy) / 2,
                       ILD_TRANSPARENT | uStyle);
    }
}

// The list always draws the check box and the icon on its own color, no matter which one the
// row has.  So this draws them again.
static void _DrawRowImages(HWND hwndList, HDC hdc, int iItem)
{
    RECT rcItem;
    RECT rcIcon;
    LVITEM lvi = { 0 };
    lvi.mask      = LVIF_IMAGE | LVIF_STATE;
    lvi.stateMask = LVIS_STATEIMAGEMASK | LVIS_SELECTED;
    lvi.iItem     = iItem;
    if (!ListView_GetItem(hwndList, &lvi) ||
        !ListView_GetItemRect(hwndList, iItem, &rcItem, LVIR_BOUNDS) ||
        !ListView_GetItemRect(hwndList, iItem, &rcIcon, LVIR_ICON))
    {
        return;
    }

    // The column can end before the icon does.  n.b. it is always the one on the left.
    int iSaved = SaveDC(hdc);
    IntersectClipRect(hdc, rcItem.left, rcItem.top, rcItem.left + ListView_GetColumnWidth(hwndList, 0),
                      rcItem.bottom);

    RECT rc = { rcItem.left, rcItem.top, rcIcon.right, rcItem.bottom };
    _FillRow(hdc, &rc, _GetRowColor(hwndList, iItem));

    // The check box is in the middle of the icon, that isn't always the middle of the row
    int cxIcon;
    int cyIcon;
    HIMAGELIST himl = ListView_GetImageList(hwndList, LVSIL_SMALL);
    if (himl && ImageList_GetIconSize(himl, &cxIcon, &cyIcon))
    {
        rc.top += (rc.bottom - rc.top - cyIcon) / 2;
        rc.bottom = rc.top + cyIcon;
    }
    BOOL fBlend = (lvi.state & LVIS_SELECTED) && GetFocus() == hwndList;
    _DrawRowImage(hdc, himl, lvi.iImage, fBlend ? ILD_SELECTED : ILD_NORMAL, &rc);

    // n.b. the first one is 1, and 0 is for no check box
    rc.right = rcIcon.left - CX_CHECKBOXGAP;
    _DrawRowImage(hdc, ListView_GetImageList(hwndList, LVSIL_STATE),
                  (int)((lvi.state & LVIS_STATEIMAGEMASK) >> 12) - 1, ILD_NORMAL, &rc);
    RestoreDC(hdc, iSaved);
}

LRESULT ListView_DrawBackground(LPNMLVCUSTOMDRAW plvcd)
{
    HWND hwndList = plvcd->nmcd.hdr.hwndFrom;
    HDC hdc = plvcd->nmcd.hdc;

    switch (plvcd->nmcd.dwDrawStage)
    {
    case CDDS_PREPAINT:
        return CDRF_NOTIFYITEMDRAW;

    case CDDS_ITEMPREPAINT:
        {
            RECT rcClient;
            GetClientRect(hwndList, &rcClient);
            RECT rc = plvcd->nmcd.rc;
            rc.right = max(rc.right, rcClient.right);

            // The list only draws the background from the text to the last column, for
            // the stripes and for the selection.  This is for the check box and the
            // icon, and for the empty space on the right.
            _FillRow(hdc, &rc, _GetRowColor(hwndList, (int)plvcd->nmcd.dwItemSpec));
            if (plvcd->nmcd.dwItemSpec & 1)
            {
                plvcd->clrTextBk = s_clrStripe;
            }

            // The focus rectangle would end there as well, so draw our own
            plvcd->nmcd.uItemState &= ~CDIS_FOCUS;
        }
        return CDRF_NOTIFYPOSTPAINT;

    case CDDS_ITEMPOSTPAINT:
        _DrawRowImages(hwndList, hdc, (int)plvcd->nmcd.dwItemSpec);
        if (GetFocus() == hwndList &&
            ListView_GetItemState(hwndList, (int)plvcd->nmcd.dwItemSpec, LVIS_FOCUSED) &&
            !(SendMessage(hwndList, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS))
        {
            RECT rcClient;
            RECT rcLabel;
            GetClientRect(hwndList, &rcClient);
            ListView_GetItemRect(hwndList, (int)plvcd->nmcd.dwItemSpec, &rcLabel, LVIR_LABEL);

            RECT rc = plvcd->nmcd.rc;
            rc.left = rcLabel.left;
            rc.right = max(rc.right, rcClient.right);

            // n.b. DrawFocusRect uses both of the colors
            SetTextColor(hdc, RGB(0, 0, 0));
            SetBkColor(hdc, RGB(255, 255, 255));
            DrawFocusRect(hdc, &rc);
        }
        break;

    default:
        break;
    }
    return CDRF_DODEFAULT;
}

void ListView_DrawRating(LPNMLVCUSTOMDRAW plvcd, int iRating)
{
    HWND hwndList = plvcd->nmcd.hdr.hwndFrom;
    HDC hdc = plvcd->nmcd.hdc;
    int iItem = (int)plvcd->nmcd.dwItemSpec;

    RECT rc;
    ListView_GetSubItemRect(hwndList, iItem, plvcd->iSubItem, LVIR_BOUNDS, &rc);

    // Without the default drawing the background is up to us as well
    HBRUSH hbr;
    if (ListView_GetItemState(hwndList, iItem, LVIS_SELECTED))
    {
        hbr = GetSysColorBrush((GetFocus() == hwndList) ? COLOR_HIGHLIGHT : COLOR_BTNFACE);
    }
    else if (iItem & 1)
    {
        SetDCBrushColor(hdc, s_clrStripe);
        hbr = GetStockBrush(DC_BRUSH);
    }
    else
    {
        hbr = g_skin.GetBrush(SKC_LIST);
    }
    FillRect(hdc, &rc, hbr);

    int cx;
    int cy;
    ImageList_GetIconSize(g_himlSmall, &cx, &cy);
    int x = rc.left + ScaleX(CX_CELLMARGIN);
    int y = rc.top + (rc.bottom - rc.top - cy) / 2;

    // The column may be too narrow for all of them
    int iSaved = SaveDC(hdc);
    IntersectClipRect(hdc, rc.left, rc.top, rc.right, rc.bottom);
    for (int i = 0; i < 5; i++)
    {
        int iLeft = iRating - 2 * i;
        ImageList_Draw(g_himlSmall,
                       (iLeft >= 2) ? II_STAR : (iLeft == 1) ? II_STARHALF : II_STAREMPTY,
                       hdc, x + i * cx, y, ILD_TRANSPARENT);
    }
    RestoreDC(hdc, iSaved);
}

void ListView_RedrawBackground(LPNMHDR pnmh)
{
    switch (pnmh->code)
    {
    case LVN_ITEMCHANGED:
        {
            LPNMLISTVIEW pnmlv = (LPNMLISTVIEW)pnmh;
            if ((pnmlv->uNewState ^ pnmlv->uOldState) & (LVIS_SELECTED | LVIS_FOCUSED))
            {
                RECT rcClient;
                GetClientRect(pnmh->hwndFrom, &rcClient);

                // -1 stands for all of the items
                if (pnmlv->iItem >= 0)
                {
                    RECT rc = { 0 };
                    ListView_GetItemRect(pnmh->hwndFrom, pnmlv->iItem, &rc, LVIR_BOUNDS);
                    rcClient.top = rc.top;
                    rcClient.bottom = rc.bottom;
                }
                InvalidateRect(pnmh->hwndFrom, &rcClient, TRUE);
            }
        }
        break;

    case HDN_ITEMCHANGED:
        // The list moves what is on the right of the column, together with our
        // focus rectangle.  n.b. this one comes from the header.
        InvalidateRect(GetParent(pnmh->hwndFrom), NULL, TRUE);
        break;

    case NM_SETFOCUS:
    case NM_KILLFOCUS:
        // This can also be the tree, which doesn't mind
        InvalidateRect(pnmh->hwndFrom, NULL, TRUE);
        break;

    default:
        break;
    }
}

void ListView_BeginFill(HWND hwndList, LISTSELECTION *pls)
{
    pls->iItem = ListView_GetNextItem(hwndList, -1, LVNI_SELECTED);
    pls->lParam = (pls->iItem >= 0) ? ListView_GetParam(hwndList, pls->iItem) : 0;

    SetWindowRedraw(hwndList, FALSE);
    ListView_DeleteAllItems(hwndList);
}

void ListView_EndFill(HWND hwndList, const LISTSELECTION *pls)
{
    int cItems = ListView_GetItemCount(hwndList);
    if (pls->iItem >= 0 && cItems > 0)
    {
        int iItem = ListView_FindParam(hwndList, pls->lParam);
        if (iItem < 0)
        {
            iItem = min(pls->iItem, cItems - 1);
        }

        ListView_SetItemState(hwndList, iItem, LVIS_SELECTED | LVIS_FOCUSED,
                              LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(hwndList, iItem, FALSE);
    }

    SetWindowRedraw(hwndList, TRUE);
    InvalidateRect(hwndList, NULL, TRUE);
}

// n.b. ListView_GetCheckState returns something other than FALSE for items
// that don't have a check box
BOOL ListView_IsChecked(HWND hwndList, int iItem)
{
    return ListView_GetItemState(hwndList, iItem, LVIS_STATEIMAGEMASK) == INDEXTOSTATEIMAGEMASK(2);
}

BOOL ListView_HasChecked(HWND hwndList)
{
    for (int i = ListView_GetItemCount(hwndList) - 1; i >= 0; i--)
    {
        if (ListView_IsChecked(hwndList, i))
        {
            return TRUE;
        }
    }
    return FALSE;
}

// The box starts out clear when it is shown again
void ListView_ShowCheckBox(HWND hwndList, int iItem, BOOL fShow)
{
    BOOL fVisible = ListView_GetItemState(hwndList, iItem, LVIS_STATEIMAGEMASK) != 0;
    if (fShow != fVisible)
    {
        ListView_SetItemState(hwndList, iItem, INDEXTOSTATEIMAGEMASK(fShow ? 1 : 0),
                              LVIS_STATEIMAGEMASK);
    }
}

int ListView_GetContextItem(HWND hwndList, POINT *ppt)
{
    int iItem;

    if (ppt->x == -1 && ppt->y == -1)
    {
        // Below the selected row, or in the corner if there is none
        RECT rc = { 0 };
        iItem = ListView_GetNextItem(hwndList, -1, LVNI_SELECTED);
        if (iItem >= 0)
        {
            ListView_EnsureVisible(hwndList, iItem, FALSE);
            ListView_GetItemRect(hwndList, iItem, &rc, LVIR_LABEL);
        }
        ppt->x = rc.left;
        ppt->y = rc.bottom;
        ClientToScreen(hwndList, ppt);
    }
    else
    {
        LVHITTESTINFO lvhti = { 0 };
        lvhti.pt = *ppt;
        ScreenToClient(hwndList, &lvhti.pt);
        iItem = ListView_HitTest(hwndList, &lvhti);
        if (iItem >= 0)
        {
            ListView_SetItemState(hwndList, iItem, LVIS_SELECTED | LVIS_FOCUSED,
                                  LVIS_SELECTED | LVIS_FOCUSED);
        }
    }

    return iItem;
}

void ShowContextMenu(HWND hwnd, HMENU hmenu, POINT pt)
{
    if (hmenu)
    {
        TrackPopupMenu(GetSubMenu(hmenu, 0), TPM_LEFTALIGN | TPM_RIGHTBUTTON,
                       pt.x, pt.y, 0, GetAncestor(hwnd, GA_ROOT), NULL);
        DestroyMenu(hmenu);
    }
}

LRESULT ListView_DrawAlert(LPNMLVCUSTOMDRAW plvcd, BOOL fAlert)
{
    switch (plvcd->nmcd.dwDrawStage)
    {
    case CDDS_PREPAINT:
        return CDRF_NOTIFYITEMDRAW;

    case CDDS_ITEMPREPAINT:
        if (fAlert)
        {
            plvcd->clrText = Util_GetAlertColor();
        }
        break;

    default:
        break;
    }
    return CDRF_DODEFAULT;
}

//****************************************************************************
//
//  Edges and scroll bars
//

// The system only draws the one from before visual styles.  n.b. without one there is no
// theme, and nothing to do.
static void _DrawEdge(HWND hwnd)
{
    HTHEME hTheme = OpenThemeData(hwnd, L"Edit");
    if (!hTheme)
    {
        return;
    }

    HDC hdc = GetWindowDC(hwnd);
    if (hdc)
    {
        RECT rc;
        GetWindowRect(hwnd, &rc);
        OffsetRect(&rc, -rc.left, -rc.top);
        RECT rcInner = rc;
        InflateRect(&rcInner, -1, -1);

        // One pixel is the line, and the rest of it looks like what is inside
        int iSaved = SaveDC(hdc);
        ExcludeClipRect(hdc, rcInner.left, rcInner.top, rcInner.right, rcInner.bottom);
        DrawThemeBackground(hTheme, hdc, EP_EDITTEXT, ETS_NORMAL, &rc, NULL);
        RestoreDC(hdc, iSaved);

        int cxEdge = GetSystemMetrics(SM_CXEDGE);
        int cyEdge = GetSystemMetrics(SM_CYEDGE);
        ExcludeClipRect(hdc, rc.left + cxEdge, rc.top + cyEdge, rc.right - cxEdge, rc.bottom - cyEdge);
        FillRect(hdc, &rcInner, g_skin.GetBrush(SKC_LIST));
        ReleaseDC(hwnd, hdc);
    }
    CloseThemeData(hTheme);
}

static LRESULT CALLBACK _EdgeProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
                                  UINT_PTR uIdSubclass, DWORD_PTR)
{
    if (uMsg == WM_NCDESTROY)
    {
        RemoveWindowSubclass(hwnd, _EdgeProc, uIdSubclass);
    }
    LRESULT lres = DefSubclassProc(hwnd, uMsg, wParam, lParam);
    if (uMsg == WM_NCPAINT)
    {
        _DrawEdge(hwnd);
    }
    return lres;
}

void Edge_Attach(HWND hwnd)
{
    SetWindowSubclass(hwnd, _EdgeProc, 0, 0);
    SetWindowLongPtr(hwnd, GWL_EXSTYLE, GetWindowExStyle(hwnd) | WS_EX_CLIENTEDGE);
    SetWindowPos(hwnd, NULL, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

// Number of columns in the longest line.  All of the edits that scroll to the side use
// g_hfontCode, where every character has the same width.
static int _GetColumnCount(HWND hwndEdit)
{
    int cMax = 0;
    HLOCAL hText = (HLOCAL)SendMessage(hwndEdit, EM_GETHANDLE, 0, 0);
    LPCWSTR pwz = hText ? (LPCWSTR)LocalLock(hText) : NULL;
    if (pwz)
    {
        int c = 0;
        for (int i = GetWindowTextLength(hwndEdit); i > 0; i--, pwz++)
        {
            if (*pwz == L'\n')
            {
                c = 0;
            }
            else if (*pwz == L'\t')
            {
                c = (c / 8 + 1) * 8;
            }
            else if (*pwz != L'\r')
            {
                c += (*pwz >= 0x1100) ? 2 : 1;      // the ones from Asia are wider
            }
            cMax = max(cMax, c);
        }
        LocalUnlock(hText);
    }
    return cMax;
}

//***   _UpdateScrollBars
// NOTES
//  Showing or hiding one of them changes the size, so this gets called again in the middle
//  of it.  That comes to the same result, because it always starts with the room that there
//  is without any scroll bars.  The number of lines can only get smaller when one goes away.
static void _UpdateScrollBars(HWND hwndEdit)
{
    RECT rc;
    RECT rcText;
    TEXTMETRIC tm;
    GetClientRect(hwndEdit, &rc);
    HDC hdc = IsRectEmpty(&rc) ? NULL : GetDC(hwndEdit);
    if (!hdc)
    {
        return;
    }
    HFONT hfontOld = SelectFont(hdc, GetWindowFont(hwndEdit));
    GetTextMetrics(hdc, &tm);
    SelectFont(hdc, hfontOld);
    ReleaseDC(hwndEdit, hdc);

    DWORD dwStyle = GetWindowStyle(hwndEdit);
    int cxBar = GetSystemMetrics(SM_CXVSCROLL);
    int cyBar = GetSystemMetrics(SM_CYHSCROLL);
    Edit_GetRect(hwndEdit, &rcText);
    int cx = rcText.right - rcText.left + ((dwStyle & WS_VSCROLL) ? cxBar : 0);
    int cy = rc.bottom - rcText.top + ((dwStyle & WS_HSCROLL) ? cyBar : 0);

    int cxText = (dwStyle & ES_AUTOHSCROLL) ? _GetColumnCount(hwndEdit) * tm.tmAveCharWidth : 0;
    int cyText = Edit_GetLineCount(hwndEdit) * tm.tmHeight;
    BOOL fHorz = (cxText > cx);
    BOOL fVert = (cyText > cy - (fHorz ? cyBar : 0));
    fHorz = fHorz || (fVert && cxText > cx - cxBar);

    // n.b. nobody could scroll back to the start without them
    if (!fHorz && (dwStyle & WS_HSCROLL))
    {
        Edit_Scroll(hwndEdit, 0, -0x7FFF);
        ShowScrollBar(hwndEdit, SB_HORZ, FALSE);
    }
    else if (fHorz && !(dwStyle & WS_HSCROLL))
    {
        ShowScrollBar(hwndEdit, SB_HORZ, TRUE);
    }
    if (!fVert && (dwStyle & WS_VSCROLL))
    {
        Edit_Scroll(hwndEdit, -Edit_GetFirstVisibleLine(hwndEdit), 0);
        ShowScrollBar(hwndEdit, SB_VERT, FALSE);
    }
    else if (fVert && !(dwStyle & WS_VSCROLL))
    {
        ShowScrollBar(hwndEdit, SB_VERT, TRUE);
    }
}

static LRESULT CALLBACK _ScrollBarsProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
                                        UINT_PTR uIdSubclass, DWORD_PTR)
{
    LRESULT lres;
    switch (uMsg)
    {
    case WM_SIZE:
    case WM_SETFONT:
    case WM_SETTEXT:
    case WM_CHAR:
    case WM_KEYDOWN:
    case WM_CUT:
    case WM_PASTE:
    case WM_CLEAR:
    case WM_UNDO:
    case EM_UNDO:
    case EM_REPLACESEL:
        lres = DefSubclassProc(hwnd, uMsg, wParam, lParam);
        _UpdateScrollBars(hwnd);
        return lres;

    case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, _ScrollBarsProc, uIdSubclass);
        break;

    default:
        break;
    }
    return DefSubclassProc(hwnd, uMsg, wParam, lParam);
}

void Edit_HideScrollBars(HWND hwndEdit)
{
    SetWindowSubclass(hwndEdit, _ScrollBarsProc, 0, 0);
    _UpdateScrollBars(hwndEdit);
}

INT_PTR Edit_ColorAlert(HDC hdc)
{
    SetTextColor(hdc, Util_GetAlertColor());
    SetBkColor(hdc, g_skin.GetColor(SKC_PANE));
    return (INT_PTR)g_skin.GetBrush(SKC_PANE);
}

int ShowMessageText(HWND hwnd, LPCTSTR pszText, UINT uType)
{
    TCHAR szTitle[80];
    LoadString(g_hinst, IDS_APPTITLE, szTitle, ARRAYSIZE(szTitle));
    return SkinMessageBox(GetAncestor(hwnd, GA_ROOT), pszText, szTitle, uType | MB_ICONWARNING);
}

BOOL ConfirmAction(HWND hwnd, UINT idsFormat, LPCTSTR pszName)
{
    TCHAR szFormat[256];
    TCHAR szText[1024];
    LoadString(g_hinst, idsFormat, szFormat, ARRAYSIZE(szFormat));
    wnsprintf(szText, ARRAYSIZE(szText), szFormat, pszName);
    return ShowMessageText(hwnd, szText, MB_YESNO | MB_DEFBUTTON2) == IDYES;
}

void ShowMessage(HWND hwnd, UINT idsFormat, LPCTSTR pszName)
{
    TCHAR szFormat[256];
    TCHAR szText[1024];
    LoadString(g_hinst, idsFormat, szFormat, ARRAYSIZE(szFormat));
    wnsprintf(szText, ARRAYSIZE(szText), szFormat, pszName);
    ShowMessageText(hwnd, szText, MB_OK);
}

void FormatError(LONG lError, LPTSTR pszText, int cchText)
{
    if (!FormatMessage(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL,
                       lError, 0, pszText, cchText, NULL))
    {
        wnsprintf(pszText, cchText, TEXT("%d"), lError);
    }
}

void ShowError(HWND hwnd, UINT idsFormat, LONG lError)
{
    TCHAR szError[256];
    FormatError(lError, szError, ARRAYSIZE(szError));
    ShowMessage(hwnd, idsFormat, szError);
}

void ShowSaveError(HWND hwnd, LONG lError)
{
    switch (lError)
    {
    case ERROR_ACCESS_DENIED:
        ShowError(hwnd, IDS_SAVEDENIED, lError);
        break;

    case ERROR_FILE_NOT_FOUND:
        ShowError(hwnd, IDS_SAVENOMOD, lError);
        break;

    case ERROR_MORE_DATA:
        ShowError(hwnd, IDS_SAVETOOLONG, lError);
        break;

    default:
        ShowError(hwnd, IDS_SAVEFAILED, lError);
        break;
    }
}

void EscapeAmpersands(LPCTSTR pszFrom, LPTSTR pszTo, int cchTo)
{
    // n.b. there is always room for two of them and the terminator
    int cch = 0;
    for (; *pszFrom && cch < cchTo - 2; pszFrom++)
    {
        if (*pszFrom == TEXT('&'))
        {
            pszTo[cch++] = TEXT('&');
        }
        pszTo[cch++] = *pszFrom;
    }
    pszTo[cch] = TEXT('\0');
}

void FormatCount(int c, LPTSTR pszText, int cchText)
{
    TCHAR szSeparator[8];
    TCHAR szNumber[16];
    GetLocaleInfo(LOCALE_USER_DEFAULT, LOCALE_STHOUSAND, szSeparator, ARRAYSIZE(szSeparator));
    wnsprintf(szNumber, ARRAYSIZE(szNumber), TEXT("%d"), c);

    // GetNumberFormat would add decimals if we left it up to the user
    NUMBERFMT nf = { 0 };
    nf.Grouping      = 3;
    nf.lpDecimalSep  = (LPTSTR)TEXT(".");
    nf.lpThousandSep = szSeparator;
    if (!GetNumberFormat(LOCALE_USER_DEFAULT, 0, szNumber, &nf, pszText, cchText))
    {
        StrCpyN(pszText, szNumber, cchText);
    }
}

void FormatDate(double dTime, LPTSTR pszText, int cchText)
{
    // FILETIME counts in 100 ns, and starts in 1601
    ULARGE_INTEGER uli;
    uli.QuadPart = (ULONGLONG)(dTime * 10000) + 116444736000000000;

    FILETIME ft = { uli.LowPart, uli.HighPart };
    FILETIME ftLocal;
    SYSTEMTIME st;
    if (!FileTimeToLocalFileTime(&ft, &ftLocal) || !FileTimeToSystemTime(&ftLocal, &st) ||
        !GetDateFormat(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &st, NULL, pszText, cchText))
    {
        pszText[0] = TEXT('\0');
    }
}

void SetWindowRect(HWND hwnd, const RECT *prc)
{
    SetWindowPos(hwnd, NULL, prc->left, prc->top,
                 max(prc->right - prc->left, 0), max(prc->bottom - prc->top, 0),
                 SWP_NOZORDER | SWP_NOACTIVATE);
}

//***   NextTabStop
// NOTES
//  A multiline edit asks for all keys and then handles TAB by sending
//  WM_NEXTDLGCTL to its parent.  Our parents are nested child windows, which
//  only know about their own controls, so move the focus from the top.
void NextTabStop(HWND hwnd, WPARAM wParam, LPARAM lParam)
{
    HWND hwndNext;

    if (LOWORD(lParam))
    {
        hwndNext = (HWND)wParam;
    }
    else
    {
        hwndNext = GetNextDlgTabItem(GetAncestor(hwnd, GA_ROOT), GetFocus(), wParam != 0);
    }

    if (hwndNext)
    {
        SetFocus(hwndNext);
    }
}

void SendCommand(HWND hwnd, UINT idCmd)
{
    SendMessage(GetAncestor(hwnd, GA_ROOT), WM_COMMAND, idCmd, 0);
}
