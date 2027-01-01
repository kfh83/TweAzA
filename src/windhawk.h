//---------------------------------------------------------------------------
// The Windhawk that is installed on this computer
//---------------------------------------------------------------------------
#ifndef _WINDHAWK_H
#define _WINDHAWK_H

#include "modsrc.h"
#include "setval.h"

enum
{
    WHS_NOTINSTALLED = 0,
    WHS_STOPPED,
    WHS_RUNNING
};

// WHS_* value for the service, which is what loads the engine into processes
int Windhawk_GetStatus();

// Puts the installed mods in g_library.  They belong to us, so g_library has to
// go away before Windhawk_Terminate.
void Windhawk_LoadMods();
void Windhawk_Terminate();

// The same for one mod, if it is installed.  Only for g_library.ReloadMod.
void Windhawk_LoadMod(LPCTSTR pszId);

// The same for the ones that are not in g_library yet
void Windhawk_LoadNewMods();

// Whether another program has changed the mod since we have loaded it, or has
// removed it
BOOL Windhawk_HasChanged(const MODINFO *pmod);

// hwnd gets uMsg once, as soon as somebody changes a mod.  That includes us.
// Call it again to get the next one.  FALSE if there is nothing to watch, because
// there has never been a mod.
BOOL Windhawk_Watch(HWND hwnd, UINT uMsg);

//
// These change an installed mod.  The engine notices that by itself, there is no
// need to restart anything.  g_library calls them, everybody else goes through
// that.
//
// The two with settings only write what is different between psvOld and psvNew.
// Another program may have changed the rest in the meantime.
//
// Removing a mod deletes everything that belongs to it.  The source code of a
// local mod may be the only copy, so that goes to the Recycle Bin.  It is not an
// error if the mod is gone already.
//
// returns:
//      an error code, or ERROR_SUCCESS.  ERROR_ACCESS_DENIED if we are not
//      running as an administrator, and ERROR_FILE_NOT_FOUND if the mod is gone.
//
LONG Windhawk_EnableMod(const MODINFO *pmod, BOOL fEnable);
LONG Windhawk_SaveSettings(const MODINFO *pmod, const SETTINGVALUE *psvOld, const SETTINGVALUE *psvNew);
LONG Windhawk_SaveAdvanced(const MODINFO *pmod, const SETTINGVALUE *psvOld, const SETTINGVALUE *psvNew);

// For changes that pmod->pSettings has no place for, because a list has other elements
// now.  This replaces everything that the user has set.  Load the mod again after it.
LONG Windhawk_ReplaceSettings(const MODINFO *pmod, const CStoredValues *pstore);

// What is saved right now, for the function above
void Windhawk_ReadSettings(const MODINFO *pmod, CStoredValues *pstore);

LONG Windhawk_RemoveMod(LPCTSTR pszId);

// Whether Windhawk itself looks for updates of the mod.  Only for Windhawk_IsVersion2.
LONG Windhawk_HoldMod(const MODINFO *pmod, BOOL fHold);

//---------------------------------------------------------------------------
// The options of Windhawk itself
//---------------------------------------------------------------------------
enum
{
    WHO_APP = 0,                    // its window and tray icon
    WHO_ENGINE                      // what gets loaded into processes
};

// FALSE if nothing is saved for it, *pi doesn't change then
BOOL Windhawk_ReadOption(int iGroup, LPCTSTR pszName, int *pi);
LONG Windhawk_WriteOption(int iGroup, LPCTSTR pszName, int i);

// For text.  A list has one name on every line, the characters that can't be in
// a path are left out.  Free it with LocalFree.
LPTSTR Windhawk_ReadOptionNames(int iGroup, LPCTSTR pszName);
LONG Windhawk_WriteOptionNames(int iGroup, LPCTSTR pszName, LPCTSTR pszLines);

// For the next time that somebody runs the setup program
void Windhawk_SetSetupLanguage(WORD wLanguage);

// FALSE if that doesn't work.  Our own setup program doesn't create any of the tasks, so it
// is fine if there is no such task.
BOOL Windhawk_EnableTask(LPCTSTR pszTask, BOOL fEnable);

// Call this after changing something.  Some options need a restart, that also
// unloads all of the mods for a moment.
void Windhawk_ApplyOptions(BOOL fRestart);

//---------------------------------------------------------------------------
// Where things are.  All of the strings have room for MAX_PATH characters.
//---------------------------------------------------------------------------

// FALSE if there is no compiler
BOOL Windhawk_GetCompiler(LPTSTR pszCompiler, LPTSTR pszEngine);

// windhawk-cli.exe, which is there since Windhawk 2.0.  FALSE and an empty string if it
// isn't.
BOOL Windhawk_GetCommandLine(LPTSTR pszPath);

// For compiled mods.  Creates the folder, and returns an error code.
LONG Windhawk_GetModsFolder(LPCTSTR pszFolder, LPTSTR pszPath, int cchPath);

// The source code of a mod.  FALSE if there is no Windhawk.
BOOL Windhawk_GetSourcePath(LPCTSTR pszId, LPTSTR pszPath);

// Where Windhawk keeps the changes to local mods that are not compiled yet.  The
// file names are the ids without SZ_LOCALPREFIX.
BOOL Windhawk_GetDraftsFolder(LPTSTR pszPath);

//---------------------------------------------------------------------------
// Installing.  This doesn't tell g_library about it.
//---------------------------------------------------------------------------
#define MAX_BINARIES        3

typedef struct tagMODBINARY
{
    LPCTSTR pszFolder;              // "32", "64" or "arm64"
    char    *pch;
    UINT    cch;
} MODBINARY;

// Fills in the folders that need a compiled mod on this computer, at most
// MAX_BINARIES.  Returns how many of them there are, 0 if the mod can't run
// here.  The architectures have a | between them, NULL is for a mod that doesn't
// say anything.
int Windhawk_GetFolders(LPCTSTR pszArchitectures, LPCTSTR *ppszFolders);

// Whether Windhawk is at least this version.  Also if we can't find out.
BOOL Windhawk_IsVersion(LPCTSTR pszVersion);

// Whether it is 2.0 or newer.  Not if we can't find out.
BOOL Windhawk_IsVersion2();

// FALSE if there is no Windhawk.  This is the one of the program itself.
#define CWINDHAWKVERSION    3
BOOL Windhawk_GetVersion(int *prgiVersion);

//
// Also replaces an older version of the mod, that keeps its settings and stays
// off if it was.  The id and the version become a part of file names, the
// version has to be checked before.
//
// pszOldId is the id that a local mod had before, or NULL.  It takes over
// everything from that one.
//
// The older version of a local mod may be the only copy of its source code.  It
// goes to the Recycle Bin if fRecycle is TRUE.
//
// returns:
//      an error code, nothing has been installed then.  ERROR_INVALID_DATA if the
//      settings of the mod make no sense.
//
LONG Windhawk_InstallMod(const MODSOURCE *pms, LPCTSTR pszVersion, const MODBINARY *prgmb, int cmb,
                         LPCTSTR pszOldId, BOOL fRecycle);

#endif  // _WINDHAWK_H
