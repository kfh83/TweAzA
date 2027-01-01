#include "precomp.h"
#include "editor.h"
#include "file.h"
#include "library.h"
#include "modfile.h"
#include "modsrc.h"
#include "queue.h"
#include "resource.h"
#include "util.h"
#include "windhawk.h"

// NO Localize
static const TCHAR c_szEditor[]  = TEXT("Editor");
static const TCHAR c_szNotepad[] = TEXT("notepad.exe");

#define MAX_COPIES          1000

// The mods of this session whose drafts don't have the same id as their name.
// Somebody has the files open, so they can't be renamed before the end.
typedef struct tagDRAFTOWNER
{
    TCHAR   szId[256];
    TCHAR   szPath[MAX_PATH];
} DRAFTOWNER;

static HDPA s_hdpaOwners = NULL;    // DRAFTOWNER *
static HDPA s_hdpaDrafts = NULL;    // DRAFT *, only the ones that have something new
static ULONGLONG s_ullStamp = 0;    // of the folder that they are from

//****************************************************************************
//
//  The program
//

void Editor_GetCommand(LPTSTR pszCommand, int cchCommand)
{
    UserOption_ReadText(c_szEditor, pszCommand, cchCommand);
}

// Both strings have to be as long as the command.  A path with spaces in it only
// needs quotation marks if there are arguments behind it.
static void _SplitCommand(LPCTSTR pszCommand, LPTSTR pszProgram, LPTSTR pszArguments, int cch)
{
    StrCpyN(pszProgram, pszCommand, cch);
    pszArguments[0] = TEXT('\0');
    StrTrim(pszProgram, TEXT(" \t"));
    if (!PathFileExists(pszProgram))
    {
        StrCpyN(pszArguments, PathGetArgs(pszProgram), cch);
        PathRemoveArgs(pszProgram);
        PathUnquoteSpaces(pszProgram);
    }
}

// ShellExecute finds more than what has a full path
static BOOL _IsProgram(LPCTSTR pszProgram)
{
    TCHAR szPath[MAX_PATH];
    if (!PathIsFileSpec(pszProgram))
    {
        return PathFileExists(pszProgram) && !PathIsDirectory(pszProgram);
    }
    if (SearchPath(NULL, pszProgram, TEXT(".exe"), ARRAYSIZE(szPath), szPath, NULL))
    {
        return TRUE;
    }

    // NO Localize
    TCHAR szKey[MAX_PATH];
    wnsprintf(szKey, ARRAYSIZE(szKey), TEXT("Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\%s%s"),
              pszProgram, *PathFindExtension(pszProgram) ? TEXT("") : TEXT(".exe"));
    return RegGetValue(HKEY_LOCAL_MACHINE, szKey, NULL, RRF_RT_REG_SZ, NULL, NULL, NULL) == ERROR_SUCCESS ||
           RegGetValue(HKEY_CURRENT_USER, szKey, NULL, RRF_RT_REG_SZ, NULL, NULL, NULL) == ERROR_SUCCESS;
}

LONG Editor_SetCommand(LPCTSTR pszCommand)
{
    TCHAR szProgram[CCH_MAXEDITOR];
    TCHAR szArguments[CCH_MAXEDITOR];
    _SplitCommand(pszCommand, szProgram, szArguments, CCH_MAXEDITOR);
    if (szProgram[0] && !_IsProgram(szProgram))
    {
        return ERROR_FILE_NOT_FOUND;
    }
    return UserOption_WriteText(c_szEditor, pszCommand);
}

static void _OpenFile(HWND hwnd, LPCTSTR pszPath)
{
    TCHAR szCommand[CCH_MAXEDITOR];
    TCHAR szProgram[CCH_MAXEDITOR];
    TCHAR szArguments[CCH_MAXEDITOR];
    TCHAR szAll[CCH_MAXEDITOR + MAX_PATH + 4];
    Editor_GetCommand(szCommand, ARRAYSIZE(szCommand));
    _SplitCommand(szCommand, szProgram, szArguments, CCH_MAXEDITOR);
    wnsprintf(szAll, ARRAYSIZE(szAll), TEXT("%s%s\"%s\""), szArguments, szArguments[0] ? TEXT(" ") : TEXT(""), pszPath);

    SHELLEXECUTEINFO sei = { sizeof(sei) };
    sei.fMask        = SEE_MASK_FLAG_NO_UI;
    sei.hwnd         = hwnd;
    sei.lpFile       = szProgram[0] ? szProgram : c_szNotepad;
    sei.lpParameters = szAll;
    sei.nShow        = SW_SHOWNORMAL;
    if (!ShellExecuteEx(&sei))
    {
        ShowMessage(hwnd, IDS_NOEDITOR, sei.lpFile);
    }
}

//****************************************************************************
//
//  Draft files
//

// NO Localize
static const TCHAR c_szExtension[] = TEXT(".wh.cpp");
static const TCHAR c_szFork[]      = TEXT("-fork");

// pszId is with or without SZ_LOCALPREFIX, the file name never has it
static BOOL _GetDraftPath(LPCTSTR pszId, LPTSTR pszPath)
{
    TCHAR szFolder[MAX_PATH];
    if (!Windhawk_GetDraftsFolder(szFolder))
    {
        return FALSE;
    }
    if (ModInfo_IsLocal(pszId))
    {
        pszId += ARRAYSIZE(SZ_LOCALPREFIX) - 1;
    }
    wnsprintf(pszPath, MAX_PATH, TEXT("%s\\%s%s"), szFolder, pszId, c_szExtension);
    return TRUE;
}

// returns:
//      index of the owner with this id or this path, or -1.  One of them is NULL.
static int _FindOwner(LPCTSTR pszId, LPCTSTR pszPath)
{
    for (int i = s_hdpaOwners ? DPA_GetPtrCount(s_hdpaOwners) - 1 : -1; i >= 0; i--)
    {
        const DRAFTOWNER *pdo = (const DRAFTOWNER *)DPA_GetPtr(s_hdpaOwners, i);
        if ((pszId && StrCmp(pdo->szId, pszId) == 0) || (pszPath && StrCmpI(pdo->szPath, pszPath) == 0))
        {
            return i;
        }
    }
    return -1;
}

// returns:
//      index in g_library, or -1
static int _FindInstalled(LPCTSTR pszId)
{
    MODINFO mod = { 0 };
    mod.pszId = pszId;
    return g_library.FindMod(&mod);
}

// Also if there is only its source code left
static BOOL _IsTaken(LPCTSTR pszId)
{
    TCHAR szPath[MAX_PATH];
    return _FindInstalled(pszId) >= 0 ||
           (Windhawk_GetSourcePath(pszId, szPath) && PathFileExists(szPath));
}

// Saves a copy of the mod.  The suffixes are ASCII.
//
// returns:
//      FALSE if that doesn't work, the user already knows about it then
static BOOL _SaveDraft(HWND hwnd, const MODSOURCE *pms, LPCTSTR pszSuffix, LPCTSTR pszName, LPCTSTR pszPath)
{
    TCHAR szFolder[MAX_PATH];
    char szSuffixA[40];
    char szNameA[40];
    char *pch;
    UINT cch;
    WideCharToMultiByte(CP_UTF8, 0, pszSuffix, -1, szSuffixA, ARRAYSIZE(szSuffixA), NULL, NULL);
    WideCharToMultiByte(CP_UTF8, 0, pszName, -1, szNameA, ARRAYSIZE(szNameA), NULL, NULL);
    StrCpyN(szFolder, pszPath, ARRAYSIZE(szFolder));
    PathRemoveFileSpec(szFolder);

    LONG lRet = ERROR_INVALID_DATA;
    if (ModSource_Rename(pms, szSuffixA, szNameA, &pch, &cch))
    {
        SHCreateDirectoryEx(NULL, szFolder, NULL);
        lRet = SaveFile(pszPath, pch, cch);
        LocalFree(pch);
    }
    if (lRet != ERROR_SUCCESS)
    {
        ShowError(hwnd, IDS_DRAFTNOTSAVED, lRet);
    }
    return lRet == ERROR_SUCCESS;
}

static BOOL _IsSameSource(const MODSOURCE *pms, const MODSOURCE *pmsOther)
{
    return pmsOther && pms->cch == pmsOther->cch && memcmp(pms->pch, pmsOther->pch, pms->cch) == 0;
}

//-----------------------------------------------------------------------------
// DESCRIPTION:  Finds out whether to go on with a draft that is already there.
//               Most of the time it is what the user is working on right now.  But
//               if the mod has been installed again after that, the draft may just
//               as well be something that everybody has forgotten about.
//
// PARAMETERS:   1. hwnd - owner of the question
//               2. pmod - the installed mod
//               3. pszPath - the draft.  It is gone afterwards if the user doesn't
//                  want to have it.
//
// RETURN:       FALSE if the user has canceled.
//-----------------------------------------------------------------------------
static BOOL _CheckOldDraft(HWND hwnd, const MODINFO *pmod, LPCTSTR pszPath)
{
    TCHAR szSource[MAX_PATH];
    WIN32_FILE_ATTRIBUTE_DATA fadDraft;
    WIN32_FILE_ATTRIBUTE_DATA fadSource;
    MODSOURCE ms;
    Windhawk_GetSourcePath(pmod->pszId, szSource);
    if (!GetFileAttributesEx(pszPath, GetFileExInfoStandard, &fadDraft) ||
        !GetFileAttributesEx(szSource, GetFileExInfoStandard, &fadSource) ||
        CompareFileTime(&fadDraft.ftLastWriteTime, &fadSource.ftLastWriteTime) >= 0 ||
        ModFile_Load(pszPath, &ms) != 0)
    {
        return TRUE;
    }
    BOOL fSame = _IsSameSource(&ms, pmod->psrc);
    LocalFree(ms.pch);
    if (fSame)
    {
        return TRUE;
    }

    TCHAR szFormat[256];
    TCHAR szText[512];
    LoadString(g_hinst, IDS_OLDDRAFT, szFormat, ARRAYSIZE(szFormat));
    wnsprintf(szText, ARRAYSIZE(szText), szFormat, pmod->pszTitle);
    switch (ShowMessageText(hwnd, szText, MB_YESNOCANCEL))
    {
    case IDYES:
        return TRUE;

    case IDNO:
        if (!DeletePath(pszPath, TRUE))
        {
            ShowError(hwnd, IDS_DRAFTNOTSAVED, ERROR_SHARING_VIOLATION);
            return FALSE;
        }
        return TRUE;

    default:
        return FALSE;
    }
}

//****************************************************************************
//
//  List of drafts
//

static void _FreeDraft(DRAFT *pd)
{
    ModInfo_FreeStrings(&pd->mod);
    LocalFree(pd);
}

static void _FreeDrafts(HDPA hdpaDrafts)
{
    if (hdpaDrafts)
    {
        for (int i = DPA_GetPtrCount(hdpaDrafts) - 1; i >= 0; i--)
        {
            _FreeDraft((DRAFT *)DPA_DeletePtr(hdpaDrafts, i));
        }
        DPA_Destroy(hdpaDrafts);
    }
}

// returns:
//      NULL if there is nothing in it that isn't installed already
static DRAFT *_CreateDraft(LPCTSTR pszFolder, const WIN32_FIND_DATA *pfd)
{
    DRAFT *pd = (DRAFT *)LocalAlloc(LPTR, sizeof(*pd));
    if (!pd || !PathCombine(pd->szPath, pszFolder, pfd->cFileName))
    {
        LocalFree(pd);
        return NULL;
    }
    pd->ftChanged = pfd->ftLastWriteTime;

    int iOwner = _FindOwner(NULL, pd->szPath);
    if (iOwner >= 0)
    {
        StrCpyN(pd->szOwner, ((const DRAFTOWNER *)DPA_GetPtr(s_hdpaOwners, iOwner))->szId, ARRAYSIZE(pd->szOwner));
    }
    else
    {
        wnsprintf(pd->szOwner, ARRAYSIZE(pd->szOwner), TEXT("%s%s"), SZ_LOCALPREFIX, pfd->cFileName);
        pd->szOwner[lstrlen(pd->szOwner) - (ARRAYSIZE(c_szExtension) - 1)] = TEXT('\0');
    }

    int iMod = _FindInstalled(pd->szOwner);
    pd->fInstalled = (iMod >= 0);

    // Even if it isn't a mod anymore, somebody is working on it
    MODSOURCE ms;
    BOOL fSame = FALSE;
    if (ModFile_Load(pd->szPath, &ms) == 0)
    {
        fSame = pd->fInstalled && _IsSameSource(&ms, g_library.GetMod(iMod)->pmod->psrc);
        ModSource_GetInfo(&ms, &pd->mod);
        LocalFree(ms.pch);
    }
    pd->mod.pszId = StrDup(pd->szOwner);
    if (fSame || !ModInfo_Finish(&pd->mod))
    {
        _FreeDraft(pd);
        pd = NULL;
    }
    return pd;
}

// Goes through the folder.  With a list, this fills it in too.  The result is
// different whenever one of the files is.
static ULONGLONG _ReadDrafts(HDPA hdpaDrafts)
{
    TCHAR szFolder[MAX_PATH];
    TCHAR szPath[MAX_PATH];
    WIN32_FIND_DATA fd;
    ULONGLONG ullStamp = 0;
    HANDLE hfind = (Windhawk_GetDraftsFolder(szFolder) && PathCombine(szPath, szFolder, TEXT("*.cpp"))) ?
                   FindFirstFile(szPath, &fd) : INVALID_HANDLE_VALUE;
    if (hfind == INVALID_HANDLE_VALUE)
    {
        return 0;
    }

    do
    {
        // n.b. the system also finds the ones where only the short name fits
        int cch = lstrlen(fd.cFileName);
        int cchExtension = ARRAYSIZE(c_szExtension) - 1;
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && cch > cchExtension &&
            StrCmpI(fd.cFileName + cch - cchExtension, c_szExtension) == 0)
        {
            ULARGE_INTEGER uli = { fd.ftLastWriteTime.dwLowDateTime, fd.ftLastWriteTime.dwHighDateTime };
            for (LPCTSTR psz = fd.cFileName; *psz; psz++)
            {
                ullStamp = ullStamp * 31 + *psz;
            }
            ullStamp = ullStamp * 31 + uli.QuadPart;

            DRAFT *pd = hdpaDrafts ? _CreateDraft(szFolder, &fd) : NULL;
            if (pd && DPA_AppendPtr(hdpaDrafts, pd) < 0)
            {
                _FreeDraft(pd);
            }
        }
    }
    while (FindNextFile(hfind, &fd));
    FindClose(hfind);
    return ullStamp;
}

BOOL Drafts_Refresh(BOOL fLibraryChanged)
{
    if (!fLibraryChanged && s_hdpaDrafts && _ReadDrafts(NULL) == s_ullStamp)
    {
        return FALSE;
    }

    HDPA hdpaDrafts = DPA_Create(8);
    if (!hdpaDrafts)
    {
        return FALSE;
    }
    s_ullStamp = _ReadDrafts(hdpaDrafts);
    _FreeDrafts(s_hdpaDrafts);
    s_hdpaDrafts = hdpaDrafts;
    return TRUE;
}

int Drafts_GetCount()
{
    return s_hdpaDrafts ? DPA_GetPtrCount(s_hdpaDrafts) : 0;
}

const DRAFT *Drafts_Get(int iDraft)
{
    return (const DRAFT *)DPA_GetPtr(s_hdpaDrafts, iDraft);
}

const DRAFT *Drafts_Find(LPCTSTR pszOwner)
{
    for (int i = Drafts_GetCount() - 1; i >= 0; i--)
    {
        if (StrCmp(Drafts_Get(i)->szOwner, pszOwner) == 0)
        {
            return Drafts_Get(i);
        }
    }
    return NULL;
}

//****************************************************************************
//
//  Commands
//

// n.b. the editor comes last, it has to end up in front of us
static void _ShowAndOpen(HWND hwnd, LPCTSTR pszPath)
{
    SendMessage(GetAncestor(hwnd, GA_ROOT), FM_SHOWDRAFT, 0, (LPARAM)pszPath);
    _OpenFile(hwnd, pszPath);
}

void Editor_NewMod(HWND hwnd)
{
    // n.b. nobody has to free this
    HRSRC hrsrc = FindResource(NULL, MAKEINTRESOURCE(IDR_NEWMOD), RT_RCDATA);
    HGLOBAL hres = hrsrc ? LoadResource(NULL, hrsrc) : NULL;
    if (!hres || Windhawk_GetStatus() == WHS_NOTINSTALLED)
    {
        ShowMessage(hwnd, IDS_NOWINDHAWK, NULL);
        return;
    }
    MODSOURCE ms = { NULL, (char *)LockResource(hres), SizeofResource(NULL, hrsrc) };

    for (int i = 1; i < MAX_COPIES; i++)
    {
        TCHAR szId[40];
        TCHAR szPath[MAX_PATH];
        TCHAR szSuffix[20];
        TCHAR szName[20];
        szSuffix[0] = szName[0] = TEXT('\0');
        if (i > 1)
        {
            wnsprintf(szSuffix, ARRAYSIZE(szSuffix), TEXT("-%d"), i);
            wnsprintf(szName, ARRAYSIZE(szName), TEXT(" (%d)"), i);
        }

        // NO Localize: same id as in the file
        wnsprintf(szId, ARRAYSIZE(szId), TEXT("%snew-mod%s"), SZ_LOCALPREFIX, szSuffix);
        if (!_GetDraftPath(szId, szPath))
        {
            break;
        }
        if (!_IsTaken(szId) && !PathFileExists(szPath))
        {
            if (_SaveDraft(hwnd, &ms, szSuffix, szName, szPath))
            {
                _ShowAndOpen(hwnd, szPath);
            }
            break;
        }
    }
}

void Editor_EditMod(HWND hwnd, const MODINFO *pmod)
{
    TCHAR szPath[MAX_PATH];
    int iOwner = _FindOwner(pmod->pszId, NULL);
    if (iOwner >= 0)
    {
        StrCpyN(szPath, ((const DRAFTOWNER *)DPA_GetPtr(s_hdpaOwners, iOwner))->szPath, ARRAYSIZE(szPath));
    }
    else if (!_GetDraftPath(pmod->pszId, szPath))
    {
        return;
    }

    if (_CheckOldDraft(hwnd, pmod, szPath) &&
        (PathFileExists(szPath) || _SaveDraft(hwnd, pmod->psrc, TEXT(""), TEXT(""), szPath)))
    {
        _OpenFile(hwnd, szPath);
    }
}

void Editor_ForkMod(HWND hwnd, LPCTSTR pszId, const MODSOURCE *pms)
{
    // Windhawk uses the same names for this
    for (int i = 1; i < MAX_COPIES; i++)
    {
        TCHAR szId[300];
        TCHAR szPath[MAX_PATH];
        TCHAR szSuffix[20];
        TCHAR szName[20];
        wnsprintf(szSuffix, ARRAYSIZE(szSuffix), (i == 1) ? TEXT("%s") : TEXT("%s%d"), c_szFork, i);
        wnsprintf(szName, ARRAYSIZE(szName), (i == 1) ? TEXT(" - Fork") : TEXT(" - Fork (%d)"), i);
        wnsprintf(szId, ARRAYSIZE(szId), TEXT("%s%s%s"), SZ_LOCALPREFIX, pszId, szSuffix);
        if (!_GetDraftPath(szId, szPath))
        {
            ShowMessage(hwnd, IDS_NOWINDHAWK, NULL);
            break;
        }

        // The first one that isn't installed, not even with another id.  If it is
        // there already, the user has not finished it.
        if (!_IsTaken(szId) && _FindOwner(NULL, szPath) < 0)
        {
            if (PathFileExists(szPath) || _SaveDraft(hwnd, pms, szSuffix, szName, szPath))
            {
                _ShowAndOpen(hwnd, szPath);
            }
            break;
        }
    }
}

void Editor_EditDraft(HWND hwnd, const DRAFT *pd)
{
    _OpenFile(hwnd, pd->szPath);
}

void Editor_CompileDraft(HWND hwnd, const DRAFT *pd)
{
    // The user may have changed the id of the installed mod, it is still the same
    // one then
    const MODINFO *pmod;
    UINT ids = ModFile_Create(pd->szPath, pd->fInstalled ? FMF_DRAFT : FMF_DRAFT | FMF_FIRST,
                              pd->fInstalled ? pd->szOwner : NULL, &pmod);
    if (!ids && !pd->fInstalled && _FindInstalled(pmod->pszId) >= 0)
    {
        ids = IDS_RESULT_IDTAKEN;
    }
    if (ids)
    {
        TCHAR szReason[128];
        LoadString(g_hinst, ids, szReason, ARRAYSIZE(szReason));
        ShowMessage(hwnd, IDS_NOTINSTALLED, szReason);
        return;
    }

    // If it is still compiling from the last time, start over.  The file is not
    // the same anymore.
    int iItem = g_queue.Find(pmod);
    if (iItem >= 0)
    {
        g_queue.Remove(iItem);
    }
    g_queue.Add(pmod, TRUE);
}

void Editor_DeleteDraft(HWND hwnd, const DRAFT *pd)
{
    // n.b. pd may be gone after the question, see Drafts_Refresh
    TCHAR szPath[MAX_PATH];
    StrCpyN(szPath, pd->szPath, ARRAYSIZE(szPath));
    if (ConfirmAction(hwnd, IDS_CONFIRMDELETEDRAFT, pd->mod.pszTitle) && !DeletePath(szPath, TRUE))
    {
        ShowError(hwnd, IDS_DRAFTNOTDELETED, ERROR_SHARING_VIOLATION);
    }
}

void Editor_OnInstalled(const MODINFO *pmod)
{
    LPCTSTR pszDraft = pmod->pfile->pszPath;
    LocalFree(s_hdpaOwners ? DPA_DeletePtr(s_hdpaOwners, _FindOwner(NULL, pszDraft)) : NULL);

    TCHAR szPath[MAX_PATH];
    if (_GetDraftPath(pmod->pszId, szPath) && StrCmpI(szPath, pszDraft) != 0)
    {
        if (!s_hdpaOwners)
        {
            s_hdpaOwners = DPA_Create(4);
        }
        DRAFTOWNER *pdo = (DRAFTOWNER *)LocalAlloc(LPTR, sizeof(*pdo));
        if (pdo)
        {
            StrCpyN(pdo->szId, pmod->pszId, ARRAYSIZE(pdo->szId));
            StrCpyN(pdo->szPath, pszDraft, ARRAYSIZE(pdo->szPath));
            if (!s_hdpaOwners || DPA_AppendPtr(s_hdpaOwners, pdo) < 0)
            {
                LocalFree(pdo);
            }
        }
    }
}

//***   Editor_AskAboutOriginal
// NOTES
//  The name of the draft still says where a fork is from, no matter what the user
//  has done to the id.
void Editor_AskAboutOriginal(HWND hwnd, const MODINFO *pmod)
{
    TCHAR szId[MAX_PATH];
    StrCpyN(szId, PathFindFileName(pmod->pfile->pszPath), ARRAYSIZE(szId));
    LPTSTR pszSuffix = StrRStrI(szId, NULL, c_szFork);
    if (!(pmod->pfile->uFlags & FMF_FIRST) || !pszSuffix)
    {
        return;
    }
    LPCTSTR pszRest = pszSuffix + ARRAYSIZE(c_szFork) - 1;
    pszRest += StrSpn(pszRest, TEXT("0123456789"));
    if (StrCmpI(pszRest, c_szExtension) != 0)
    {
        return;
    }
    *pszSuffix = TEXT('\0');

    int iMod = _FindInstalled(szId);
    if (iMod >= 0 && g_library.GetMod(iMod)->fEnabled &&
        ConfirmAction(hwnd, IDS_DISABLEORIGINAL, g_library.GetMod(iMod)->pmod->pszTitle))
    {
        // n.b. it may be somewhere else by now
        g_library.EnableMod(_FindInstalled(szId), FALSE);
    }
}

void Editor_Terminate()
{
    _FreeDrafts(s_hdpaDrafts);
    s_hdpaDrafts = NULL;

    if (s_hdpaOwners)
    {
        for (int i = DPA_GetPtrCount(s_hdpaOwners) - 1; i >= 0; i--)
        {
            // Now they get the right name, for the next time.  n.b. this doesn't
            // replace anything.
            DRAFTOWNER *pdo = (DRAFTOWNER *)DPA_DeletePtr(s_hdpaOwners, i);
            TCHAR szPath[MAX_PATH];
            if (_FindInstalled(pdo->szId) >= 0 && _GetDraftPath(pdo->szId, szPath))
            {
                MoveFile(pdo->szPath, szPath);
            }
            LocalFree(pdo);
        }
        DPA_Destroy(s_hdpaOwners);
        s_hdpaOwners = NULL;
    }
}
