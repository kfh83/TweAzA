//---------------------------------------------------------------------------
// Globals and small helpers shared by all of the windows
//---------------------------------------------------------------------------
#ifndef _UTIL_H
#define _UTIL_H

// NO Localize: our own options, below HKEY_CURRENT_USER
#define SZ_USERKEY          TEXT("Software\\TweAzA")
#define SZ_OPTSTARTVIEW     TEXT("StartView")       // VIEW_* value
#define SZ_OPTCOMPACT       TEXT("CompactIcons")
#define SZ_OPTHIDEALERTS    TEXT("HideAlerts")
#define SZ_OPTHIDEAD        TEXT("HideAd")
#define SZ_OPTHIDEMENU      TEXT("HideMenuBar")
#define SZ_OPTHIDESTATUS    TEXT("HideStatusBar")

// The panes of My TweAzA and Search
#define SZ_OPTHIDEFOLDERS   TEXT("HideFolders")
#define SZ_OPTHIDEMODINFO   TEXT("HideModInfo")
#define SZ_OPTHIDEFORM      TEXT("HideSearchField")
#define SZ_OPTHIDESEARCHINFO TEXT("HideSearchInfo")

#define SZ_OPTWINDOW        TEXT("Window")          // see CFrame::_SavePlacement
#define SZ_OPTPACKAUTHOR    TEXT("PackAuthor")      // of the last modpack that the user has made
#define SZ_OPTNEWWINDHAWK   TEXT("NewWindhawk")     // version that the user knows is too new
#define SZ_OPTNOAPPUPDATES  TEXT("NoAppUpdates")    // don't look for a new TweAzA
#define SZ_OPTSKIPUPDATE    TEXT("SkipUpdate")      // version of TweAzA that the user doesn't want

// For CreateReportView.  The text is explained in columns.cpp.
#define SZ_OPTMODCOLUMNS    TEXT("ModColumns")
#define SZ_OPTPACKCOLUMNS   TEXT("PackColumns")
#define SZ_OPTDRAFTCOLUMNS  TEXT("DraftColumns")
#define SZ_OPTSEARCHCOLUMNS TEXT("SearchColumns")
#define SZ_OPTQUEUECOLUMNS  TEXT("QueueColumns")
#define SZ_OPTDONECOLUMNS   TEXT("FinishedColumns")

// For the ones that are numbers.  Writing returns an error code.
int UserOption_Read(LPCTSTR pszName, int iDefault);
LONG UserOption_Write(LPCTSTR pszName, int i);

// And for text, which is empty if there is none
void UserOption_ReadText(LPCTSTR pszName, LPTSTR pszText, int cchText);
LONG UserOption_WriteText(LPCTSTR pszName, LPCTSTR pszText);

// And for a struct.  Reading it returns FALSE if there is none, or one with another size.
BOOL UserOption_ReadData(LPCTSTR pszName, void *pv, DWORD cb);
LONG UserOption_WriteData(LPCTSTR pszName, const void *pv, DWORD cb);

// The mods that the user doesn't want to update.  Windhawk has nothing like this before
// 2.0, so it is one of our own options.  g_library knows about both.
BOOL UserOption_IsModHeld(LPCTSTR pszId);
LONG UserOption_HoldMod(LPCTSTR pszId, BOOL fHold);

// The user who runs us, like S-1-5-21-...  FALSE if we can't find out.
#define CCH_MAXSID          190
BOOL Util_GetUserSid(LPTSTR pszSid, int cchSid);

// Our folder for files, which may not be there yet.  pszPath has room for MAX_PATH
// characters.
BOOL Util_GetUserFolder(LPTSTR pszPath);

extern HINSTANCE    g_hinst;
extern HFONT        g_hfontUI;      // message box font, replaced on WM_SETTINGCHANGE
extern HFONT        g_hfontCode;    // for source code, and everything else from the compiler
extern HIMAGELIST   g_himlSmall;    // 16x16
extern HIMAGELIST   g_himlLarge;    // 24x24
extern HIMAGELIST   g_himlInfo;     // 32x32

//
// Images in the lists above.  All three have the same ones.
//
// WARNING!  Must be in the same order as the IDI_* values
//
enum
{
    II_MYWINDHAWK = 0,
    II_MOD,                         // every mod in a list
    II_SEARCH,
    II_QUEUE,
    II_NEWMOD,
    II_EDIT,
    II_REMOVE,
    II_FOLDER,
    II_FOLDEROPEN,
    II_INFO,
    II_UPDATE,
    II_NEWSEARCH,
    II_SEARCHFIELD,
    II_ADDTOQUEUE,
    II_INSTALL,
    II_START,
    II_STOP,
    II_MOVEUP,
    II_MOVEDOWN,
    II_RETRY,
    II_CLEAR,
    II_NEWPACK,
    II_STAR,                        // for ratings
    II_STARHALF,
    II_STAREMPTY,
    II_COMPILE,
    II_NEWS,
    II_REFRESH,
    II_FORK,
    II_MAX
};

typedef struct tagCOLUMNDEF
{
    UINT    ids;                    // column title
    int     cx;                     // width at 96 DPI
    int     fmt;                    // LVCFMT_*
    BOOL    fHidden;                // until the user wants to see it
    BOOL    fDescending;            // the first click sorts it with the highest on top
} COLUMNDEF;

// Tells the user if it fails because of the default skin
BOOL Util_Initialize(HINSTANCE hinst);
void Util_Terminate();

// Changes the images in all of the lists to the ones from the current skin.  The
// windows that show them have to be drawn again.  FALSE if there is nothing new,
// because the default skin is gone.
BOOL Util_LoadSkin();

// All of the II_* images from a skin, see Skin_LoadIcon for the name.  Free it with
// ImageList_Destroy.
HIMAGELIST Util_CreateImageList(LPCTSTR pszSkin, int cx);

// Call this when the system colors or settings have changed, or the skin.  Everybody
// who has the colors of g_skin gets WM_SYSCOLORCHANGE in all of these cases.
void Util_UpdateColors();

// The background of everything that isn't a list or a page.  For WM_ERASEBKGND.
LRESULT Util_EraseBackground(HWND hwnd, HDC hdc);

// Gives a progress bar the color of the skin, or the one of the visual style
void Progress_UpdateColor(HWND hwndProgress);

// iPercent is how much there is of clrTo
COLORREF Util_BlendColors(COLORREF clrFrom, COLORREF clrTo, int iPercent);

// For a link that the user should not miss
COLORREF Util_GetAlertColor();

// 96 DPI design metric to device pixels
int ScaleX(int x);

// The other way around, for saving something that the user has changed
int UnscaleX(int x);

HFONT CreateUIFont(BOOL fBold);

HWND CreateControl(LPCTSTR pszClass, DWORD dwStyle, DWORD dwExStyle, HWND hwndParent, UINT id);

void ListView_AddColumns(HWND hwndList, const COLUMNDEF *pcd, int ccd);

// Report view without an edge, for use inside a CPane.  The user can choose the
// columns, except for the first one.  pszOption is where they are saved.
HWND CreateReportView(HWND hwndParent, UINT id, DWORD dwExtendedStyle,
                      const COLUMNDEF *pcd, int ccd, LPCTSTR pszOption);
void ListView_AddRow(HWND hwndList, int iItem, int iImage, LPARAM lParam,
                     const LPCTSTR *ppszText, int cText);
LPARAM ListView_GetParam(HWND hwndList, int iItem);

// Index of the item with this lParam, or -1
int ListView_FindParam(HWND hwndList, LPARAM lParam);

// Has the list send LVN_GETEMPTYMARKUP again, it remembers the text otherwise.
// This one is not in the SDK.
#ifndef LVM_RESETEMPTYTEXT
#define LVM_RESETEMPTYTEXT  (LVM_FIRST + 84)
#endif  // LVM_RESETEMPTYTEXT

// Gives every other row a different background, and extends the background of
// all rows to the right edge of the list.  Return the result from NM_CUSTOMDRAW.
LRESULT ListView_DrawBackground(LPNMLVCUSTOMDRAW plvcd);

// For a list in a dialog, the text of an item is red if fAlert is set.  Return the result
// from NM_CUSTOMDRAW.
LRESULT ListView_DrawAlert(LPNMLVCUSTOMDRAW plvcd, BOOL fAlert);

// The same for a text in a dialog that is read only, from WM_CTLCOLORSTATIC.  The
// selected item of a list is never red, so show its text like this too.
INT_PTR Edit_ColorAlert(HDC hdc);

// Gives a window the same sunken edge that an edit has, also with a visual style
void Edge_Attach(HWND hwnd);

// For an edit with more than one line.  Its scroll bars are only there while there is
// something to scroll, instead of being disabled.
void Edit_HideScrollBars(HWND hwndEdit);

// Draws the cell of an item as five stars.  iRating is in half stars, 0 to 10.
// Call this from CDDS_SUBITEM, and return CDRF_SKIPDEFAULT.
void ListView_DrawRating(LPNMLVCUSTOMDRAW plvcd, int iRating);

// The list only repaints up to the last column when the selection, the focus or
// a column changes.  Call this for all notifications, even while filling the
// list.
void ListView_RedrawBackground(LPNMHDR pnmh);

//
// Call these before and after adding all of the rows again.  The selection
// stays on the item with the same lParam, even if it has moved.  If that one is
// gone, the selection goes to the one that took its place.
//
typedef struct tagLISTSELECTION
{
    int     iItem;                  // -1 if nothing was selected
    LPARAM  lParam;
} LISTSELECTION;

void ListView_BeginFill(HWND hwndList, LISTSELECTION *pls);
void ListView_EndFill(HWND hwndList, const LISTSELECTION *pls);

// For lists where not every item has a check box
BOOL ListView_IsChecked(HWND hwndList, int iItem);
BOOL ListView_HasChecked(HWND hwndList);        // any of them
void ListView_ShowCheckBox(HWND hwndList, int iItem, BOOL fShow);

// Selects the row that a WM_CONTEXTMENU is for, and returns its index.  -1 if
// it is for the empty space.  For the keyboard this also finds a place for the
// menu.
int ListView_GetContextItem(HWND hwndList, POINT *ppt);

// Shows the first popup in hmenu, and destroys hmenu.  The commands go to the
// frame.
void ShowContextMenu(HWND hwnd, HMENU hmenu, POINT pt);

// MB_ICONWARNING and the name of the program are always there.  uType has the MB_* values
// for the buttons, the result is the same as from MessageBox.
int ShowMessageText(HWND hwnd, LPCTSTR pszText, UINT uType);

// Asks whether to go ahead with something that can't be undone.  The string
// has a %s for pszName.
BOOL ConfirmAction(HWND hwnd, UINT idsFormat, LPCTSTR pszName);

// The string can have a %s for pszName, which may be NULL if it doesn't
void ShowMessage(HWND hwnd, UINT idsFormat, LPCTSTR pszName);

// Here the %s is for what the system says about the error
void ShowError(HWND hwnd, UINT idsFormat, LONG lError);

// The text that the system has for an error code
void FormatError(LONG lError, LPTSTR pszText, int cchText);

// For the errors from Windhawk_Xxx
void ShowSaveError(HWND hwnd, LONG lError);

// For text from somewhere else in a menu or on a button, where an ampersand
// would be the access key
void EscapeAmpersands(LPCTSTR pszFrom, LPTSTR pszTo, int cchTo);

// In the format that the user likes.  The time is in ms since 1970.
void FormatCount(int c, LPTSTR pszText, int cchText);
void FormatDate(double dTime, LPTSTR pszText, int cchText);

void SetWindowRect(HWND hwnd, const RECT *prc);
void NextTabStop(HWND hwnd, WPARAM wParam, LPARAM lParam);
void SendCommand(HWND hwnd, UINT idCmd);

#endif  // _UTIL_H
