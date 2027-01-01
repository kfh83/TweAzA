#include "precomp.h"
#include "toolprev.h"
#include "resource.h"
#include "skin.h"
#include "util.h"

#define CXY_BUTTONMARGIN    4       // around the icon and the text, at 96 DPI
#define CX_BUTTONGAP        2
#define PERCENT_CHECKED     12      // part of the text color in the selected button

typedef struct tagPREVIEWBUTTON
{
    int     iRow;                   // ROW_*
    UINT    ids;
    int     iImage;                 // II_*
} PREVIEWBUTTON;

// As many as there is room for in Options
static const PREVIEWBUTTON c_rgButtons[] =
{
    { 0,    IDS_NEWS,           II_NEWS },
    { 0,    IDS_MYWINDHAWK,     II_MYWINDHAWK },
    { 0,    IDS_SEARCH,         II_SEARCH },
    { 0,    IDS_QUEUE,          II_QUEUE },
    { 1,    IDS_NEWMOD,         II_NEWMOD },
    { 1,    IDS_EDIT,           II_EDIT },
    { 1,    IDS_COMPILE,        II_COMPILE },
    { 1,    IDS_REMOVE,         II_REMOVE },
};

CToolbarPreview::CToolbarPreview() : _hwndRebar(NULL), _hwndArt(NULL), _hicon(NULL)
{
    ZeroMemory(_rghwndTB, sizeof(_rghwndTB));
    ZeroMemory(_rghiml, sizeof(_rghiml));
}

BOOL CToolbarPreview::Create(HWND hwndRebar, HWND hwndArt)
{
    _hwndRebar = hwndRebar;
    _hwndArt = hwndArt;
    for (int i = 0; i < ROW_MAX; i++)
    {
        // Same styles as in the frame
        _rghwndTB[i] = CreateControl(TOOLBARCLASSNAME,
                                     WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS |
                                     TBSTYLE_FLAT | TBSTYLE_LIST |
                                     CCS_NODIVIDER | CCS_NORESIZE | CCS_NOPARENTALIGN,
                                     0, GetParent(hwndRebar), 0);
        if (!_rghwndTB[i])
        {
            return FALSE;
        }
        SendMessage(_rghwndTB[i], TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
        SendMessage(_rghwndTB[i], TB_SETEXTENDEDSTYLE, 0,
                    TBSTYLE_EX_MIXEDBUTTONS | TBSTYLE_EX_HIDECLIPPEDBUTTONS | TBSTYLE_EX_DOUBLEBUFFER);

        REBARBANDINFO rbbi = { 0 };
        rbbi.cbSize    = sizeof(rbbi);
        rbbi.fMask     = RBBIM_STYLE | RBBIM_CHILD;
        rbbi.fStyle    = RBBS_NOGRIPPER | ((i > 0) ? RBBS_BREAK : 0);
        rbbi.hwndChild = _rghwndTB[i];
        SendMessage(hwndRebar, RB_INSERTBAND, (WPARAM)-1, (LPARAM)&rbbi);
    }
    return TRUE;
}

void CToolbarPreview::Destroy()
{
    for (int i = 0; i < ROW_MAX; i++)
    {
        if (_rghwndTB[i])
        {
            SendMessage(_rghwndTB[i], TB_SETIMAGELIST, 0, 0);
            _rghwndTB[i] = NULL;
        }

        // ImageList_Destroy ignores NULL
        ImageList_Destroy(_rghiml[i]);
        _rghiml[i] = NULL;
    }
    if (_hicon)
    {
        DestroyIcon(_hicon);
        _hicon = NULL;
    }
}

// Takes over himl
void CToolbarPreview::_FillRow(int iRow, HIMAGELIST himl)
{
    HWND hwndTB = _rghwndTB[iRow];
    SetWindowRedraw(hwndTB, FALSE);
    SendMessage(hwndTB, TB_SETIMAGELIST, 0, (LPARAM)himl);
    ImageList_Destroy(_rghiml[iRow]);
    _rghiml[iRow] = himl;

    // The buttons only get smaller if they are added again
    SendMessage(hwndTB, TB_SETBUTTONSIZE, 0, 0);
    while (SendMessage(hwndTB, TB_DELETEBUTTON, 0, 0))
    {
        // keep going until they are all gone
    }
    for (int i = 0; i < ARRAYSIZE(c_rgButtons); i++)
    {
        if (c_rgButtons[i].iRow == iRow)
        {
            TCHAR szText[40];
            LoadString(g_hinst, c_rgButtons[i].ids, szText, ARRAYSIZE(szText));

            TBBUTTON tbb = { 0 };
            tbb.iBitmap   = c_rgButtons[i].iImage;
            tbb.idCommand = i + 1;
            tbb.fsState   = (BYTE)((i == 0) ? TBSTATE_ENABLED | TBSTATE_CHECKED : TBSTATE_ENABLED);
            tbb.fsStyle   = BTNS_BUTTON | BTNS_AUTOSIZE | BTNS_SHOWTEXT;
            tbb.iString   = (INT_PTR)szText;
            SendMessage(hwndTB, TB_ADDBUTTONS, 1, (LPARAM)&tbb);
        }
    }
    SendMessage(hwndTB, TB_AUTOSIZE, 0, 0);
    SetWindowRedraw(hwndTB, TRUE);
    InvalidateRect(hwndTB, NULL, TRUE);

    REBARBANDINFO rbbi = { 0 };
    rbbi.cbSize     = sizeof(rbbi);
    rbbi.fMask      = RBBIM_CHILDSIZE;
    rbbi.cyMinChild = HIWORD((DWORD)SendMessage(hwndTB, TB_GETBUTTONSIZE, 0, 0));
    SendMessage(_hwndRebar, RB_SETBANDINFO, iRow, (LPARAM)&rbbi);
}

void CToolbarPreview::Update(LPCTSTR pszSkin, BOOL fCompact)
{
    for (int i = 0; i < ROW_MAX; i++)
    {
        BOOL fLarge = (i == ROW_PLACES && !fCompact);
        HIMAGELIST himl = _rghwndTB[i] ? Util_CreateImageList(pszSkin, ScaleX(fLarge ? 24 : 16)) : NULL;
        if (himl)
        {
            _FillRow(i, himl);
        }
    }

    // As high as its rows, those depend on the icons.  Without a visual style the rebar
    // never erases what is below them, the old icons would still be there.
    RECT rcWindow;
    RECT rcClient;
    GetWindowRect(_hwndRebar, &rcWindow);
    GetClientRect(_hwndRebar, &rcClient);
    SetWindowPos(_hwndRebar, NULL, 0, 0, rcWindow.right - rcWindow.left,
                 rcWindow.bottom - rcWindow.top - rcClient.bottom +
                 (int)SendMessage(_hwndRebar, RB_GETBARHEIGHT, 0, 0),
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

    HICON hicon;
    if (SUCCEEDED(Skin_LoadIcon(pszSkin, IDI_MAINAPP, GetSystemMetrics(SM_CXSMICON), &hicon)))
    {
        if (_hicon)
        {
            DestroyIcon(_hicon);
        }
        _hicon = hicon;
    }

    Skin_LoadArt(pszSkin, &_art);
    ShowWindow(_hwndRebar, _art.IsEmpty() ? SW_SHOW : SW_HIDE);
    ShowWindow(_hwndArt, _art.IsEmpty() ? SW_HIDE : SW_SHOW);
    InvalidateRect(_hwndArt, NULL, TRUE);
}

//****************************************************************************
//
//  Skins with pictures
//

void CToolbarPreview::_DrawTitle(HDC hdc, const RECT *prcFrame)
{
    _art.DrawFrame(hdc, prcFrame, TRUE, FALSE);
    for (int i = 0; i < SKB_MAX; i++)
    {
        _art.DrawButton(hdc, i, SKBS_NORMAL, FALSE, prcFrame);
    }

    POINT pt;
    _art.GetIconPos(&pt);
    DrawIconEx(hdc, prcFrame->left + pt.x, prcFrame->top + pt.y, _hicon, GetSystemMetrics(SM_CXSMICON),
               GetSystemMetrics(SM_CYSMICON), 0, NULL, DI_NORMAL);

    TCHAR szTitle[80];
    LoadString(g_hinst, IDS_APPTITLE, szTitle, ARRAYSIZE(szTitle));
    _art.GetTitlePos(&pt);
    SetTextColor(hdc, _art.GetColor(SKC_TITLE));
    TextOut(hdc, prcFrame->left + pt.x, prcFrame->top + pt.y, szTitle, lstrlen(szTitle));
}

// prc is where there is still room, and loses the row at the top
void CToolbarPreview::_DrawRow(HDC hdc, int iRow, RECT *prc)
{
    int cxIcon = 0;
    int cyIcon = 0;
    ImageList_GetIconSize(_rghiml[iRow], &cxIcon, &cyIcon);
    int cxyMargin = ScaleX(CXY_BUTTONMARGIN);
    BOOL fTabs = (iRow == ROW_PLACES && _art.HasGroup(SKG_TABS));

    RECT rcRow = *prc;
    rcRow.bottom = rcRow.top + (fTabs ? _art.GetTabHeight() : cyIcon + 2 * cxyMargin);
    prc->top = rcRow.bottom;
    FillRect(hdc, &rcRow, _art.GetBrush(SKC_TOOLBAR));
    if (fTabs)
    {
        _art.DrawStrip(hdc, SKS_TABBACK, &rcRow);
    }

    RECT rc = rcRow;
    rc.left += fTabs ? _art.GetTabsLeft() : ScaleX(CX_BUTTONGAP);
    for (int i = 0; i < ARRAYSIZE(c_rgButtons); i++)
    {
        if (c_rgButtons[i].iRow != iRow)
        {
            continue;
        }

        TCHAR szText[40];
        LoadString(g_hinst, c_rgButtons[i].ids, szText, ARRAYSIZE(szText));
        if (fTabs)
        {
            rc.right = rc.left + _art.GetTabWidth(_rghiml[iRow], szText);
            _art.DrawTab(hdc, (i == 0) ? SKS_TABSELECTED : SKS_TAB, _rghiml[iRow],
                         c_rgButtons[i].iImage, szText, &rc);
        }
        else
        {
            SIZE siz = { 0 };
            GetTextExtentPoint32(hdc, szText, lstrlen(szText), &siz);
            rc.right = rc.left + cxIcon + siz.cx + 3 * cxyMargin;
            if (_art.HasGroup(SKG_TOOLBAR))
            {
                _art.DrawStrip(hdc, (i == 0) ? SKS_BUTTONCHECKED : SKS_BUTTON, &rc);
            }
            else if (i == 0)
            {
                // Same as in CFrame::_DrawToolbar
                SetDCBrushColor(hdc, Util_BlendColors(_art.GetColor(SKC_TOOLBAR),
                                                      _art.GetColor(SKC_TOOLBARTEXT), PERCENT_CHECKED));
                FillRect(hdc, &rc, GetStockBrush(DC_BRUSH));
                FrameRect(hdc, &rc, _art.GetBrush(SKC_BORDER));
            }
            ImageList_Draw(_rghiml[iRow], c_rgButtons[i].iImage, hdc, rc.left + cxyMargin,
                           rc.top + cxyMargin, ILD_TRANSPARENT);

            RECT rcText = rc;
            rcText.left += cxIcon + 2 * cxyMargin;
            SetTextColor(hdc, _art.GetColor(SKC_TOOLBARTEXT));
            DrawText(hdc, szText, -1, &rcText, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            rc.right += ScaleX(CX_BUTTONGAP);
        }
        rc.left = rc.right;
    }
}

void CToolbarPreview::Draw(const DRAWITEMSTRUCT *pdis)
{
    HDC hdc = pdis->hDC;
    RECT rc = pdis->rcItem;
    int iSaved = SaveDC(hdc);
    SelectFont(hdc, g_hfontUI);
    SetBkMode(hdc, TRANSPARENT);

    // The page is visible at the round corners
    DrawThemeParentBackground(pdis->hwndItem, hdc, &rc);
    if (_art.HasGroup(SKG_FRAME))
    {
        int iCorner = _art.GetRoundCorner();
        HRGN hrgn = CreateRoundRectRgn(rc.left, rc.top, rc.right + 1, rc.bottom + 1, iCorner, iCorner);
        ExtSelectClipRgn(hdc, hrgn, RGN_AND);
        DeleteRgn(hrgn);
        _DrawTitle(hdc, &rc);

        RECT rcMargins;
        _art.GetFrameMargins(&rcMargins);
        rc.left   += rcMargins.left;
        rc.top    += rcMargins.top;
        rc.right  -= rcMargins.right;
        rc.bottom -= rcMargins.bottom;
    }
    else
    {
        FrameRect(hdc, &rc, _art.GetBrush(SKC_BORDER));
        InflateRect(&rc, -1, -1);
    }

    // There may be more buttons than there is room for
    IntersectClipRect(hdc, rc.left, rc.top, rc.right, rc.bottom);
    for (int i = 0; i < ROW_MAX; i++)
    {
        _DrawRow(hdc, i, &rc);
    }
    FillRect(hdc, &rc, _art.GetBrush(SKC_LIST));
    RestoreDC(hdc, iSaved);
}
