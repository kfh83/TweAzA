#include "precomp.h"
#include "settings.h"
#include "library.h"
#include "modset.h"
#include "modsrc.h"
#include "resource.h"
#include "skinart.h"
#include "util.h"
#include "windhawk.h"

//
// Every row has room for five control ids.  Rows that need fewer controls
// leave the others unused, so that an id can always be mapped to its setting.
//
#define IDC_ROWFIRST        2000

enum
{
    RC_DESCRIPTION = 0,
    RC_LABEL,
    RC_FIELD,
    RC_ADD,
    RC_REMOVE,
    RC_MAX
};

#define ROWCONTROLID(iSetting, iControl)    (IDC_ROWFIRST + (iSetting) * RC_MAX + (iControl))

// Layout of the form in dialog units
#define DX_MARGIN           7
#define DY_MARGIN           7
#define DX_FIELD            200     // width of the fields, or half of the form if that is more
#define DX_FIELDMIN         60
#define DX_COMBO            124     // at least, if there is room for it
#define DY_NAME             8
#define DY_FIELD            14
#define DY_CHECKBOX         10
#define DY_BUTTONS          32      // two of them, and the space between them
#define DY_TEXT             16
#define DY_DESCRIPTIONGAP   1       // below the name
#define DY_FIELDGAP         3       // above the field
#define DY_ROWGAP           9
#define DY_HEADINGGAP       5       // below a heading
#define DY_LINES            40      // four lines of text
#define DY_DROPDOWN         100     // height of an open drop-down list
#define DX_BUTTON           50
#define DY_BUTTON           14
#define DXY_RELATED         4
#define DX_INDENT           8       // for the settings in a group
#define DX_CHECKGAP         4       // between a check box and its name

// In a page like this the column with Reset and Apply would be larger than what is left of
// the fields, so they go below the form
#define DX_NARROWMAX        (2 * DX_MARGIN + DX_FIELD + DX_MARGIN + 2 * DX_BUTTON + DXY_RELATED)
#define DY_NARROWMIN        120

//****************************************************************************
//
//  CSettingsForm
//

CSettingsForm::CSettingsForm() : _pSettings(NULL), _cSettings(0), _prgText(NULL), _hwndReset(NULL),
                                 _hwndApply(NULL), _yPos(0),
                                 _iWheelDelta(0), _fLoading(FALSE), _hfontBold(NULL), _hfontSmall(NULL)
{
}

void CSettingsForm::SetEmptyText(UINT ids)
{
    TCHAR szText[128];
    LoadString(g_hinst, ids, szText, ARRAYSIZE(szText));
    SetDlgItemText(_hwnd, IDC_SETTINGSTEXT, szText);
}

void CSettingsForm::SetSettings(const MODSETTING *pSettings, int cSettings, const SETTINGVALUE *psv,
                                BOOL fKeepPos)
{
    _fLoading = TRUE;
    SetWindowRedraw(_hwnd, FALSE);

    HWND hwndNext;
    for (HWND hwndChild = ::GetWindow(_hwnd, GW_CHILD); hwndChild; hwndChild = hwndNext)
    {
        hwndNext = ::GetWindow(hwndChild, GW_HWNDNEXT);
        if (GetDlgCtrlID(hwndChild) >= IDC_ROWFIRST)
        {
            DestroyWindow(hwndChild);
        }
    }

    _pSettings = pSettings;
    _cSettings = cSettings;
    LocalFree(_prgText);
    _prgText = (ROWTEXT *)LocalAlloc(LPTR, cSettings * sizeof(*_prgText));
    if (!fKeepPos)
    {
        _yPos = 0;
    }

    for (int i = 0; i < _cSettings; i++)
    {
        _CreateRow(i, &psv[i]);
    }
    _UpdateThemes();

    // The buttons come last in the tab order
    const HWND rghwndButtons[] = { _hwndReset, _hwndApply };
    for (int i = 0; i < ARRAYSIZE(rghwndButtons); i++)
    {
        ShowWindow(rghwndButtons[i], (_cSettings > 0) ? SW_SHOW : SW_HIDE);
        SetWindowPos(rghwndButtons[i], HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    ShowWindow(GetDlgItem(_hwnd, IDC_SETTINGSTEXT), (_cSettings == 0) ? SW_SHOW : SW_HIDE);

    _UpdateScrollBar();
    _Layout();

    SetWindowRedraw(_hwnd, TRUE);
    RedrawWindow(_hwnd, NULL, NULL,
                 RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN);
    _fLoading = FALSE;
}

HWND CSettingsForm::_CreateRowControl(int iSetting, int iControl, LPCTSTR pszClass,
                                      LPCTSTR pszText, DWORD dwStyle, DWORD dwExStyle)
{
    HWND hwnd = CreateControl(pszClass, WS_VISIBLE | dwStyle, dwExStyle, _hwnd,
                              ROWCONTROLID(iSetting, iControl));
    if (hwnd)
    {
        SetWindowFont(hwnd, GetWindowFont(_hwnd), FALSE);
        SetWindowText(hwnd, pszText);
    }
    return hwnd;
}

// Fills in one value for every setting, except for the ones that the form can't
// change
void CSettingsForm::GetValues(SETTINGVALUE *psv)
{
    for (int i = 0; i < _cSettings; i++)
    {
        HWND hwndField = GetDlgItem(_hwnd, ROWCONTROLID(i, RC_FIELD));

        switch (_pSettings[i].iType)
        {
        case ST_BOOL:
            psv[i].iValue = (Button_GetCheck(hwndField) == BST_CHECKED);
            break;

        case ST_TEXT:
        case ST_LINES:
            GetWindowText(hwndField, psv[i].szText, ARRAYSIZE(psv[i].szText));
            break;

        case ST_ENUM:
            psv[i].iValue = ComboBox_GetCurSel(hwndField);
            break;

        default:
            break;
        }
    }
}

// The second button is Save, there is nothing to save right after this
void CSettingsForm::SetFieldText(int iSetting, LPCTSTR psz)
{
    HWND hwndField = GetDlgItem(_hwnd, ROWCONTROLID(iSetting, RC_FIELD));
    HWND hwndSave = GetDlgItem(_hwnd, ROWCONTROLID(iSetting, RC_REMOVE));

    _fLoading = TRUE;
    SetWindowText(hwndField, psz);
    _fLoading = FALSE;

    // A disabled window can't have the focus, and won't give it back either
    if (GetFocus() == hwndSave)
    {
        SetFocus(hwndField);
    }
    EnableWindow(hwndSave, FALSE);
}

LPTSTR CSettingsForm::GetFieldText(int iSetting)
{
    HWND hwndField = GetDlgItem(_hwnd, ROWCONTROLID(iSetting, RC_FIELD));
    int cch = GetWindowTextLength(hwndField) + 1;
    LPTSTR psz = (LPTSTR)LocalAlloc(LPTR, cch * sizeof(TCHAR));
    if (psz)
    {
        GetWindowText(hwndField, psz, cch);
    }
    return psz;
}

void CSettingsForm::FocusField(int iSetting)
{
    HWND hwndField = GetDlgItem(_hwnd, ROWCONTROLID(iSetting, RC_FIELD));
    SetFocus(hwndField);
    if (_pSettings[iSetting].iType == ST_TEXT || _pSettings[iSetting].iType == ST_LINES)
    {
        Edit_SetSel(hwndField, 0, -1);
    }
}

void CSettingsForm::FocusAddButton(int iSetting)
{
    SetFocus(GetDlgItem(_hwnd, ROWCONTROLID(iSetting, RC_ADD)));
}

void CSettingsForm::_CreateRow(int iSetting, const SETTINGVALUE *psv)
{
    const MODSETTING *pss = &_pSettings[iSetting];
    DWORD dwReadOnly = pss->fReadOnly ? ES_READONLY : 0;
    if (!pss->pszName)
    {
        return;
    }

    if (pss->pszDescription)
    {
        HWND hwndDescription = _CreateRowControl(iSetting, RC_DESCRIPTION, WC_STATIC, pss->pszDescription,
                                                 SS_NOPREFIX | SS_EDITCONTROL, 0);
        if (_hfontSmall)
        {
            SetWindowFont(hwndDescription, _hfontSmall, FALSE);
        }
    }

    if (pss->iType == ST_BOOL)
    {
        TCHAR szName[256];
        EscapeAmpersands(pss->pszName, szName, ARRAYSIZE(szName));
        HWND hwndCheck = _CreateRowControl(iSetting, RC_FIELD, WC_BUTTON, szName,
                                           WS_TABSTOP | BS_AUTOCHECKBOX | BS_MULTILINE | BS_NOTIFY, 0);
        Button_SetCheck(hwndCheck, psv->iValue ? BST_CHECKED : BST_UNCHECKED);
        if (_hfontBold)
        {
            SetWindowFont(hwndCheck, _hfontBold, FALSE);
        }
        return;
    }

    //
    // The label has to be created right before its field.  Screen readers use
    // that order to find the name of the field.
    //
    HWND hwndLabel = _CreateRowControl(iSetting, RC_LABEL, WC_STATIC, pss->pszName,
                                       SS_NOPREFIX | (pss->pszElement ? SS_ENDELLIPSIS : SS_EDITCONTROL), 0);
    if (_hfontBold)
    {
        SetWindowFont(hwndLabel, _hfontBold, FALSE);
    }

    if (pss->iType == ST_GROUP)
    {
        if (pss->pszElement)
        {
            // There is always at least one element, that is where the user can add more
            TCHAR szText[40];
            LoadString(g_hinst, IDS_ADDELEMENT, szText, ARRAYSIZE(szText));
            _CreateRowControl(iSetting, RC_ADD, WC_BUTTON, szText, WS_TABSTOP | BS_PUSHBUTTON | BS_NOTIFY, 0);
            LoadString(g_hinst, IDS_REMOVE, szText, ARRAYSIZE(szText));
            _CreateRowControl(iSetting, RC_REMOVE, WC_BUTTON, szText,
                              WS_TABSTOP | BS_PUSHBUTTON | BS_NOTIFY | ((pss->cElements < 2) ? WS_DISABLED : 0),
                              0);
        }
        return;
    }

    switch (pss->iType)
    {
    case ST_TEXT:
        {
            HWND hwndEdit = _CreateRowControl(iSetting, RC_FIELD, WC_EDIT, psv->szText,
                                              WS_TABSTOP | ES_AUTOHSCROLL | dwReadOnly,
                                              WS_EX_CLIENTEDGE);
            Edit_LimitText(hwndEdit, ARRAYSIZE(psv->szText) - 1);
        }
        break;

    case ST_LINES:
    case ST_JSON:
        {
            HWND hwndEdit = _CreateRowControl(iSetting, RC_FIELD, WC_EDIT, psv->szText,
                                              WS_TABSTOP | WS_VSCROLL | ES_MULTILINE |
                                              ES_AUTOVSCROLL | ES_WANTRETURN | dwReadOnly,
                                              WS_EX_CLIENTEDGE);
            Edit_HideScrollBars(hwndEdit);
            if (pss->iType == ST_LINES)
            {
                Edit_LimitText(hwndEdit, ARRAYSIZE(psv->szText) - 1);
            }
            else
            {
                TCHAR szText[40];
                LoadString(g_hinst, IDS_LOADTEXT, szText, ARRAYSIZE(szText));
                _CreateRowControl(iSetting, RC_ADD, WC_BUTTON, szText,
                                  WS_TABSTOP | BS_PUSHBUTTON | BS_NOTIFY, 0);
                LoadString(g_hinst, IDS_SAVETEXT, szText, ARRAYSIZE(szText));
                _CreateRowControl(iSetting, RC_REMOVE, WC_BUTTON, szText,
                                  WS_TABSTOP | WS_DISABLED | BS_PUSHBUTTON | BS_NOTIFY, 0);
            }
        }
        break;

    case ST_ENUM:
        {
            HWND hwndCombo = _CreateRowControl(iSetting, RC_FIELD, WC_COMBOBOX, NULL,
                                               WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 0);
            LPCTSTR psz = pss->pszChoices;
            for (int i = 0; i < pss->cChoices; i++)
            {
                ComboBox_AddString(hwndCombo, psz);
                psz += lstrlen(psz) + 1;
            }
            ComboBox_SetCurSel(hwndCombo, psv->iValue);
        }
        break;

    default:
        ASSERT(FALSE);
        break;
    }
}

// The visual style would draw the text of these with its own color, which may be the same
// as our background
void CSettingsForm::_UpdateThemes()
{
    LPCWSTR pwzTheme = g_skin.IsColorSet(SKC_LISTTEXT) ? L"" : NULL;
    for (int i = 0; i < _cSettings; i++)
    {
        if (_pSettings[i].iType == ST_BOOL)
        {
            SetWindowTheme(GetDlgItem(_hwnd, ROWCONTROLID(i, RC_FIELD)), pwzTheme, pwzTheme);
        }
    }
}

//***   _GetTextHeight
// NOTES
//  Many of the descriptions end with an empty line, that doesn't count.
//
//  If there is less room, the lines break in the same places until the longest one doesn't
//  fit anymore.
static int _GetTextHeight(HDC hdc, LPCTSTR psz, int cx, TEXTHEIGHT *pth)
{
    if (cx >= pth->cxMin && cx <= pth->cxMax)
    {
        return pth->cy;
    }

    int cch = psz ? lstrlen(psz) : 0;
    while (cch > 0 && StrChr(TEXT(" \t\r\n"), psz[cch - 1]))
    {
        cch--;
    }

    RECT rc = { 0, 0, cx, 0 };
    if (cch > 0)
    {
        // The same as what SS_EDITCONTROL does
        DrawText(hdc, psz, cch, &rc, DT_CALCRECT | DT_LEFT | DT_WORDBREAK | DT_EXPANDTABS | DT_NOPREFIX |
                                     DT_EDITCONTROL);
    }

    // With the same height as before, it is the same for everything in between too.  A single
    // line doesn't get any lower.
    TEXTMETRIC tm;
    GetTextMetrics(hdc, &tm);
    BOOL fSame = (pth->cxMax > 0 && rc.bottom == pth->cy);
    pth->cxMin = fSame ? min(pth->cxMin, rc.right) : rc.right;
    pth->cxMax = (rc.bottom <= tm.tmHeight) ? INT_MAX : fSame ? max(pth->cxMax, cx) : cx;
    pth->cy    = rc.bottom;
    return rc.bottom;
}

// Wide enough for all of the choices
static int _GetComboWidth(HDC hdc, const MODSETTING *pss, ROWTEXT *prt)
{
    if (prt->cxCombo > 0)
    {
        return prt->cxCombo;
    }

    int cx = 0;
    LPCTSTR psz = pss->pszChoices;
    for (int i = 0; i < pss->cChoices; i++)
    {
        SIZE siz;
        int cch = lstrlen(psz);
        if (GetTextExtentPoint32(hdc, psz, cch, &siz))
        {
            cx = max(cx, siz.cx);
        }
        psz += cch + 1;
    }

    // The button, and the scroll bar of the list
    prt->cxCombo = cx + 2 * GetSystemMetrics(SM_CXVSCROLL) + 4 * GetSystemMetrics(SM_CXEDGE);
    return prt->cxCombo;
}

// Only if there is something to do, this happens all the time while the frame is being sized.
// Failure is nonfatal, the controls just stay where they are until the next time.
//
// n.b. for a combo box cy includes the list, so it never has that height.  Giving it the same
// size again takes longer than everything else in the form.
static void _DeferMove(HDWP *phdwp, HWND hwnd, int x, int y, int cx, int cy, BOOL fCombo)
{
    RECT rc;
    GetWindowRect(hwnd, &rc);
    MapWindowRect(HWND_DESKTOP, GetParent(hwnd), &rc);
    BOOL fSameSize = (rc.right - rc.left == cx && (fCombo || rc.bottom - rc.top == cy));
    if (*phdwp && (!fSameSize || rc.left != x || rc.top != y))
    {
        *phdwp = DeferWindowPos(*phdwp, hwnd, NULL, x, y, cx, cy,
                                SWP_NOZORDER | SWP_NOACTIVATE | (fSameSize ? SWP_NOSIZE : 0));
    }
}

//-----------------------------------------------------------------------------
// DESCRIPTION:  Finds the place for all of the rows.
//
// PARAMETERS:   1. cxForm - width of the client area.  The descriptions need more
//                  lines if it is narrow.
//               2. fMove - also move the controls there
//
// RETURN:       The height that all of them need together.
//-----------------------------------------------------------------------------
int CSettingsForm::_LayoutRows(int cxForm, BOOL fMove)
{
    HDC hdc = GetDC(_hwnd);
    if (!hdc)
    {
        return 0;
    }
    HFONT hfont = GetWindowFont(_hwnd);
    HFONT hfontOld = SelectFont(hdc, hfont);
    HDWP hdwp = fMove ? BeginDeferWindowPos(_cSettings * RC_MAX) : NULL;

    // Reset and Apply have a column of their own, so there is never anything below them
    int cxMargin = _MapX(DX_MARGIN);
    int cxRelated = _MapX(DXY_RELATED);
    int cxButton = _MapX(DX_BUTTON);
    int cyButton = _MapY(DY_BUTTON);
    int cxColumn = (GetParent(_hwndApply) == _hwnd) ? cxMargin + 2 * cxButton + cxRelated : 0;
    int xRight = max(cxForm - cxMargin - cxColumn, cxMargin + _MapX(DX_FIELDMIN));
    int xFieldRight = min(max(cxForm / 2, cxMargin + _MapX(DX_FIELD)), xRight);
    int y = _MapY(DY_MARGIN) - (fMove ? _yPos : 0);
    int yStart = y;
    int cyGap = 0;

    for (int i = 0; i < _cSettings; i++)
    {
        const MODSETTING *pss = &_pSettings[i];
        if (!pss->pszName)
        {
            continue;
        }

        ROWTEXT rtNone = { 0 };
        ROWTEXT *prt = _prgText ? &_prgText[i] : &rtNone;
        BOOL fCheck = (pss->iType == ST_BOOL);
        HWND hwndName = GetDlgItem(_hwnd, ROWCONTROLID(i, fCheck ? RC_FIELD : RC_LABEL));
        HWND hwndField = GetDlgItem(_hwnd, ROWCONTROLID(i, RC_FIELD));
        HWND hwndAdd = GetDlgItem(_hwnd, ROWCONTROLID(i, RC_ADD));
        HWND hwndRemove = GetDlgItem(_hwnd, ROWCONTROLID(i, RC_REMOVE));
        int x = max(min(cxMargin + pss->iLevel * _MapX(DX_INDENT), xFieldRight - _MapX(DX_FIELDMIN)), cxMargin);
        y += cyGap;

        // Name.  Add and Remove are in line with the right edge of the fields, there is only
        // one line next to them.
        int cyName = _MapY(fCheck ? DY_CHECKBOX : DY_NAME);
        if (!pss->pszElement)
        {
            TEXTMETRIC tm;
            SelectFont(hdc, _hfontBold ? _hfontBold : hfont);
            GetTextMetrics(hdc, &tm);
            int cxCheck = fCheck ? GetSystemMetrics(SM_CXMENUCHECK) + _MapX(DX_CHECKGAP) : 0;
            int cyText = _GetTextHeight(hdc, pss->pszName, max(xRight - x - cxCheck, 1), &prt->thName);
            cyName += max(cyText - tm.tmHeight, 0);
            SelectFont(hdc, hfont);
        }
        if (pss->pszElement)
        {
            int xAdd = max(xFieldRight - 2 * cxButton - cxRelated, x);
            if (fMove)
            {
                _DeferMove(&hdwp, hwndName, x, y + (cyButton - cyName) / 2, max(xAdd - cxRelated - x, 0), cyName,
                           FALSE);
                _DeferMove(&hdwp, hwndAdd, xAdd, y, cxButton, cyButton, FALSE);
                _DeferMove(&hdwp, hwndRemove, xAdd + cxButton + cxRelated, y, cxButton, cyButton, FALSE);
            }
            cyName = cyButton;
        }
        else if (fMove)
        {
            _DeferMove(&hdwp, hwndName, x, y, xRight - x, cyName, FALSE);
        }
        y += cyName;

        SelectFont(hdc, _hfontSmall ? _hfontSmall : hfont);
        int cyDescription = _GetTextHeight(hdc, pss->pszDescription, xRight - x, &prt->thDescription);
        SelectFont(hdc, hfont);
        if (cyDescription > 0)
        {
            y += _MapY(DY_DESCRIPTIONGAP);
        }
        if (fMove && pss->pszDescription)
        {
            _DeferMove(&hdwp, GetDlgItem(_hwnd, ROWCONTROLID(i, RC_DESCRIPTION)), x, y, xRight - x, cyDescription,
                       FALSE);
        }
        y += cyDescription;

        // Field
        int cx = xFieldRight - x;
        int cyField = 0;
        int cyWindow = 0;
        switch (pss->iType)
        {
        case ST_TEXT:
            cyField = cyWindow = _MapY(DY_FIELD);
            break;

        case ST_ENUM:
            cx = min(max(_GetComboWidth(hdc, pss, prt), _MapX(DX_COMBO)), xRight - x);
            cyField = _MapY(DY_FIELD);
            cyWindow = _MapY(DY_DROPDOWN);      // n.b. includes the list
            break;

        case ST_JSON:
            cx = max(cx - cxRelated - cxButton, 0);
            cyField = cyWindow = _MapY(DY_LINES);
            break;

        case ST_LINES:
            cyField = cyWindow = _MapY(DY_LINES);
            break;

        default:
            break;
        }
        if (cyField > 0)
        {
            y += _MapY(DY_FIELDGAP);
            if (fMove)
            {
                _DeferMove(&hdwp, hwndField, x, y, cx, cyWindow, pss->iType == ST_ENUM);
                if (pss->iType == ST_JSON)
                {
                    int xButton = x + cx + cxRelated;
                    _DeferMove(&hdwp, hwndAdd, xButton, y, cxButton, cyButton, FALSE);
                    _DeferMove(&hdwp, hwndRemove, xButton, y + _MapY(DY_BUTTONS) - cyButton, cxButton, cyButton,
                               FALSE);
                }
            }
            y += cyField;
        }

        // Check boxes stay together
        BOOL fCheckNext = (i + 1 < _cSettings && _pSettings[i + 1].iType == ST_BOOL);
        cyGap = _MapY((fCheck && fCheckNext) ? DXY_RELATED :
                      (pss->iType == ST_GROUP) ? DY_HEADINGGAP : DY_ROWGAP);
    }

    SelectFont(hdc, hfontOld);
    ReleaseDC(_hwnd, hdc);
    if (hdwp)
    {
        EndDeferWindowPos(hdwp);
    }
    return y - yStart + 2 * _MapY(DY_MARGIN);
}

void CSettingsForm::_Layout()
{
    RECT rc;
    GetClientRect(_hwnd, &rc);
    _LayoutRows(rc.right, TRUE);

    int cxMargin = _MapX(DX_MARGIN);
    int cyMargin = _MapY(DY_MARGIN);
    if (GetParent(_hwndApply) == _hwnd)
    {
        int cxButton = _MapX(DX_BUTTON);
        int cyButton = _MapY(DY_BUTTON);
        int xApply = rc.right - cxMargin - cxButton;
        int yButton = rc.bottom - cyMargin - cyButton;
        MoveWindow(_hwndReset, xApply - _MapX(DXY_RELATED) - cxButton, yButton, cxButton, cyButton, TRUE);
        MoveWindow(_hwndApply, xApply, yButton, cxButton, cyButton, TRUE);
    }
    MoveWindow(GetDlgItem(_hwnd, IDC_SETTINGSTEXT), cxMargin, cyMargin, max(rc.right - 2 * cxMargin, 0),
               _MapY(DY_TEXT), TRUE);
}

void CSettingsForm::_UpdateScrollBar()
{
    RECT rc;
    GetClientRect(_hwnd, &rc);

    //
    // n.b. the scroll bar goes away if there is room for everything, and we get a WM_SIZE
    // in here then.  This always starts with the width that there is without it, so that it
    // comes to the same result again.  The rows don't get lower if there is less room.
    //
    int cxBar = GetSystemMetrics(SM_CXVSCROLL);
    int cxForm = rc.right + ((GetWindowStyle(_hwnd) & WS_VSCROLL) ? cxBar : 0);
    int cyContent = _LayoutRows(cxForm, FALSE);
    if (cyContent > rc.bottom)
    {
        cyContent = _LayoutRows(cxForm - cxBar, FALSE);
    }

    SCROLLINFO si = { 0 };
    si.cbSize = sizeof(si);
    si.fMask  = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMax   = cyContent - 1;
    si.nPage  = rc.bottom;
    si.nPos   = _yPos;
    SetScrollInfo(_hwnd, SB_VERT, &si, TRUE);

    // Pick up the position after the system has clamped it
    _yPos = GetScrollPos(_hwnd, SB_VERT);
}

void CSettingsForm::_ScrollTo(int yPos)
{
    int yPosOld = _yPos;

    SCROLLINFO si = { 0 };
    si.cbSize = sizeof(si);
    si.fMask  = SIF_POS;
    si.nPos   = max(yPos, 0);
    SetScrollInfo(_hwnd, SB_VERT, &si, TRUE);
    _yPos = GetScrollPos(_hwnd, SB_VERT);

    if (_yPos != yPosOld)
    {
        //
        // Move the controls and repaint, rather than ScrollWindowEx.  That one
        // would take the buttons along.
        //
        SetWindowRedraw(_hwnd, FALSE);
        for (HWND hwndChild = ::GetWindow(_hwnd, GW_CHILD); hwndChild;
             hwndChild = ::GetWindow(hwndChild, GW_HWNDNEXT))
        {
            if (GetDlgCtrlID(hwndChild) >= IDC_ROWFIRST)
            {
                RECT rc;
                GetWindowRect(hwndChild, &rc);
                MapWindowRect(HWND_DESKTOP, _hwnd, &rc);
                SetWindowPos(hwndChild, NULL, rc.left, rc.top + yPosOld - _yPos, 0, 0,
                             SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
        }
        SetWindowRedraw(_hwnd, TRUE);
        RedrawWindow(_hwnd, NULL, NULL,
                     RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    }
}

void CSettingsForm::_EnsureVisible(int iSetting, HWND hwndControl)
{
    RECT rc;
    RECT rcControl;
    GetClientRect(_hwnd, &rc);
    GetWindowRect(hwndControl, &rcControl);
    MapWindowPoints(HWND_DESKTOP, _hwnd, (LPPOINT)&rcControl, 2);

    // Somebody who gets there with TAB wants to see the name too.  Not with the mouse, the
    // control must not run away from it.
    int cyMargin = _MapY(DXY_RELATED);
    HWND hwndLabel = GetDlgItem(_hwnd, ROWCONTROLID(iSetting, RC_LABEL));
    if (hwndLabel && GetKeyState(VK_TAB) < 0)
    {
        RECT rcLabel;
        GetWindowRect(hwndLabel, &rcLabel);
        MapWindowPoints(HWND_DESKTOP, _hwnd, (LPPOINT)&rcLabel, 2);
        if (rcControl.bottom - rcLabel.top + 2 * cyMargin <= rc.bottom)
        {
            rcControl.top = min(rcControl.top, rcLabel.top);
        }
    }

    if (rcControl.top < cyMargin)
    {
        _ScrollTo(_yPos + rcControl.top - cyMargin);
    }
    else if (rcControl.bottom > rc.bottom - cyMargin)
    {
        _ScrollTo(_yPos + rcControl.bottom - rc.bottom + cyMargin);
    }
}

void CSettingsForm::_OnVScroll(UINT uCode)
{
    SCROLLINFO si = { 0 };
    si.cbSize = sizeof(si);
    si.fMask  = SIF_ALL;
    GetScrollInfo(_hwnd, SB_VERT, &si);

    int cyLine = _MapY(DY_FIELD + DXY_RELATED);

    switch (uCode)
    {
    case SB_LINEUP:
        _ScrollTo(_yPos - cyLine);
        break;

    case SB_LINEDOWN:
        _ScrollTo(_yPos + cyLine);
        break;

    case SB_PAGEUP:
        _ScrollTo(_yPos - (int)si.nPage);
        break;

    case SB_PAGEDOWN:
        _ScrollTo(_yPos + (int)si.nPage);
        break;

    case SB_THUMBTRACK:
        _ScrollTo(si.nTrackPos);
        break;

    case SB_TOP:
        _ScrollTo(0);
        break;

    case SB_BOTTOM:
        _ScrollTo(si.nMax);
        break;

    default:
        break;
    }
}

void CSettingsForm::_OnCommand(int id, UINT uCode, HWND hwndControl)
{
    if (id == IDC_RESETSETTINGS || id == IDC_APPLYSETTINGS)
    {
        SendMessage(GetParent(_hwnd), WM_COMMAND, MAKEWPARAM(id, uCode), (LPARAM)hwndControl);
        return;
    }
    if (_fLoading || id < IDC_ROWFIRST)
    {
        return;
    }

    int iSetting = (id - IDC_ROWFIRST) / RC_MAX;
    int iControl = (id - IDC_ROWFIRST) % RC_MAX;
    BOOL fFocus = FALSE;
    BOOL fChanged = FALSE;

    // The notification codes of the different controls overlap
    if (iControl != RC_FIELD || _pSettings[iSetting].iType == ST_BOOL)
    {
        fFocus = (uCode == BN_SETFOCUS);
        fChanged = (uCode == BN_CLICKED && iControl == RC_FIELD);
        if (uCode == BN_CLICKED && iControl != RC_FIELD)
        {
            PostMessage(GetParent(_hwnd), SFM_BUTTON, iSetting, iControl == RC_REMOVE);
        }
    }
    else
    {
        switch (_pSettings[iSetting].iType)
        {
        case ST_TEXT:
        case ST_LINES:
            fFocus = (uCode == EN_SETFOCUS);
            fChanged = (uCode == EN_CHANGE);
            break;

        case ST_JSON:
            // This has its own button, instead of Apply
            fFocus = (uCode == EN_SETFOCUS);
            if (uCode == EN_CHANGE)
            {
                EnableWindow(GetDlgItem(_hwnd, ROWCONTROLID(iSetting, RC_REMOVE)),
                             GetWindowTextLength(hwndControl) > 0);
            }
            break;

        case ST_ENUM:
            fFocus = (uCode == CBN_SETFOCUS);
            fChanged = (uCode == CBN_SELCHANGE);
            break;
        }
    }

    if (fFocus)
    {
        _EnsureVisible(iSetting, hwndControl);
    }
    if (fChanged)
    {
        SendMessage(GetParent(_hwnd), SFM_CHANGED, 0, 0);
    }
}

INT_PTR CSettingsForm::v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
        Edge_Attach(hwnd);
        _hwndReset = GetDlgItem(hwnd, IDC_RESETSETTINGS);
        _hwndApply = GetDlgItem(hwnd, IDC_APPLYSETTINGS);
        return FALSE;       // don't take the focus

    case WM_NCDESTROY:
        LocalFree(_prgText);
        _prgText = NULL;
        return TRUE;

    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
        {
            // A field that is read only looks like one
            int id = GetDlgCtrlID((HWND)lParam);
            if (uMsg == WM_CTLCOLORSTATIC && id >= IDC_ROWFIRST && (id - IDC_ROWFIRST) % RC_MAX == RC_FIELD &&
                _pSettings[(id - IDC_ROWFIRST) / RC_MAX].iType != ST_BOOL)
            {
                break;
            }
            SetTextColor((HDC)wParam, g_skin.GetColor(SKC_LISTTEXT));
            SetBkColor((HDC)wParam, g_skin.GetColor(SKC_LIST));
        }
        return (INT_PTR)g_skin.GetBrush(SKC_LIST);

    case WM_SYSCOLORCHANGE:
        _UpdateThemes();
        RedrawWindow(hwnd, NULL, NULL, RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN);
        return TRUE;

    case WM_SIZE:
        _UpdateScrollBar();
        _Layout();
        return TRUE;

    case WM_VSCROLL:
        _OnVScroll(LOWORD(wParam));
        return TRUE;

    case WM_MOUSEWHEEL:
        {
            _iWheelDelta += GET_WHEEL_DELTA_WPARAM(wParam);
            int cLines = _iWheelDelta / WHEEL_DELTA;
            _iWheelDelta %= WHEEL_DELTA;
            _ScrollTo(_yPos - cLines * _MapY(DY_FIELD + DXY_RELATED));
        }
        return TRUE;

    case WM_COMMAND:
        _OnCommand(LOWORD(wParam), HIWORD(wParam), (HWND)lParam);
        return TRUE;

    case WM_NEXTDLGCTL:
        // From the edits with more than one line
        NextTabStop(hwnd, wParam, lParam);
        return TRUE;

    default:
        break;
    }

    return FALSE;
}

//****************************************************************************
//
//  CSettingsPage
//

CSettingsPage::CSettingsPage() : _pmod(NULL), _pSettings(NULL), _cSettings(0), _psvLoaded(NULL),
                                 _pOwnSettings(NULL), _fNewLists(FALSE), _fSaving(FALSE), _hfontBold(NULL),
                                 _hfontSmall(NULL)
{
}

// Replaces the settings with the ones for these values.  n.b. the form still uses the
// old ones, call SetSettings right after this.
//
// returns:
//      FALSE if that can't be done, nothing has changed then
BOOL CSettingsPage::_BuildSettings(const CStoredValues *pstore)
{
    // What a modpack has doesn't matter here, unlike in MODINFO
    CStoredValues storeMore;
    MODSETTING *pSettings = NULL;
    SETTINGVALUE *psv = NULL;
    int cSettings = 0;
    LPWSTR pwzYaml = _pmod->psrc ? ModSource_GetSettings(_pmod->psrc) : NULL;
    BOOL fOK = !pwzYaml || ModSettings_Create(pwzYaml, pstore, &storeMore, &pSettings, &cSettings, &psv);
    LocalFree(pwzYaml);
    if (fOK)
    {
        ModSettings_Free(_pOwnSettings, _cSettings);
        LocalFree(_psvLoaded);
        _pOwnSettings = pSettings;
        _pSettings = pSettings;
        _cSettings = cSettings;
        _psvLoaded = psv;
    }
    return fOK;
}

void CSettingsPage::v_Load()
{
    Windhawk_ReadSettings(_pmod, &_storeSaved);
    _store.CopyFrom(&_storeSaved);
    _fNewLists = FALSE;
    if (!_BuildSettings(&_store))
    {
        // SetMod says so
        ModSettings_Free(_pOwnSettings, _cSettings);
        LocalFree(_psvLoaded);
        _pOwnSettings = NULL;
        _pSettings = NULL;
        _psvLoaded = NULL;
        _cSettings = 0;
    }
}

BOOL CSettingsPage::v_IsCurrent()
{
    CStoredValues store;
    Windhawk_ReadSettings(_pmod, &store);
    return store.IsEqual(&_storeSaved);
}

BOOL CSettingsPage::v_Save(const SETTINGVALUE *psvOld, const SETTINGVALUE *psvNew)
{
    CStoredValues store;
    BOOL fOK = store.CopyFrom(&_store);
    for (int i = 0; i < _cSettings && fOK; i++)
    {
        if (!SettingValue_IsEqual(&_pSettings[i], &psvOld[i], &psvNew[i]))
        {
            fOK = SettingValue_Replace(&_pSettings[i], &psvNew[i], &store);
        }
    }

    const MODINFO *pmod = _pmod;
    fOK = fOK && g_library.SetModStore(g_library.FindMod(pmod), &store, _fNewLists);

    // With new lists the mod has been loaded again, and SetMod was here by now
    if (fOK && _pmod == pmod)
    {
        Windhawk_ReadSettings(pmod, &_storeSaved);
        _store.TakeFrom(&store);
        _fNewLists = FALSE;
    }
    return fOK;
}

// Gives a new element of a list everything that the one at iHeading has, but without the
// values.  A list in there starts out with one element too.
BOOL CSettingsPage::_AddElement(int iHeading, LPCTSTR pszElement, CStoredValues *pstore)
{
    int cchOld = lstrlen(_pSettings[iHeading].pszElement);
    for (int i = iHeading + 1; i < _cSettings && _pSettings[i].iLevel > _pSettings[iHeading].iLevel; i++)
    {
        if (!_pSettings[i].pszKey)
        {
            continue;
        }

        // n.b. "[]" is for lines and counts as 0
        LPCTSTR pszRest = _pSettings[i].pszKey + cchOld;
        BOOL fFirst = TRUE;
        for (LPCTSTR psz = StrChr(pszRest, TEXT('[')); psz; psz = StrChr(psz + 1, TEXT('[')))
        {
            fFirst = fFirst && StrToInt(psz + 1) == 0;
        }
        if (fFirst)
        {
            TCHAR szKey[CCH_SETTINGKEY];
            MODSETTING ss = _pSettings[i];
            SETTINGVALUE sv = { 0 };
            wnsprintf(szKey, ARRAYSIZE(szKey), TEXT("%s%s"), pszElement, pszRest);
            ss.pszKey = szKey;
            if (ss.fNumber)
            {
                StrCpyN(sv.szText, TEXT("0"), ARRAYSIZE(sv.szText));
            }
            if (!SettingValue_Write(&ss, &sv, pstore))
            {
                return FALSE;
            }
        }
    }
    return TRUE;
}

// Adds an empty element behind the one at iHeading, or takes that one out.  Nobody else
// gets to know about it before Apply.
void CSettingsPage::_ChangeList(int iHeading, BOOL fRemove)
{
    SETTINGVALUE *psv;
    if (!SettingValues_Create(_cSettings, _psvLoaded, &psv))
    {
        return;
    }
    _form.GetValues(psv);

    // All of them, also the ones that the user hasn't changed.  An element that has never
    // been saved has no number yet, and the others count on that.
    CStoredValues store;
    BOOL fOK = store.CopyFrom(&_store);
    for (int i = 0; i < _cSettings && fOK; i++)
    {
        fOK = _pSettings[i].fReadOnly || !_pSettings[i].pszKey ||
              SettingValue_Replace(&_pSettings[i], &psv[i], &store);
    }
    LocalFree(psv);

    // The number of the new one, or of the one that takes its place.  That is the last one
    // if there is none after it.
    TCHAR szElement[CCH_SETTINGKEY];
    StrCpyN(szElement, _pSettings[iHeading].pszElement, ARRAYSIZE(szElement));
    LPTSTR pszNumber = StrRChr(szElement, NULL, TEXT('[')) + 1;
    int iElement = StrToInt(pszNumber);
    int cchNumber = ARRAYSIZE(szElement) - (int)(pszNumber - szElement);
    if (fRemove)
    {
        fOK = fOK && store.RemoveElement(szElement);
        wnsprintf(pszNumber, cchNumber, TEXT("%d]"), min(iElement, _pSettings[iHeading].cElements - 2));
    }
    else
    {
        wnsprintf(pszNumber, cchNumber, TEXT("%d]"), iElement + 1);
        fOK = fOK && store.InsertElement(szElement) && _AddElement(iHeading, szElement, &store);
    }

    if (!fOK || !_BuildSettings(&store))
    {
        MessageBeep(MB_ICONWARNING);    // way too many, or no memory
        return;
    }
    _store.TakeFrom(&store);
    _fNewLists = TRUE;
    _form.SetSettings(_pSettings, _cSettings, _psvLoaded, TRUE);
    _Layout();
    _SetChanged(TRUE);

    for (int i = 0; i < _cSettings; i++)
    {
        if (_pSettings[i].pszElement && StrCmp(_pSettings[i].pszElement, szElement) == 0)
        {
            // Somebody who adds one wants to fill it in
            int iField = i + 1;
            while (!fRemove && iField < _cSettings && _pSettings[iField].iType == ST_GROUP)
            {
                iField++;
            }
            if (!fRemove && iField < _cSettings)
            {
                _form.FocusField(iField);
            }
            else
            {
                _form.FocusAddButton(i);
            }
            break;
        }
    }
}

// n.b. this is posted, there may be other settings by now
void CSettingsPage::v_OnButton(int iSetting, BOOL fSecond)
{
    if (iSetting < _cSettings && _pSettings[iSetting].pszElement &&
        (!fSecond || _pSettings[iSetting].cElements > 1))
    {
        _ChangeList(iSetting, fSecond);
    }
}

void CSettingsPage::SetMod(const MODINFO *pmod)
{
    _pmod = pmod;
    v_Load();
    _form.SetEmptyText(pmod->fBadSettings ? IDS_BADSETTINGS : IDS_NOSETTINGS);
    _form.SetSettings(_pSettings, _cSettings, _psvLoaded, FALSE);
    _Layout();
    _SetChanged(FALSE);
}

// Changes that have not been applied only get lost if there are new values
void CSettingsPage::Refresh()
{
    if (_psvLoaded && !_fSaving && !v_IsCurrent())
    {
        SetMod(_pmod);
    }
}

// Tells the user about the first number that isn't one
BOOL CSettingsPage::_CheckValues(const SETTINGVALUE *psv)
{
    for (int i = 0; i < _cSettings; i++)
    {
        // What has been there before is none of our business
        if (!SettingValue_IsEqual(&_pSettings[i], &_psvLoaded[i], &psv[i]) &&
            !SettingValue_IsValid(&_pSettings[i], &psv[i]))
        {
            ShowMessage(_hwnd, IDS_NOTANUMBER, _pSettings[i].pszName);
            _form.FocusField(i);
            return FALSE;
        }
    }
    return TRUE;
}

void CSettingsPage::_Apply()
{
    SETTINGVALUE *psv;
    if (_psvLoaded && SettingValues_Create(_cSettings, _psvLoaded, &psv))
    {
        _form.GetValues(psv);
        if (!_CheckValues(psv))
        {
            LocalFree(psv);
            return;
        }

        // n.b. the mod can be loaded again in there, and SetMod throws away _psvLoaded
        const MODINFO *pmod = _pmod;
        SETTINGVALUE *psvOld;
        if (SettingValues_Create(_cSettings, _psvLoaded, &psvOld))
        {
            _fSaving = TRUE;
            BOOL fSaved = v_Save(psvOld, psv);
            _fSaving = FALSE;
            if (fSaved && _pmod == pmod)
            {
                LocalFree(_psvLoaded);
                _psvLoaded = psv;
                psv = NULL;
                _SetChanged(FALSE);
            }
            LocalFree(psvOld);
        }

        // If it didn't work, the form keeps what the user has typed
        LocalFree(psv);
    }
}

void CSettingsPage::_SetChanged(BOOL fChanged)
{
    HWND hwndReset = _form.GetResetButton();
    HWND hwndApply = _form.GetApplyButton();

    // Disabling the button that was just clicked would leave us without focus
    if (!fChanged && (GetFocus() == hwndReset || GetFocus() == hwndApply))
    {
        HWND hwndFirst = GetNextDlgTabItem(_form.GetWindow(), NULL, FALSE);
        if (hwndFirst)
        {
            SetFocus(hwndFirst);
        }
    }

    EnableWindow(hwndReset, fChanged);
    EnableWindow(hwndApply, fChanged);
}

void CSettingsPage::_Layout()
{
    RECT rc;
    GetClientRect(_hwnd, &rc);
    HWND hwndForm = _form.GetWindow();
    const HWND rghwndButtons[] = { _form.GetResetButton(), _form.GetApplyButton() };

    BOOL fBelow = (_cSettings > 0 && rc.right < _MapX(DX_NARROWMAX) && rc.bottom >= _MapY(DY_NARROWMIN));
    HWND hwndParent = fBelow ? _hwnd : hwndForm;
    BOOL fChanged = (GetParent(rghwndButtons[0]) != hwndParent);
    int cxButton = _MapX(DX_BUTTON);
    int cyButton = _MapY(DY_BUTTON);
    int yButton = rc.bottom - cyButton;
    int x = rc.right;
    for (int i = ARRAYSIZE(rghwndButtons) - 1; i >= 0; i--)
    {
        if (fChanged)
        {
            SetParent(rghwndButtons[i], hwndParent);
        }
        if (fBelow)
        {
            x -= cxButton;
            MoveWindow(rghwndButtons[i], x, yButton, cxButton, cyButton, TRUE);
            x -= _MapX(DXY_RELATED);
        }
    }
    MoveWindow(hwndForm, 0, 0, rc.right, max(fBelow ? yButton - _MapY(DXY_RELATED) : rc.bottom, 0), TRUE);

    if (fChanged)
    {
        // The last ones in the tab order are still the last ones
        for (int i = 0; i < ARRAYSIZE(rghwndButtons); i++)
        {
            SetWindowPos(rghwndButtons[i], HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }

        // n.b. it doesn't get one if it has the same size as before
        SendMessage(hwndForm, WM_SIZE, 0, 0);
    }
}

// Other versions of the font that the dialog came up with
void CSettingsPage::_CreateFonts()
{
    LOGFONT lf;
    if (GetObject(GetWindowFont(_hwnd), sizeof(lf), &lf))
    {
        LOGFONT lfSmall = lf;
        lfSmall.lfHeight = MulDiv(lf.lfHeight, 10, 11);
        _hfontSmall = CreateFontIndirect(&lfSmall);
        lf.lfWeight = FW_BOLD;
        _hfontBold = CreateFontIndirect(&lf);
    }
}

INT_PTR CSettingsPage::v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
        EnableThemeDialogTexture(hwnd, ETDT_ENABLETAB);
        _CreateFonts();
        if (_form.Create(hwnd, IDD_SETTINGSFORM))
        {
            _form.SetFonts(_hfontBold, _hfontSmall);
            ShowWindow(_form.GetWindow(), SW_SHOW);
        }
        return FALSE;       // don't take the focus

    case WM_DESTROY:
        if (_hfontBold)
        {
            DeleteFont(_hfontBold);
            _hfontBold = NULL;
        }
        if (_hfontSmall)
        {
            DeleteFont(_hfontSmall);
            _hfontSmall = NULL;
        }
        LocalFree(_psvLoaded);
        _psvLoaded = NULL;
        return TRUE;

    case WM_NCDESTROY:
        // n.b. the form needs them until its controls are gone
        ModSettings_Free(_pOwnSettings, _cSettings);
        _pOwnSettings = NULL;
        return TRUE;

    case WM_SIZE:
        _Layout();
        return TRUE;

    case SFM_CHANGED:
        _SetChanged(TRUE);
        return TRUE;

    case SFM_BUTTON:
        v_OnButton((int)wParam, (BOOL)lParam);
        return TRUE;

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDC_RESETSETTINGS:
            SetMod(_pmod);
            break;

        case IDC_APPLYSETTINGS:
            _Apply();
            break;
        }
        return TRUE;

    default:
        break;
    }

    return FALSE;
}
