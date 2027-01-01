//---------------------------------------------------------------------------
// Skins, which are folders with other icons, pictures and colors for this program
//---------------------------------------------------------------------------
#ifndef _SKIN_H
#define _SKIN_H

class CSkinArt;

#define CCH_MAXSKIN         80      // for the name, which is the one of the folder

// NO Localize: folder of the one that has every icon, we don't start without it.  Everybody
// else uses an empty name for this skin.
#define SZ_DEFAULTSKIN      TEXT("Default")

// Where the folders are.  If both have a skin with the same name, it is the one of the user.
enum
{
    SKF_USER = 0,
    SKF_PROGRAM,                    // next to our exe, the ones from the setup program
    SKF_MAX
};

// FALSE if it isn't there.  The one of the user gets created.
BOOL Skin_GetFolder(int iFolder, LPTSTR pszPath);

// Folder of one skin.  FALSE if there is no such skin, pszPath is empty then.
BOOL Skin_FindFolder(LPCTSTR pszName, LPTSTR pszPath);

// Name of the one that the user likes, empty for the default one.  Setting it
// returns an error code, and doesn't change anything before Skin_Load.
void Skin_GetName(LPTSTR pszName, int cchName);
LONG Skin_SetName(LPCTSTR pszName);

// Who has made it, or SZ_NOAUTHOR
void Skin_GetAuthor(LPCTSTR pszName, LPTSTR pszAuthor, int cchAuthor);

// The files with the license of a skin, which can be more than one.  FALSE if there is
// no such file, for 0 the skin doesn't have a license.  pszPath has room for MAX_PATH
// characters.
BOOL Skin_GetLicenseFile(LPCTSTR pszName, int iFile, LPTSTR pszPath);

// Call this before Skin_LoadIcon, and to use another skin.  It also loads g_skin.
// FALSE if the default skin isn't complete, nothing has changed then.
BOOL Skin_Load();

// Pictures and colors of any skin, see skinart.h
void Skin_LoadArt(LPCTSTR pszName, CSkinArt *part);

// pszName is NULL for the skin from Skin_Load, or the name of any other one.
// idIcon is one of the IDI_* values.  This is the icon from the default skin if the other
// one doesn't have it.  Free it with DestroyIcon.
HRESULT Skin_LoadIcon(LPCTSTR pszName, UINT idIcon, int cx, HICON *phicon);

#endif  // _SKIN_H
