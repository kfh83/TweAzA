//
//  The installed mods, and the modpacks that are made of them.
//
//  A modpack is a list of mods, with a copy of their settings.  Every mod only
//  has one set of settings that is in use, and that is the one in LIBRARYMOD.
//  The copy in the modpack does nothing until UsePackSettings.
//
//  Installing a mod is up to CInstaller, which calls ReloadMod afterwards.
//
//  Mods that are not installed stay in the modpack, on a list of their own.
//  They move to the other one when they are added to the library.
//
//  A modpack doesn't remember whether it is on, that depends on how many of its
//  mods are enabled.  It is modified if the settings of its mods are not the
//  same as its copy.  A mod can be in more than one modpack, so turning one of
//  them on or off may change the others too.
//
//  The id of a modpack stays the same when it gets another name or version, and it is
//  in the file for somebody else too.  That is how we know that a file has another
//  version of a modpack that is already here, see UpgradePack.
//
//  Everybody who changes the library does it through g_library.  The frame gets
//  FM_LIBRARYCHANGED after every change, and tells the views about it.
//
//  What Windhawk knows about a mod is saved right away: whether it is enabled,
//  and both kinds of settings.  Removing a mod also removes it from Windhawk.
//  If that doesn't work the mod stays the way it was, and the frame gets
//  FM_SAVEFAILED.  The modpacks are saved right away too, see packfile.h.
//
#ifndef _LIBRARY_H
#define _LIBRARY_H

#include "mod.h"
#include "modsrc.h"
#include "setval.h"

#define FM_LIBRARYCHANGED   (WM_APP + 4)
#define FM_SAVEFAILED       (WM_APP + 7)    // posted, wParam = error code, lParam = TRUE for modpacks
#define FM_PACKSFAILED      (WM_APP + 8)    // posted, wParam = error code from loading them

typedef struct tagLIBRARYMOD
{
    const MODINFO *pmod;
    BOOL    fEnabled;               // never if Windhawk has blocked it
    BOOL    fHeld;                  // the user doesn't want to update it
    SETTINGVALUE *psv;
    SETTINGVALUE *psvAdvanced;      // see advanced.h.  Modpacks don't have these.
} LIBRARYMOD;

typedef struct tagPACKMOD
{
    LPTSTR  pszId;
    LPTSTR  pszTitle;
    CStoredValues store;            // the settings that belong to the modpack

    // The source code of a local mod from somebody else, no pszId.  pch is NULL for
    // all others.  This is only for installing it, we don't save it.
    MODSOURCE src;

    // Only if the mod is installed.  psv has one value for every setting of the
    // mod.  If the modpack doesn't have a setting, because that is new in the
    // mod, this is the same value that the mod has.
    const MODINFO *pmod;
    SETTINGVALUE *psv;
} PACKMOD;

// Version of a modpack that doesn't say anything else
#define SZ_FIRSTPACKVERSION TEXT("1.0")     // NO Localize

// n.b. all of the text can be from somebody else.  There are no line breaks in it, see
// Pack_CleanText.
typedef struct tagMODPACK
{
    TCHAR   szId[80];               // a GUID, but don't count on that
    TCHAR   szName[80];
    TCHAR   szAuthor[80];           // may be empty
    TCHAR   szVersion[40];
    TCHAR   szDescription[512];     // may be empty
    HDPA    hdpaMods;               // PACKMOD *, the ones that are installed
    HDPA    hdpaMissing;            // PACKMOD *, all others
} MODPACK;

// Both return NULL if we are out of memory.  Freeing NULL is fine.
PACKMOD *PackMod_Create(LPCTSTR pszId, LPCTSTR pszTitle);
void PackMod_Free(PACKMOD *ppm);
MODPACK *Pack_Create(LPCTSTR pszName);
void Pack_Free(MODPACK *ppack);

// Turns line breaks, and everything else that could make a text look like something it
// isn't, into spaces.  Also takes out the spaces at both ends.
void Pack_CleanText(LPTSTR psz);

// Index in one of the two lists, or -1
int Pack_FindMod(HDPA hdpaMods, LPCTSTR pszId);

class CLibrary
{
public:
    CLibrary();

    BOOL Initialize();
    void Terminate();
    void SetNotify(HWND hwndNotify);

    // Call this before adding the mods.  Their settings depend on what is in
    // the modpacks, see GetPackKeys.
    void LoadPacks();

    // Whether anything has been changed that will be gone after we close
    BOOL IsModified() const { return _fPacksModified; }

    // *** Mods, sorted by title ***
    int GetModCount() const { return DPA_GetPtrCount(_hdpaMods); }
    const LIBRARYMOD *GetMod(int iMod) const { return (const LIBRARYMOD *)DPA_GetPtr(_hdpaMods, iMod); }
    int GetEnabledCount() const;
    int FindMod(const MODINFO *pmod) const { return FindId(pmod->pszId); }
    int FindId(LPCTSTR pszId) const;        // -1 if it isn't installed
    void AddMod(const MODINFO *pmod, BOOL fEnabled, SETTINGVALUE *psv, SETTINGVALUE *psvAdvanced);

    // Call this when a mod has been installed, also for another version of it
    void ReloadMod(LPCTSTR pszId);

    // Call this when another program may have changed something.  Most of the
    // mods stay the way they are.
    void ReloadChanged();
    void RemoveMod(int iMod);

    // This does nothing for a mod that Windhawk has blocked
    void EnableMod(int iMod, BOOL fEnable);

    // A mod that is held never has an update.  Installing another version is still
    // possible, that one is held then.
    void HoldMod(int iMod, BOOL fHold);
    BOOL HasUpdate(int iMod) const;
    BOOL SetModValues(int iMod, const SETTINGVALUE *psv);

    // The same with the values the way that Windhawk saves them.  fNewLists is for other
    // elements in a list, the mod gets another MODINFO then.
    BOOL SetModStore(int iMod, const CStoredValues *pstore, BOOL fNewLists);
    BOOL SetModAdvanced(int iMod, const SETTINGVALUE *psv);

    // *** Modpacks ***
    int GetPackCount() const { return DPA_GetPtrCount(_hdpaPacks); }
    const MODPACK *GetPack(int iPack) const { return (const MODPACK *)DPA_GetPtr(_hdpaPacks, iPack); }
    int GetPackModCount(int iPack) const { return DPA_GetPtrCount(GetPack(iPack)->hdpaMods); }
    const PACKMOD *GetPackMod(int iPack, int iInPack) const { return (const PACKMOD *)DPA_GetPtr(GetPack(iPack)->hdpaMods, iInPack); }
    int GetPackEnabledCount(int iPack) const;
    int GetPackModifiedCount(int iPack) const;
    BOOL IsPackModModified(int iPack, int iInPack) const;
    BOOL IsInPack(int iPack, const MODINFO *pmod) const { return Pack_FindMod(GetPack(iPack)->hdpaMods, pmod->pszId) >= 0; }
    int GetMissingCount(int iPack) const { return DPA_GetPtrCount(GetPack(iPack)->hdpaMissing); }
    const PACKMOD *GetMissing(int iPack, int iMissing) const { return (const PACKMOD *)DPA_GetPtr(GetPack(iPack)->hdpaMissing, iMissing); }
    void RemoveMissing(int iPack, int iMissing);

    // Adds all of the settings that modpacks have for a mod that isn't installed
    // yet.  Only the keys mean something.
    void GetPackKeys(LPCTSTR pszId, CStoredValues *pstore) const;
    int SavePack(int iPack, LPCTSTR pszName, LPCTSTR pszAuthor, LPCTSTR pszVersion,
                 LPCTSTR pszDescription, HDPA hdpaMods);

    // Index of the one with this id, or -1
    int FindPack(LPCTSTR pszId) const;

    // For one from somebody else, with all of its mods in hdpaMissing.  This takes
    // over ppack.  Returns its index, or -1 if we are out of memory.  If there is one
    // with the same id, this one gets another id.
    int AddPack(MODPACK *ppack);

    // The same, but it takes the place of iPack.  No mods are removed, and their
    // settings stay the same until UsePackSettings.
    void UpgradePack(int iPack, MODPACK *ppack);
    void SetInPack(int iPack, const MODINFO *pmod, BOOL fInPack);
    void DeletePack(int iPack);
    void EnablePack(int iPack, BOOL fEnable);
    void EnableOnlyPack(int iPack);
    BOOL UsePackSettings(int iPack);
    void UpdatePack(int iPack);

protected:
    LIBRARYMOD *_GetMod(int iMod) { return (LIBRARYMOD *)DPA_GetPtr(_hdpaMods, iMod); }
    static BOOL _ReplaceValues(int cSettings, SETTINGVALUE **ppsv, const SETTINGVALUE *psvFrom);
    static void _FreeMod(LIBRARYMOD *plm);
    static BOOL _FillPackValues(PACKMOD *ppm, const SETTINGVALUE *psvMod);
    static BOOL _CopyToPack(PACKMOD *ppm, const SETTINGVALUE *psvMod);
    PACKMOD *_CreatePackMod(const MODINFO *pmod);
    void _InstallInPacks(const LIBRARYMOD *plm);
    void _SavePacks();
    LONG _EnableMod(LIBRARYMOD *plm, BOOL fEnable);
    LONG _SetValues(LIBRARYMOD *plm, const SETTINGVALUE *psv);
    LONG _SetAdvanced(LIBRARYMOD *plm, const SETTINGVALUE *psv);
    BOOL _CheckSaved(LONG lRet);
    BOOL _HasPackName(const MODPACK *ppack) const;
    void _MakeNameUnique(MODPACK *ppack);
    void _ReloadPackMods(int iPack);
    void _TakeOut(int iMod);
    void _Notify();

    HDPA        _hdpaMods;          // LIBRARYMOD *
    HDPA        _hdpaPacks;         // MODPACK *
    HWND        _hwndNotify;
    BOOL        _fPacksModified;    // the last time that we tried to save them has failed
    LONG        _lPacksError;       // from loading them
};

extern CLibrary g_library;

#endif  // _LIBRARY_H
