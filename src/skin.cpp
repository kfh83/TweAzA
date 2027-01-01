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
//
// The files have the same names as in the icons folder of the source code.  They
// can have any of the sizes, but the ones that get used are 16, 24 and 32 pixels.
// The ones for the alerts are 48 pixels.  Nothing has to be there, a skin can also be
// about a single icon.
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

static TCHAR s_szFolder[MAX_PATH];  // of the skin, empty for our own icons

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

// Folder of one skin, empty if there is no such skin
static void _GetSkinFolder(LPCTSTR pszName, LPTSTR pszPath)
{
    for (int i = 0; i < SKF_MAX && pszName[0] && PathIsFileSpec(pszName); i++)
    {
        if (Skin_GetFolder(i, pszPath) && PathAppend(pszPath, pszName) && PathIsDirectory(pszPath))
        {
            return;
        }
    }
    pszPath[0] = TEXT('\0');
}

void Skin_GetAuthor(LPCTSTR pszName, LPTSTR pszAuthor, int cchAuthor)
{
    TCHAR szPath[MAX_PATH];
    _GetSkinFolder(pszName, szPath);
    LPWSTR pwzIni = szPath[0] ? SkinIni_Load(szPath) : NULL;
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
    _GetSkinFolder(pszName, szFolder);
    if (!szFolder[0])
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
    _GetSkinFolder(pszName, szPath);
    part->Load(szPath);
}

BOOL Skin_Load()
{
    TCHAR szName[CCH_MAXSKIN];
    BOOL fHadSkin = (s_szFolder[0] != TEXT('\0'));
    Skin_GetName(szName, ARRAYSIZE(szName));
    _GetSkinFolder(szName, s_szFolder);
    g_skin.Load(s_szFolder);
    return fHadSkin || s_szFolder[0];
}

HRESULT Skin_LoadIcon(LPCTSTR pszName, UINT idIcon, int cx, HICON *phicon)
{
    TCHAR szFolder[MAX_PATH];
    if (pszName)
    {
        _GetSkinFolder(pszName, szFolder);
    }
    else
    {
        StrCpyN(szFolder, s_szFolder, ARRAYSIZE(szFolder));
    }

    // Sizes that aren't in the file are made from the next larger one
    HRESULT hr = E_FAIL;
    if (szFolder[0])
    {
        TCHAR szPath[MAX_PATH];
        wnsprintf(szPath, ARRAYSIZE(szPath), TEXT("%s\\%s.ico"), szFolder, c_rgpszIcons[idIcon - IDI_MAINAPP]);
        if (PathFileExists(szPath))
        {
            hr = LoadIconWithScaleDown(NULL, szPath, cx, cx, phicon);
            if (FAILED(hr))
            {
                // It never works with a file if cx is the same as SM_CXICON.  This
                // one does, but isn't as good at making them smaller.
                *phicon = (HICON)LoadImage(NULL, szPath, IMAGE_ICON, cx, cx, LR_LOADFROMFILE);
                hr = *phicon ? S_OK : E_FAIL;
            }
        }
    }
    return SUCCEEDED(hr) ? hr : LoadIconWithScaleDown(g_hinst, MAKEINTRESOURCE(idIcon), cx, cx, phicon);
}
