//---------------------------------------------------------------------------
// userprofile.json, where Windhawk's tray program looks for updates
//---------------------------------------------------------------------------
#ifndef _PROFILE_H
#define _PROFILE_H

enum
{
    PROFILE_INSTALLED = 0,          // also after an update
    PROFILE_REMOVED,
    PROFILE_ENABLED,
    PROFILE_DISABLED,
    PROFILE_HELD,                   // no updates for it
    PROFILE_NOTHELD
};

// Nobody has to know if this fails.  Windhawk compares the file with the mods
// that are installed whenever its own window opens, and corrects it.
// pszVersion is only for PROFILE_INSTALLED.
void Profile_UpdateMod(LPCTSTR pszPath, LPCTSTR pszId, int iChange, LPCTSTR pszVersion);

// Whether this is the version that Windhawk would update the mod to
BOOL Profile_IsLatest(LPCTSTR pszPath, LPCTSTR pszId, LPCTSTR pszVersion);

#endif  // _PROFILE_H
