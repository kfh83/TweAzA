#include "precomp.h"
#include "skin.h"
#include "mod.h"
#include "resource.h"
#include "skinart.h"
#include "util.h"

////////////////////////////////////////////////////////////////////////////
//
// skin.cpp
//
//      %APPDATA%\TweAzA\Skins\<name of the skin>\news.ico
//                                                mod.ico
//                                                ...
//                                                skin.ini
//
// The setup program puts the ones that come with us into a Skins folder next to the exe.
// One of these is Default, which has all of the icons.  The exe only has the one for itself.
//
// The files have the same names as in Default.  They can have any of the sizes, but the
// ones that get used are 16, 24 and 32 pixels.  The ones for the alerts are 48 pixels.
// Nothing has to be there, a skin can also be about a single icon.  The others come from
// Default then, and that works the same way for a Default that the user has made.
//
// skin.ini says who has made it:
//
//      [Skin]
//      Author=Somebody
//      License=Notice.txt, GPL.txt
//
// The license is one or more text files in the same folder.  Without that line it is
// the file whose name starts with "license", if there is one.
//
// It can also have pictures and colors for the window and the alerts, see skinart.cpp.
//
////////////////////////////////////////////////////////////////////////////

// NO Localize
static const TCHAR c_szSkins[] = TEXT("Skins");
static const TCHAR c_szSkin[]  = TEXT("Skin");

// WARNING!  Must be in the same order as the IDI_* values, starting at
// IDI_MAINAPP
static const LPCTSTR c_rgpszIcons[] =
{
    TEXT("app"), TEXT("mywindhawk"), TEXT("mod"), TEXT("search"), TEXT("queue"), TEXT("newmod"),
    TEXT("edit"), TEXT("remove"), TEXT("folder"), TEXT("folderopen"), TEXT("info"), TEXT("update"),
    TEXT("newsearch"), TEXT("searchfield"), TEXT("addtoqueue"), TEXT("install"), TEXT("start"),
    TEXT("stop"), TEXT("moveup"), TEXT("movedown"), TEXT("retry"), TEXT("clear"), TEXT("newpack"),
    TEXT("star"), TEXT("starhalf"), TEXT("starempty"), TEXT("compile"), TEXT("news"), TEXT("refresh"),
    TEXT("fork"), TEXT("alertupdates"), TEXT("alertdone"), TEXT("alertfailed"), TEXT("notconnected"),
    TEXT("connecting"), TEXT("connected"), TEXT("noconnection"), TEXT("ready"), TEXT("notready")
};

C_ASSERT(IDI_FIRSTIMAGE == IDI_MAINAPP + 1);
C_ASSERT(ARRAYSIZE(c_rgpszIcons) == IDI_LASTICON - IDI_MAINAPP + 1);

static TCHAR s_szFolder[MAX_PATH];  // of the skin

// Folders of the default skin, empty for the ones that aren't there
static TCHAR s_rgszDefault[SKF_MAX][MAX_PATH];

BOOL Skin_GetFolder(int iFolder, LPTSTR pszPath)
{
    if (iFolder == SKF_USER)
    {
        if (!Util_GetUserFolder(pszPath) || !PathAppend(pszPath, c_szSkins))
        {
            return FALSE;
        }
        SHCreateDirectoryEx(NULL, pszPath, NULL);
    }
    else
    {
        DWORD cch = GetModuleFileName(NULL, pszPath, MAX_PATH);
        if (cch == 0 || cch >= MAX_PATH || !PathRemoveFileSpec(pszPath) || !PathAppend(pszPath, c_szSkins))
        {
            return FALSE;
        }
    }
    return PathIsDirectory(pszPath) != FALSE;
}

void Skin_GetName(LPTSTR pszName, int cchName)
{
    UserOption_ReadText(c_szSkin, pszName, cchName);
}

LONG Skin_SetName(LPCTSTR pszName)
{
    return UserOption_WriteText(c_szSkin, pszName);
}

// Same as Skin_FindFolder, but only looks in one of the SKF_* folders
static BOOL _FindFolderIn(int iFolder, LPCTSTR pszName, LPTSTR pszPath)
{
    if (PathIsFileSpec(pszName) && Skin_GetFolder(iFolder, pszPath) && PathAppend(pszPath, pszName) &&
        PathIsDirectory(pszPath))
    {
        return TRUE;
    }
    pszPath[0] = TEXT('\0');
    return FALSE;
}

BOOL Skin_FindFolder(LPCTSTR pszName, LPTSTR pszPath)
{
    BOOL fRet = FALSE;
    for (int i = 0; i < SKF_MAX && !fRet; i++)
    {
        fRet = _FindFolderIn(i, pszName[0] ? pszName : SZ_DEFAULTSKIN, pszPath);
    }
    return fRet;
}

void Skin_GetAuthor(LPCTSTR pszName, LPTSTR pszAuthor, int cchAuthor)
{
    TCHAR szPath[MAX_PATH];
    LPWSTR pwzIni = Skin_FindFolder(pszName, szPath) ? SkinIni_Load(szPath) : NULL;
    if (!pwzIni || !SkinIni_GetValue(pwzIni, L"Skin", L"Author", pszAuthor, cchAuthor))
    {
        StrCpyN(pszAuthor, SZ_NOAUTHOR, cchAuthor);
    }
    LocalFree(pwzIni);
}

// Files that are not there don't count
static BOOL _FindListedFile(LPCTSTR pszFolder, LPTSTR pszFiles, int iFile, LPTSTR pszPath)
{
    while (*pszFiles)
    {
        LPTSTR pszNext = pszFiles + StrCSpn(pszFiles, TEXT(","));
        if (*pszNext)
        {
            *pszNext++ = TEXT('\0');
        }
        StrTrim(pszFiles, TEXT(" \t"));
        if (*pszFiles && PathIsFileSpec(pszFiles) && PathCombine(pszPath, pszFolder, pszFiles) &&
            PathFileExists(pszPath) && !PathIsDirectory(pszPath) && iFile-- == 0)
        {
            return TRUE;
        }
        pszFiles = pszNext;
    }
    return FALSE;
}

BOOL Skin_GetLicenseFile(LPCTSTR pszName, int iFile, LPTSTR pszPath)
{
    TCHAR szFolder[MAX_PATH];
    if (!Skin_FindFolder(pszName, szFolder))
    {
        return FALSE;
    }

    TCHAR szFiles[512];
    LPWSTR pwzIni = SkinIni_Load(szFolder);
    BOOL fListed = pwzIni && SkinIni_GetValue(pwzIni, L"Skin", L"License", szFiles, ARRAYSIZE(szFiles));
    LocalFree(pwzIni);
    if (fListed)
    {
        return _FindListedFile(szFolder, szFiles, iFile, pszPath);
    }

    BOOL fRet = FALSE;
    WIN32_FIND_DATA fd = { 0 };
    HANDLE hfind = (iFile == 0 && PathCombine(pszPath, szFolder, TEXT("license*"))) ?
                   FindFirstFile(pszPath, &fd) : INVALID_HANDLE_VALUE;
    if (hfind != INVALID_HANDLE_VALUE)
    {
        do
        {
            fRet = !(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                   PathCombine(pszPath, szFolder, fd.cFileName);
        }
        while (!fRet && FindNextFile(hfind, &fd));
        FindClose(hfind);
    }
    return fRet;
}

void Skin_LoadArt(LPCTSTR pszName, CSkinArt *part)
{
    TCHAR szPath[MAX_PATH];
    Skin_FindFolder(pszName, szPath);
    part->Load(szPath);
}

// FALSE if the folder doesn't have a file for it
static BOOL _FindIcon(LPCTSTR pszFolder, UINT idIcon, LPTSTR pszPath)
{
    wnsprintf(pszPath, MAX_PATH, TEXT("%s\\%s.ico"), pszFolder, c_rgpszIcons[idIcon - IDI_MAINAPP]);
    return pszFolder[0] && PathFileExists(pszPath);
}

// Looks for the default skin, and whether it has everything
static BOOL _FindDefault()
{
    for (int i = 0; i < SKF_MAX; i++)
    {
        _FindFolderIn(i, SZ_DEFAULTSKIN, s_rgszDefault[i]);
    }

    for (UINT idIcon = IDI_MAINAPP; idIcon <= IDI_LASTICON; idIcon++)
    {
        TCHAR szPath[MAX_PATH];
        BOOL fFound = FALSE;
        for (int i = 0; i < SKF_MAX && !fFound; i++)
        {
            fFound = _FindIcon(s_rgszDefault[i], idIcon, szPath);
        }
        if (!fFound)
        {
            return FALSE;
        }
    }
    return TRUE;
}

BOOL Skin_Load()
{
    if (!_FindDefault())
    {
        return FALSE;
    }

    TCHAR szName[CCH_MAXSKIN];
    Skin_GetName(szName, ARRAYSIZE(szName));
    if (!Skin_FindFolder(szName, s_szFolder))
    {
        Skin_FindFolder(TEXT(""), s_szFolder);
    }
    g_skin.Load(s_szFolder);
    return TRUE;
}

static HRESULT _LoadIconFrom(LPCTSTR pszFolder, UINT idIcon, int cx, HICON *phicon)
{
    TCHAR szPath[MAX_PATH];
    if (!_FindIcon(pszFolder, idIcon, szPath))
    {
        return E_FAIL;
    }

    // Sizes that aren't in the file are made from the next larger one
    HRESULT hr = LoadIconWithScaleDown(NULL, szPath, cx, cx, phicon);
    if (FAILED(hr))
    {
        // It never works with a file if cx is the same as SM_CXICON.  This one does, but
        // isn't as good at making them smaller.
        *phicon = (HICON)LoadImage(NULL, szPath, IMAGE_ICON, cx, cx, LR_LOADFROMFILE);
        hr = *phicon ? S_OK : E_FAIL;
    }
    return hr;
}

HRESULT Skin_LoadIcon(LPCTSTR pszName, UINT idIcon, int cx, HICON *phicon)
{
    TCHAR szFolder[MAX_PATH];
    if (pszName)
    {
        Skin_FindFolder(pszName, szFolder);
    }
    else
    {
        StrCpyN(szFolder, s_szFolder, ARRAYSIZE(szFolder));
    }

    HRESULT hr = _LoadIconFrom(szFolder, idIcon, cx, phicon);
    for (int i = 0; i < SKF_MAX && FAILED(hr); i++)
    {
        hr = _LoadIconFrom(s_rgszDefault[i], idIcon, cx, phicon);
    }
    return hr;
}
