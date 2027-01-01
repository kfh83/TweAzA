#include "precomp.h"
#include "options.h"
#include "cwndproc.h"
#include "editor.h"
#include "license.h"
#include "resource.h"
#include "skin.h"
#include "skindlg.h"
#include "startup.h"
#include "toolprev.h"
#include "tray.h"
#include "util.h"
#include "windhawk.h"

// The delay in milliseconds.  Windhawk saves it without the time that it always
// waits, and doesn't let anybody go below the first limit.
#define DELAY_ALWAYS        1000
#define DELAY_DEFAULT       2000
#define MIN_DELAY           1400
#define MAX_DELAY           600000
#define DELAY_STEP          100

#define CCH_MAXNAMES        30000

//
// NO Localize: the languages that Windhawk has a translation for.  The number
// is the one that its setup program uses for it.
//
static const struct
{
    LPCWSTR pwzName;
    WORD    wLanguage;
} c_rgLanguages[] =
{
    { L"en",    1033 }, { L"ar",    1025 }, { L"cs",    1029 }, { L"da",    1030 },
    { L"de",    1031 }, { L"el",    1032 }, { L"es",    3082 }, { L"fr",    1036 },
    { L"hi",    1081 }, { L"hr",    1050 }, { L"hu",    1038 }, { L"id",    1057 },
    { L"it",    1040 }, { L"ja",    1041 }, { L"ko",    1042 }, { L"nl",    1043 },
    { L"pl",    1045 }, { L"pt-BR", 1046 }, { L"ro",    1048 }, { L"ru",    1049 },
    { L"sv",    1053 }, { L"ta",    1097 }, { L"th",    1054 }, { L"tr",    1055 },
    { L"uk",    1058 }, { L"vi",    1066 }, { L"zh-CN", 2052 }, { L"zh-TW", 1028 },
};

//---------------------------------------------------------------------------
// Controls, and the option that each of them is for
//---------------------------------------------------------------------------
enum
{
    OT_CHECK = 0,
    OT_CHECKNOT,                    // Windhawk saves the opposite
    OT_LANGUAGE,                    // drop-down lists
    OT_LOGGING,
    OT_DELAY,
    OT_NAMES,

    // These are our own ones, not options of Windhawk
    OT_TRAY,
    OT_STARTUP,
    OT_EDITOR,                      // the program for Edit
    OT_USERCHECK,
    OT_USERCHECKNOT,                // we save the opposite
    OT_STARTVIEW,                   // drop-down list
    OT_SKIN,                        // list view
    OT_FIRSTOWN = OT_TRAY
};

// What has to be done to make a change work
enum
{
    OA_NOTHING = 0,
    OA_TELL,                        // tell Windhawk's tray program about it
    OA_RESTART
};

typedef struct tagOPTIONCONTROL
{
    UINT    idd;                    // page that it is on
    UINT    id;
    int     iType;                  // OT_*
    int     iGroup;                 // WHO_*
    LPCTSTR pszName;
    int     iAction;                // OA_*
    LPCTSTR pszTask;                // scheduled task that is on if the option is 0
} OPTIONCONTROL;

static const OPTIONCONTROL c_rgControls[] =
{
    { IDD_OPT_GENERAL,  IDC_OPT_LANGUAGE,       OT_LANGUAGE,    WHO_APP,    TEXT("Language"),                       OA_TELL },
    { IDD_OPT_GENERAL,  IDC_OPT_UPDATES,        OT_CHECKNOT,    WHO_APP,    TEXT("DisableUpdateCheck"),             OA_TELL,
                                                                            TEXT("WindhawkUpdateTask") },
    { IDD_OPT_GENERAL,  IDC_OPT_APPUPDATES,     OT_USERCHECKNOT, 0,         SZ_OPTNOAPPUPDATES },
    { IDD_OPT_GENERAL,  IDC_OPT_DEVMODE,        OT_CHECKNOT,    WHO_APP,    TEXT("DevModeOptOut"),                  OA_NOTHING },
    { IDD_OPT_GENERAL,  IDC_OPT_TRAY,           OT_TRAY },
    { IDD_OPT_GENERAL,  IDC_OPT_STARTUP,        OT_STARTUP },
    { IDD_OPT_GENERAL,  IDC_OPT_ALERTS,         OT_USERCHECKNOT, 0,         SZ_OPTHIDEALERTS },
    { IDD_OPT_GENERAL,  IDC_OPT_EDITOR,         OT_EDITOR },
    { IDD_OPT_LOOK,     IDC_OPT_STARTVIEW,      OT_STARTVIEW,   0,          SZ_OPTSTARTVIEW },
    { IDD_OPT_LOOK,     IDC_OPT_SKIN,           OT_SKIN },
    { IDD_OPT_LOOK,     IDC_OPT_COMPACT,        OT_USERCHECK,   0,          SZ_OPTCOMPACT },
    { IDD_OPT_LOOK,     IDC_OPT_MENU,           OT_USERCHECKNOT, 0,         SZ_OPTHIDEMENU },
    { IDD_OPT_LOOK,     IDC_OPT_HIDEAD,         OT_USERCHECK,   0,          SZ_OPTHIDEAD },
    { IDD_OPT_ADVANCED, IDC_OPT_HIDETRAY,       OT_CHECK,       WHO_APP,    TEXT("HideTrayIcon"),                   OA_TELL },
    { IDD_OPT_ADVANCED, IDC_OPT_COMPILE,        OT_CHECK,       WHO_APP,    TEXT("AlwaysCompileModsLocally"),       OA_NOTHING },
    { IDD_OPT_ADVANCED, IDC_OPT_ELEVATION,      OT_CHECK,       WHO_APP,    TEXT("DisableRunUIScheduledTask"),      OA_NOTHING,
                                                                            TEXT("WindhawkRunUITask") },
    { IDD_OPT_ADVANCED, IDC_OPT_TOOLKIT,        OT_CHECK,       WHO_APP,    TEXT("DontAutoShowToolkit"),            OA_TELL },
    { IDD_OPT_ADVANCED, IDC_OPT_DELAY,          OT_DELAY,       WHO_APP,    TEXT("ModTasksDialogDelay"),            OA_TELL },
    { IDD_OPT_ENGINE,   IDC_OPT_APPLOGGING,     OT_LOGGING,     WHO_APP,    TEXT("LoggingVerbosity"),               OA_RESTART },
    { IDD_OPT_ENGINE,   IDC_OPT_ENGINELOGGING,  OT_LOGGING,     WHO_ENGINE, TEXT("LoggingVerbosity"),               OA_RESTART },
    { IDD_OPT_ENGINE,   IDC_OPT_EXCLUDE,        OT_NAMES,       WHO_ENGINE, TEXT("Exclude"),                        OA_RESTART },
    { IDD_OPT_ENGINE,   IDC_OPT_CRITICAL,       OT_CHECKNOT,    WHO_ENGINE, TEXT("InjectIntoCriticalProcesses"),    OA_RESTART },
    { IDD_OPT_ENGINE,   IDC_OPT_INCOMPATIBLE,   OT_CHECKNOT,    WHO_ENGINE, TEXT("InjectIntoIncompatiblePrograms"), OA_RESTART },
    { IDD_OPT_ENGINE,   IDC_OPT_GAMES,          OT_CHECKNOT,    WHO_ENGINE, TEXT("InjectIntoGames"),                OA_RESTART },
    { IDD_OPT_ENGINE,   IDC_OPT_INCLUDE,        OT_NAMES,       WHO_ENGINE, TEXT("Include"),                        OA_RESTART },
};

static const COLUMNDEF c_rgcdSkins[] =
{
    { IDS_COL_TITLE,        195,    LVCFMT_LEFT },
    { IDS_COL_AUTHOR,       135,    LVCFMT_LEFT },
};

//****************************************************************************
//
//  COptionsPage
//

class COptionsPage : public CImpDlgProc
{
public:
    COptionsPage(UINT idd);

protected:
    // *** CImpDlgProc override ***
    INT_PTR v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _OnInitDialog();
    void _InitLanguages(HWND hwndCombo);
    void _SelectLanguage(HWND hwndCombo, int iLanguage);
    void _InitControl(const OPTIONCONTROL *poc);
    int _ReadOption(const OPTIONCONTROL *poc);
    int _GetValue(const OPTIONCONTROL *poc);
    LONG _WriteOption(const OPTIONCONTROL *poc, int iValue);
    BOOL _Save();
    void _UpdateInclude();
    void _BrowseEditor();
    void _InitLook();
    void _AddSkins(int iFolder);
    void _FillSkins();
    void _RefreshSkins();
    void _OnSkinNotify(LPNMHDR pnmh);
    void _UpdatePreview();
    void _UpdateLicense();
    void _OpenSkins();
    static LRESULT CALLBACK s_SheetProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
                                        UINT_PTR uId, DWORD_PTR dwRef);

    UINT        _idd;
    BOOL        _fLoading;          // ignore change notifications
    CToolbarPreview _preview;       // only for IDD_OPT_LOOK
    TCHAR       _szSkin[CCH_MAXSKIN];   // ditto, the one in the preview

    // What the controls have started out with, to find out what has changed.
    // Some of the others don't use this, see _GetValue.
    int         _rgiLoaded[ARRAYSIZE(c_rgControls)];
};

COptionsPage::COptionsPage(UINT idd) : _idd(idd), _fLoading(TRUE)
{
    ZeroMemory(_rgiLoaded, sizeof(_rgiLoaded));
    _szSkin[0] = TEXT('\0');
}

// Every language has its own name for itself
void COptionsPage::_InitLanguages(HWND hwndCombo)
{
    for (int i = 0; i < ARRAYSIZE(c_rgLanguages); i++)
    {
        WCHAR wzName[80];
        if (GetLocaleInfoEx(c_rgLanguages[i].pwzName, LOCALE_SNATIVEDISPLAYNAME, wzName, ARRAYSIZE(wzName)))
        {
            // n.b. the list is sorted
            int iItem = (int)SendMessageW(hwndCombo, CB_ADDSTRING, 0, (LPARAM)wzName);
            ComboBox_SetItemData(hwndCombo, iItem, i);
        }
    }
}

void COptionsPage::_SelectLanguage(HWND hwndCombo, int iLanguage)
{
    for (int i = 0; i < ComboBox_GetCount(hwndCombo); i++)
    {
        if (ComboBox_GetItemData(hwndCombo, i) == iLanguage)
        {
            ComboBox_SetCurSel(hwndCombo, i);
        }
    }
}

// Things that are not about the current value
void COptionsPage::_InitControl(const OPTIONCONTROL *poc)
{
    HWND hwndControl = GetDlgItem(_hwnd, poc->id);
    switch (poc->iType)
    {
    case OT_LANGUAGE:
        _InitLanguages(hwndControl);
        break;

    case OT_LOGGING:
        {
            const UINT rgids[] = { IDS_LOG_NONE, IDS_LOG_ERROR, IDS_LOG_VERBOSE };
            for (int i = 0; i < ARRAYSIZE(rgids); i++)
            {
                TCHAR szText[40];
                LoadString(g_hinst, rgids[i], szText, ARRAYSIZE(szText));
                ComboBox_AddString(hwndControl, szText);
            }
        }
        break;

    case OT_STARTVIEW:
        {
            // WARNING!  Must be in the same order as the VIEW_* values
            const UINT rgids[] = { IDS_NEWS, IDS_MYWINDHAWK, IDS_SEARCH, IDS_QUEUE };
            for (int i = 0; i < ARRAYSIZE(rgids); i++)
            {
                TCHAR szText[40];
                LoadString(g_hinst, rgids[i], szText, ARRAYSIZE(szText));
                ComboBox_AddString(hwndControl, szText);
            }
        }
        break;

    case OT_DELAY:
        {
            HWND hwndSpin = GetDlgItem(_hwnd, IDC_OPT_DELAYSPIN);
            UDACCEL uda = { 0, DELAY_STEP };
            SendMessage(hwndSpin, UDM_SETACCEL, 1, (LPARAM)&uda);
            SendMessage(hwndSpin, UDM_SETRANGE32, MIN_DELAY, MAX_DELAY);
            Edit_LimitText(hwndControl, 6);
        }
        break;

    case OT_NAMES:
        Edit_LimitText(hwndControl, CCH_MAXNAMES);
        break;

    case OT_EDITOR:
        Edit_LimitText(hwndControl, CCH_MAXEDITOR - 1);
        break;

    case OT_SKIN:
        ListView_SetExtendedListViewStyle(hwndControl, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER |
                                                       LVS_EX_LABELTIP);
        ListView_AddColumns(hwndControl, c_rgcdSkins, ARRAYSIZE(c_rgcdSkins));
        break;

    default:
        break;
    }

    // Without Windhawk there are only our own options.  Windhawk doesn't show the
    // one for UAC either if it isn't there, it depends on the kind of setup.
    int iUnused;
    if (poc->iType < OT_FIRSTOWN &&
        (Windhawk_GetStatus() == WHS_NOTINSTALLED ||
         (poc->id == IDC_OPT_ELEVATION && !Windhawk_ReadOption(poc->iGroup, poc->pszName, &iUnused))))
    {
        EnableWindow(hwndControl, FALSE);
    }
}

// Sets the control to what Windhawk has now
//
// returns:
//      the same as _GetValue
int COptionsPage::_ReadOption(const OPTIONCONTROL *poc)
{
    HWND hwndControl = GetDlgItem(_hwnd, poc->id);
    int iValue = (poc->iType == OT_DELAY) ? DELAY_DEFAULT : 0;

    // n.b. this doesn't change the value if there isn't one
    if (poc->iType == OT_TRAY)
    {
        iValue = Tray_IsEnabled();
    }
    else if (poc->iType == OT_STARTUP)
    {
        iValue = Startup_IsEnabled();
    }
    else if (poc->iType == OT_USERCHECK || poc->iType == OT_USERCHECKNOT || poc->iType == OT_STARTVIEW)
    {
        iValue = UserOption_Read(poc->pszName, 0);
    }
    else if (poc->iType < OT_FIRSTOWN && poc->iType != OT_LANGUAGE && poc->iType != OT_NAMES)
    {
        Windhawk_ReadOption(poc->iGroup, poc->pszName, &iValue);
    }

    switch (poc->iType)
    {
    case OT_CHECK:
    case OT_CHECKNOT:
    case OT_TRAY:
    case OT_STARTUP:
    case OT_USERCHECK:
    case OT_USERCHECKNOT:
        iValue = ((iValue != 0) != (poc->iType == OT_CHECKNOT || poc->iType == OT_USERCHECKNOT));
        Button_SetCheck(hwndControl, iValue ? BST_CHECKED : BST_UNCHECKED);
        break;

    case OT_LANGUAGE:
        {
            // If it is one that we don't know, nothing is selected
            LPTSTR psz = Windhawk_ReadOptionNames(poc->iGroup, poc->pszName);
            iValue = psz ? CB_ERR : 0;
            for (int i = 0; i < ARRAYSIZE(c_rgLanguages) && psz; i++)
            {
                if (StrCmpIW(psz, c_rgLanguages[i].pwzName) == 0)
                {
                    iValue = i;
                }
            }
            LocalFree(psz);
            _SelectLanguage(hwndControl, iValue);
        }
        break;

    case OT_LOGGING:
    case OT_STARTVIEW:
        iValue = min(max(iValue, 0), ComboBox_GetCount(hwndControl) - 1);
        ComboBox_SetCurSel(hwndControl, iValue);
        break;

    case OT_DELAY:
        iValue += DELAY_ALWAYS;
        SetDlgItemInt(_hwnd, poc->id, iValue, FALSE);
        break;

    case OT_NAMES:
        {
            LPTSTR psz = Windhawk_ReadOptionNames(poc->iGroup, poc->pszName);
            SetWindowText(hwndControl, psz);
            LocalFree(psz);
            Edit_SetModify(hwndControl, FALSE);
        }
        break;

    case OT_EDITOR:
        {
            TCHAR szCommand[CCH_MAXEDITOR];
            Editor_GetCommand(szCommand, ARRAYSIZE(szCommand));
            SetWindowText(hwndControl, szCommand);
            Edit_SetModify(hwndControl, FALSE);
        }
        break;

    case OT_SKIN:
        Skin_GetName(_szSkin, ARRAYSIZE(_szSkin));
        _FillSkins();
        break;

    default:
        ASSERT(FALSE);
        break;
    }
    return iValue;
}

void COptionsPage::_OnInitDialog()
{
    for (int i = 0; i < ARRAYSIZE(c_rgControls); i++)
    {
        if (c_rgControls[i].idd == _idd)
        {
            _InitControl(&c_rgControls[i]);
            _rgiLoaded[i] = _ReadOption(&c_rgControls[i]);
        }
    }

    _UpdateInclude();
    if (_idd == IDD_OPT_LOOK)
    {
        _InitLook();
    }
    _fLoading = FALSE;
}

// What the user sees, which is not always what Windhawk saves
int COptionsPage::_GetValue(const OPTIONCONTROL *poc)
{
    HWND hwndControl = GetDlgItem(_hwnd, poc->id);
    switch (poc->iType)
    {
    case OT_CHECK:
    case OT_CHECKNOT:
    case OT_TRAY:
    case OT_STARTUP:
    case OT_USERCHECK:
    case OT_USERCHECKNOT:
        return Button_GetCheck(hwndControl) == BST_CHECKED;

    case OT_LANGUAGE:
        {
            int iItem = ComboBox_GetCurSel(hwndControl);
            return (iItem >= 0) ? (int)ComboBox_GetItemData(hwndControl, iItem) : CB_ERR;
        }

    case OT_LOGGING:
    case OT_STARTVIEW:
        return ComboBox_GetCurSel(hwndControl);

    case OT_DELAY:
        return (int)GetDlgItemInt(_hwnd, poc->id, NULL, FALSE);

    case OT_NAMES:
    case OT_EDITOR:
        return Edit_GetModify(hwndControl);

    case OT_SKIN:
        {
            // n.b. the index is not good enough, there may be new folders
            TCHAR szSaved[CCH_MAXSKIN];
            Skin_GetName(szSaved, ARRAYSIZE(szSaved));
            return StrCmpI(_szSkin, szSaved) != 0;
        }

    default:
        return 0;
    }
}

// returns:
//      an error code.  ERROR_CANCELLED if the user already knows what is wrong.
LONG COptionsPage::_WriteOption(const OPTIONCONTROL *poc, int iValue)
{
    switch (poc->iType)
    {
    case OT_EDITOR:
        {
            TCHAR szCommand[CCH_MAXEDITOR];
            GetDlgItemText(_hwnd, poc->id, szCommand, ARRAYSIZE(szCommand));
            StrTrim(szCommand, TEXT(" \t"));
            LONG lRet = Editor_SetCommand(szCommand);
            if (lRet == ERROR_FILE_NOT_FOUND)
            {
                ShowMessage(_hwnd, IDS_OPT_BADEDITOR, szCommand);
                SetFocus(GetDlgItem(_hwnd, poc->id));
                lRet = ERROR_CANCELLED;
            }
            return lRet;
        }

    case OT_TRAY:
        return Tray_Enable(iValue);

    case OT_STARTUP:
        return Startup_Enable(iValue);

    case OT_USERCHECK:
    case OT_STARTVIEW:
        return UserOption_Write(poc->pszName, iValue);

    case OT_USERCHECKNOT:
        return UserOption_Write(poc->pszName, !iValue);

    case OT_SKIN:
        return Skin_SetName(_szSkin);

    case OT_LANGUAGE:
        {
            LONG lRet = Windhawk_WriteOptionNames(poc->iGroup, poc->pszName, c_rgLanguages[iValue].pwzName);
            if (lRet == ERROR_SUCCESS)
            {
                Windhawk_SetSetupLanguage(c_rgLanguages[iValue].wLanguage);
            }
            return lRet;
        }

    case OT_NAMES:
        {
            HWND hwndControl = GetDlgItem(_hwnd, poc->id);
            LONG lRet = ERROR_OUTOFMEMORY;
            int cch = GetWindowTextLength(hwndControl) + 1;
            LPTSTR psz = (LPTSTR)LocalAlloc(LPTR, cch * sizeof(TCHAR));
            if (psz)
            {
                GetWindowText(hwndControl, psz, cch);
                lRet = Windhawk_WriteOptionNames(poc->iGroup, poc->pszName, psz);
                LocalFree(psz);
            }
            return lRet;
        }

    case OT_CHECKNOT:
        iValue = !iValue;
        break;

    case OT_DELAY:
        iValue -= DELAY_ALWAYS;
        break;

    default:
        break;
    }

    LONG lRet = Windhawk_WriteOption(poc->iGroup, poc->pszName, iValue);
    if (lRet == ERROR_SUCCESS && poc->pszTask && !Windhawk_EnableTask(poc->pszTask, iValue == 0))
    {
        // The option is saved, so there is nothing to undo
        ShowMessage(_hwnd, IDS_OPT_NOTASK, poc->pszTask);
    }
    return lRet;
}

// Saves what is different.  Another program may have changed the rest in the
// meantime.
//
// returns:
//      FALSE if that doesn't work, the user already knows about it then
BOOL COptionsPage::_Save()
{
    int iAction = OA_NOTHING;
    LONG lRet = ERROR_SUCCESS;
    for (int i = 0; i < ARRAYSIZE(c_rgControls) && lRet == ERROR_SUCCESS; i++)
    {
        const OPTIONCONTROL *poc = &c_rgControls[i];
        int iValue = (poc->idd == _idd) ? _GetValue(poc) : 0;
        if (poc->idd != _idd || iValue == _rgiLoaded[i])
        {
            continue;
        }
        if (poc->iType == OT_DELAY)
        {
            // The arrows stop at the limits, but anything can be typed
            iValue = min(max(iValue, MIN_DELAY), MAX_DELAY);
        }

        lRet = _WriteOption(poc, iValue);
        if (lRet == ERROR_SUCCESS)
        {
            iAction = max(iAction, poc->iAction);

            // This also shows what has been left out of the lists
            _fLoading = TRUE;
            _rgiLoaded[i] = _ReadOption(poc);
            _fLoading = FALSE;
        }
    }

    if (iAction != OA_NOTHING)
    {
        Windhawk_ApplyOptions(iAction == OA_RESTART);
    }
    if (lRet != ERROR_SUCCESS && lRet != ERROR_CANCELLED)
    {
        ShowSaveError(_hwnd, lRet);
    }
    return lRet == ERROR_SUCCESS;
}

void COptionsPage::_BrowseEditor()
{
    // n.b. there are nulls in this one
    TCHAR szFilter[128];
    TCHAR szPath[MAX_PATH];
    ZeroMemory(szFilter, sizeof(szFilter));
    LoadString(g_hinst, IDS_PROGRAMFILTER, szFilter, ARRAYSIZE(szFilter) - 1);
    szPath[0] = TEXT('\0');

    OPENFILENAME ofn = { sizeof(ofn) };
    ofn.hwndOwner   = GetParent(_hwnd);
    ofn.lpstrFilter = szFilter;
    ofn.lpstrFile   = szPath;
    ofn.nMaxFile    = ARRAYSIZE(szPath);
    ofn.Flags       = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (GetOpenFileName(&ofn))
    {
        HWND hwndEdit = GetDlgItem(_hwnd, IDC_OPT_EDITOR);
        SetWindowText(hwndEdit, szPath);
        Edit_SetModify(hwndEdit, TRUE);
    }
}

//****************************************************************************
//
//  Skins
//

void COptionsPage::_InitLook()
{
    // Failure is nonfatal, there is just no preview then
    _preview.Create(GetDlgItem(_hwnd, IDC_OPT_PREVIEW), GetDlgItem(_hwnd, IDC_OPT_ARTPREVIEW));
    _UpdatePreview();
    _UpdateLicense();
    SetWindowSubclass(GetParent(_hwnd), s_SheetProc, 0, (DWORD_PTR)this);
}

// The page itself doesn't hear about it when the user comes back from another
// program, only the dialog around it does
LRESULT CALLBACK COptionsPage::s_SheetProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
                                           UINT_PTR, DWORD_PTR dwRef)
{
    if (uMsg == WM_ACTIVATEAPP && wParam)
    {
        ((COptionsPage *)dwRef)->_RefreshSkins();
    }
    return DefSubclassProc(hwnd, uMsg, wParam, lParam);
}

// iFolder is one of the SKF_* values.  Skips the ones that are in the list already, and the
// default one always is.
void COptionsPage::_AddSkins(int iFolder)
{
    TCHAR szPath[MAX_PATH];
    WIN32_FIND_DATA fd = { 0 };
    HANDLE hfind = (Skin_GetFolder(iFolder, szPath) && PathAppend(szPath, TEXT("*"))) ?
                   FindFirstFile(szPath, &fd) : INVALID_HANDLE_VALUE;
    if (hfind == INVALID_HANDLE_VALUE)
    {
        return;
    }

    HWND hwndList = GetDlgItem(_hwnd, IDC_OPT_SKIN);
    do
    {
        // n.b. this starts behind the first item, which doesn't have the name of its folder
        LVFINDINFO lvfi = { 0 };
        lvfi.flags = LVFI_STRING;
        lvfi.psz   = fd.cFileName;
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != TEXT('.') &&
            StrCmpI(fd.cFileName, SZ_DEFAULTSKIN) != 0 && lstrlen(fd.cFileName) < CCH_MAXSKIN &&
            ListView_FindItem(hwndList, 0, &lvfi) < 0)
        {
            TCHAR szAuthor[80];
            Skin_GetAuthor(fd.cFileName, szAuthor, ARRAYSIZE(szAuthor));
            const LPCTSTR rgpsz[] = { fd.cFileName, szAuthor };
            ListView_AddRow(hwndList, ListView_GetItemCount(hwndList), 0, 0, rgpsz, ARRAYSIZE(rgpsz));
        }
    }
    while (FindNextFile(hfind, &fd));
    FindClose(hfind);
}

// The default one comes first, and is selected if there is no such skin as _szSkin
void COptionsPage::_FillSkins()
{
    HWND hwndList = GetDlgItem(_hwnd, IDC_OPT_SKIN);
    TCHAR szText[80];
    TCHAR szAuthor[80];
    LoadString(g_hinst, IDS_DEFAULTSKIN, szText, ARRAYSIZE(szText));
    Skin_GetAuthor(TEXT(""), szAuthor, ARRAYSIZE(szAuthor));

    SetWindowRedraw(hwndList, FALSE);
    ListView_DeleteAllItems(hwndList);
    const LPCTSTR rgpszDefault[] = { szText, szAuthor };
    ListView_AddRow(hwndList, 0, 0, 0, rgpszDefault, ARRAYSIZE(rgpszDefault));

    for (int i = 0; i < SKF_MAX; i++)
    {
        _AddSkins(i);
    }

    LVFINDINFO lvfi = { 0 };
    lvfi.flags = LVFI_STRING;
    lvfi.psz   = _szSkin;
    int iSelected = _szSkin[0] ? ListView_FindItem(hwndList, 0, &lvfi) : -1;
    if (iSelected < 0)
    {
        iSelected = 0;
        _szSkin[0] = TEXT('\0');
    }
    ListView_SetItemState(hwndList, iSelected, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    ListView_EnsureVisible(hwndList, iSelected, FALSE);
    SetWindowRedraw(hwndList, TRUE);
    InvalidateRect(hwndList, NULL, TRUE);
}

// Somebody may have added one in the meantime, or changed the icons
void COptionsPage::_RefreshSkins()
{
    TCHAR szOld[CCH_MAXSKIN];
    StrCpyN(szOld, _szSkin, ARRAYSIZE(szOld));
    _fLoading = TRUE;
    _FillSkins();
    _fLoading = FALSE;
    _UpdatePreview();
    _UpdateLicense();
    if (StrCmpI(szOld, _szSkin) != 0)
    {
        PropSheet_Changed(GetParent(_hwnd), _hwnd);
    }
}

void COptionsPage::_OnSkinNotify(LPNMHDR pnmh)
{
    switch (pnmh->code)
    {
    case LVN_ITEMCHANGED:
        {
            LPNMLISTVIEW pnmlv = (LPNMLISTVIEW)pnmh;
            if ((pnmlv->uNewState & ~pnmlv->uOldState) & LVIS_SELECTED)
            {
                _szSkin[0] = TEXT('\0');
                if (pnmlv->iItem > 0)
                {
                    ListView_GetItemText(pnmh->hwndFrom, pnmlv->iItem, 0, _szSkin, ARRAYSIZE(_szSkin));
                }
                _UpdatePreview();
                _UpdateLicense();
                PropSheet_Changed(GetParent(_hwnd), _hwnd);
            }
        }
        break;

    case NM_CLICK:
    case NM_RCLICK:
        if (((LPNMITEMACTIVATE)pnmh)->iItem < 0)
        {
            // The empty space takes the selection away, but there is always a skin
            _RefreshSkins();
        }
        break;

    default:
        break;
    }
}

void COptionsPage::_UpdatePreview()
{
    _preview.Update(_szSkin, IsDlgButtonChecked(_hwnd, IDC_OPT_COMPACT));
}

// Not every skin has one
void COptionsPage::_UpdateLicense()
{
    TCHAR szPath[MAX_PATH];
    HWND hwndButton = GetDlgItem(_hwnd, IDC_OPT_SKINLICENSE);
    BOOL fEnable = Skin_GetLicenseFile(_szSkin, 0, szPath);

    // A disabled window can't have the focus, and won't give it back either
    if (!fEnable && GetFocus() == hwndButton)
    {
        SetFocus(GetDlgItem(_hwnd, IDC_OPT_SKIN));
    }
    EnableWindow(hwndButton, fEnable);
}

// Shows where the selected skin is.  The default one is there for making other ones out of it.
void COptionsPage::_OpenSkins()
{
    TCHAR szPath[MAX_PATH];
    HRESULT hr = E_FAIL;
    LPITEMIDLIST pidl = Skin_FindFolder(_szSkin, szPath) ? ILCreateFromPath(szPath) : NULL;
    if (pidl)
    {
        hr = SHOpenFolderAndSelectItems(pidl, 0, NULL, 0);
        ILFree(pidl);
    }
    if (FAILED(hr) && Skin_GetFolder(SKF_USER, szPath))
    {
        ShellExecute(GetParent(_hwnd), TEXT("open"), szPath, NULL, NULL, SW_SHOWNORMAL);
    }
}

// The inclusion list is only about exceptions from what is excluded
void COptionsPage::_UpdateInclude()
{
    if (_idd == IDD_OPT_ENGINE && IsWindowEnabled(GetDlgItem(_hwnd, IDC_OPT_EXCLUDE)))
    {
        BOOL fExcludes = GetWindowTextLength(GetDlgItem(_hwnd, IDC_OPT_EXCLUDE)) > 0 ||
                         IsDlgButtonChecked(_hwnd, IDC_OPT_CRITICAL) ||
                         IsDlgButtonChecked(_hwnd, IDC_OPT_INCOMPATIBLE) ||
                         IsDlgButtonChecked(_hwnd, IDC_OPT_GAMES);
        EnableWindow(GetDlgItem(_hwnd, IDC_OPT_INCLUDELABEL), fExcludes);
        EnableWindow(GetDlgItem(_hwnd, IDC_OPT_INCLUDE), fExcludes);
    }
}

INT_PTR COptionsPage::v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
        _OnInitDialog();
        return TRUE;

    case WM_COMMAND:
        if (LOWORD(wParam) == IDC_OPT_BROWSEEDITOR)
        {
            _BrowseEditor();
            return TRUE;
        }
        if (LOWORD(wParam) == IDC_OPT_OPENSKINS)
        {
            _OpenSkins();
            return TRUE;
        }
        if (LOWORD(wParam) == IDC_OPT_SKINLICENSE)
        {
            License_Show(GetParent(hwnd), _szSkin);
            return TRUE;
        }
        if (LOWORD(wParam) == IDC_OPT_COMPACT)
        {
            _UpdatePreview();
        }

        // n.b. the codes don't overlap for the kinds of controls that we have
        if (!_fLoading && (HIWORD(wParam) == BN_CLICKED || HIWORD(wParam) == CBN_SELCHANGE ||
                           HIWORD(wParam) == EN_CHANGE))
        {
            _UpdateInclude();
            PropSheet_Changed(GetParent(hwnd), hwnd);
        }
        return TRUE;

    case WM_NOTIFY:
        if (((LPNMHDR)lParam)->code == PSN_APPLY)
        {
            BOOL fSaved = _Save();
            if (_idd == IDD_OPT_GENERAL || _idd == IDD_OPT_LOOK)
            {
                // These have our own options
                SendMessage(::GetWindow(GetParent(hwnd), GW_OWNER), FM_APPLYOPTIONS, 0, 0);
            }
            SetWindowLongPtr(hwnd, DWLP_MSGRESULT, fSaved ? PSNRET_NOERROR : PSNRET_INVALID_NOCHANGEPAGE);
            return TRUE;
        }
        if (!_fLoading && ((LPNMHDR)lParam)->idFrom == IDC_OPT_SKIN)
        {
            _OnSkinNotify((LPNMHDR)lParam);
        }
        break;

    case WM_DRAWITEM:
        if (wParam == IDC_OPT_ARTPREVIEW)
        {
            _preview.Draw((const DRAWITEMSTRUCT *)lParam);
            return TRUE;
        }
        break;

    case WM_DESTROY:
        if (_idd == IDD_OPT_LOOK)
        {
            RemoveWindowSubclass(GetParent(hwnd), s_SheetProc, 0);
            _preview.Destroy();
        }
        break;

    default:
        break;
    }

    return FALSE;
}

static int CALLBACK s_SheetCallback(HWND hwnd, UINT uMsg, LPARAM)
{
    if (uMsg == PSCB_INITIALIZED)
    {
        SkinDialog_Attach(hwnd);
    }
    return 0;
}

void Options_Show(HWND hwndOwner)
{
    COptionsPage pageGeneral(IDD_OPT_GENERAL);
    COptionsPage pageLook(IDD_OPT_LOOK);
    COptionsPage pageAdvanced(IDD_OPT_ADVANCED);
    COptionsPage pageEngine(IDD_OPT_ENGINE);

    // The tabs get their text from the captions of the dialogs
    PROPSHEETPAGE rgpsp[4];
    pageGeneral.GetPropSheetPage(&rgpsp[0], IDD_OPT_GENERAL);
    pageLook.GetPropSheetPage(&rgpsp[1], IDD_OPT_LOOK);
    pageAdvanced.GetPropSheetPage(&rgpsp[2], IDD_OPT_ADVANCED);
    pageEngine.GetPropSheetPage(&rgpsp[3], IDD_OPT_ENGINE);

    PROPSHEETHEADER psh = { 0 };
    psh.dwSize     = sizeof(psh);
    psh.dwFlags    = PSH_PROPSHEETPAGE | PSH_NOCONTEXTHELP | PSH_USECALLBACK;
    psh.hwndParent = hwndOwner;
    psh.hInstance  = g_hinst;
    psh.pszCaption = MAKEINTRESOURCE(IDS_OPTIONS);
    psh.nPages     = ARRAYSIZE(rgpsp);
    psh.ppsp       = rgpsp;
    psh.pfnCallback = s_SheetCallback;
    PropertySheet(&psh);
}
