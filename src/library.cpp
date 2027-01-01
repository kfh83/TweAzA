#include "precomp.h"
#include "library.h"
#include "advanced.h"
#include "catalog.h"
#include "packfile.h"
#include "util.h"
#include "windhawk.h"

#define CLIBRARYGROW        16

CLibrary g_library;

//****************************************************************************
//
//  MODPACK
//

PACKMOD *PackMod_Create(LPCTSTR pszId, LPCTSTR pszTitle)
{
    PACKMOD *ppm = (PACKMOD *)LocalAlloc(LPTR, sizeof(*ppm));
    if (ppm)
    {
        ppm->pszId    = StrDup(pszId);
        ppm->pszTitle = StrDup(pszTitle);
        if (!ppm->pszId || !ppm->pszTitle)
        {
            PackMod_Free(ppm);
            ppm = NULL;
        }
    }
    return ppm;
}

void PackMod_Free(PACKMOD *ppm)
{
    if (ppm)
    {
        LocalFree(ppm->pszId);
        LocalFree(ppm->pszTitle);
        LocalFree(ppm->src.pch);
        LocalFree(ppm->psv);
        ppm->store.Clear();
        LocalFree(ppm);
    }
}

static void _FreePackMods(HDPA hdpaMods)
{
    if (hdpaMods)
    {
        for (int i = DPA_GetPtrCount(hdpaMods) - 1; i >= 0; i--)
        {
            PackMod_Free((PACKMOD *)DPA_DeletePtr(hdpaMods, i));
        }
        DPA_Destroy(hdpaMods);
    }
}

MODPACK *Pack_Create(LPCTSTR pszName)
{
    MODPACK *ppack = (MODPACK *)LocalAlloc(LPTR, sizeof(*ppack));
    if (ppack)
    {
        StrCpyN(ppack->szName, pszName, ARRAYSIZE(ppack->szName));
        StrCpyN(ppack->szVersion, SZ_FIRSTPACKVERSION, ARRAYSIZE(ppack->szVersion));
        ppack->hdpaMods    = DPA_Create(CLIBRARYGROW);
        ppack->hdpaMissing = DPA_Create(CLIBRARYGROW);
        if (!ppack->hdpaMods || !ppack->hdpaMissing)
        {
            Pack_Free(ppack);
            ppack = NULL;
        }
    }
    return ppack;
}

void Pack_Free(MODPACK *ppack)
{
    if (ppack)
    {
        _FreePackMods(ppack->hdpaMods);
        _FreePackMods(ppack->hdpaMissing);
        LocalFree(ppack);
    }
}

// If this doesn't work there is no id, and the modpack can't be upgraded
static void _CreatePackId(MODPACK *ppack)
{
    GUID guid;
    WCHAR wszGuid[40];
    ppack->szId[0] = TEXT('\0');
    if (SUCCEEDED(CoCreateGuid(&guid)) && StringFromGUID2(guid, wszGuid, ARRAYSIZE(wszGuid)))
    {
        StrCpyN(ppack->szId, wszGuid, ARRAYSIZE(ppack->szId));
        StrTrim(ppack->szId, TEXT("{}"));
    }
}

// n.b. the last two ranges are line separators and everything that changes the
// direction of the text
static BOOL _IsControl(TCHAR ch)
{
    return ch < TEXT(' ') || (ch >= 0x7F && ch < 0xA0) ||
           (ch >= 0x2028 && ch <= 0x202E) || (ch >= 0x2066 && ch <= 0x2069);
}

void Pack_CleanText(LPTSTR psz)
{
    LPTSTR pszTo = psz;
    for (LPCTSTR pszFrom = psz; *pszFrom; pszFrom++)
    {
        if (!_IsControl(*pszFrom))
        {
            *pszTo++ = *pszFrom;
        }
        else if (pszTo > psz && pszTo[-1] != TEXT(' '))
        {
            *pszTo++ = TEXT(' ');
        }
    }
    *pszTo = TEXT('\0');
    StrTrim(psz, TEXT(" "));
}

int Pack_FindMod(HDPA hdpaMods, LPCTSTR pszId)
{
    for (int i = DPA_GetPtrCount(hdpaMods) - 1; i >= 0; i--)
    {
        if (StrCmp(((const PACKMOD *)DPA_GetPtr(hdpaMods, i))->pszId, pszId) == 0)
        {
            return i;
        }
    }
    return -1;
}

//****************************************************************************
//
//  CLibrary
//

CLibrary::CLibrary() : _hdpaMods(NULL), _hdpaPacks(NULL), _hwndNotify(NULL),
                       _fPacksModified(FALSE), _lPacksError(ERROR_SUCCESS)
{
}

BOOL CLibrary::Initialize()
{
    _hdpaMods = DPA_Create(CLIBRARYGROW);
    _hdpaPacks = DPA_Create(CLIBRARYGROW);
    return _hdpaMods && _hdpaPacks;
}

void CLibrary::Terminate()
{
    if (_hdpaPacks)
    {
        for (int i = GetPackCount() - 1; i >= 0; i--)
        {
            Pack_Free((MODPACK *)DPA_DeletePtr(_hdpaPacks, i));
        }
        DPA_Destroy(_hdpaPacks);
        _hdpaPacks = NULL;
    }

    if (_hdpaMods)
    {
        for (int i = GetModCount() - 1; i >= 0; i--)
        {
            _FreeMod((LIBRARYMOD *)DPA_DeletePtr(_hdpaMods, i));
        }
        DPA_Destroy(_hdpaMods);
        _hdpaMods = NULL;
    }
}

void CLibrary::_FreeMod(LIBRARYMOD *plm)
{
    LocalFree(plm->psv);
    LocalFree(plm->psvAdvanced);
    LocalFree(plm);
}

// Replaces *ppsv with a copy of psvFrom.  If we are out of memory it stays the
// way it is.
BOOL CLibrary::_ReplaceValues(int cSettings, SETTINGVALUE **ppsv, const SETTINGVALUE *psvFrom)
{
    SETTINGVALUE *psv;
    BOOL fRet = SettingValues_Create(cSettings, psvFrom, &psv);
    if (fRet)
    {
        LocalFree(*ppsv);
        *ppsv = psv;
    }
    return fRet;
}

void CLibrary::SetNotify(HWND hwndNotify)
{
    _hwndNotify = hwndNotify;
    if (_lPacksError != ERROR_SUCCESS)
    {
        PostMessage(hwndNotify, FM_PACKSFAILED, _lPacksError, 0);
    }
}

void CLibrary::_Notify()
{
    if (_hwndNotify)
    {
        SendMessage(_hwndNotify, FM_LIBRARYCHANGED, 0, 0);
    }
}

// n.b. the message is posted, we could be in the middle of a notification from
// a control that doesn't expect a dialog
BOOL CLibrary::_CheckSaved(LONG lRet)
{
    if (lRet != ERROR_SUCCESS && _hwndNotify)
    {
        PostMessage(_hwndNotify, FM_SAVEFAILED, lRet, 0);
    }
    return lRet == ERROR_SUCCESS;
}

// *** Mods ***

int CLibrary::GetEnabledCount() const
{
    int cEnabled = 0;
    for (int i = 0; i < GetModCount(); i++)
    {
        if (GetMod(i)->fEnabled)
        {
            cEnabled++;
        }
    }
    return cEnabled;
}

int CLibrary::FindId(LPCTSTR pszId) const
{
    for (int i = 0; i < GetModCount(); i++)
    {
        if (StrCmp(GetMod(i)->pmod->pszId, pszId) == 0)
        {
            return i;
        }
    }
    return -1;
}

// Takes over both kinds of values, no matter whether this works out.  If one of
// them is NULL, the mod starts out with nothing set.
void CLibrary::AddMod(const MODINFO *pmod, BOOL fEnabled, SETTINGVALUE *psv, SETTINGVALUE *psvAdvanced)
{
    LIBRARYMOD *plm = (FindMod(pmod) < 0) ? (LIBRARYMOD *)LocalAlloc(LPTR, sizeof(*plm)) : NULL;
    if (!plm)
    {
        LocalFree(psv);
        LocalFree(psvAdvanced);
    }
    else
    {
        plm->pmod        = pmod;
        plm->fEnabled    = fEnabled;
        plm->fHeld       = UserOption_IsModHeld(pmod->pszId) ||
                           (pmod->pszNoUpdates && StrCmp(pmod->pszNoUpdates, SZ_NOUPDATES) == 0);
        plm->psv         = psv;
        plm->psvAdvanced = psvAdvanced;

        int iMod = 0;
        while (iMod < GetModCount() && lstrcmpi(GetMod(iMod)->pmod->pszTitle, pmod->pszTitle) < 0)
        {
            iMod++;
        }

        if ((plm->psv || SettingValues_Create(pmod->cSettings, NULL, &plm->psv)) &&
            (plm->psvAdvanced || SettingValues_Create(ADV_MAX, NULL, &plm->psvAdvanced)) &&
            DPA_InsertPtr(_hdpaMods, iMod, plm) >= 0)
        {
            _InstallInPacks(plm);
            _Notify();
        }
        else
        {
            _FreeMod(plm);
        }
    }
}

void CLibrary::RemoveMod(int iMod)
{
    if (GetMod(iMod) && _CheckSaved(Windhawk_RemoveMod(GetMod(iMod)->pmod->pszId)))
    {
        // Nobody would remember that if it gets installed again
        UserOption_HoldMod(GetMod(iMod)->pmod->pszId, FALSE);
        _TakeOut(iMod);
        _Notify();
    }
}

void CLibrary::ReloadMod(LPCTSTR pszId)
{
    // n.b. the old one has to go first, for GetPackKeys.  Adding the new one
    // notifies everybody.
    _TakeOut(FindId(pszId));
    Windhawk_LoadMod(pszId);
    if (FindId(pszId) < 0)
    {
        _Notify();
    }
}

// n.b. ReloadMod may put a mod somewhere else, if its title has changed.  It
// doesn't matter if we come by it again.
void CLibrary::ReloadChanged()
{
    for (int i = GetModCount() - 1; i >= 0; i--)
    {
        const LIBRARYMOD *plm = GetMod(i);
        if (plm && Windhawk_HasChanged(plm->pmod))
        {
            ReloadMod(plm->pmod->pszId);
        }
    }
    Windhawk_LoadNewMods();
}

// The mod stays in the modpacks, it is only not installed anymore.  Nobody gets
// to know about it before the caller is done.
void CLibrary::_TakeOut(int iMod)
{
    LIBRARYMOD *plm = (LIBRARYMOD *)DPA_DeletePtr(_hdpaMods, iMod);
    if (plm)
    {
        for (int i = 0; i < GetPackCount(); i++)
        {
            const MODPACK *ppack = GetPack(i);
            PACKMOD *ppm = (PACKMOD *)DPA_DeletePtr(ppack->hdpaMods,
                                                    Pack_FindMod(ppack->hdpaMods, plm->pmod->pszId));
            if (ppm)
            {
                LocalFree(ppm->psv);
                ppm->psv  = NULL;
                ppm->pmod = NULL;
                if (DPA_AppendPtr(ppack->hdpaMissing, ppm) < 0)
                {
                    PackMod_Free(ppm);
                }
            }
        }

        _FreeMod(plm);
    }
}

// returns:
//      an error code from Windhawk_Xxx, the mod hasn't changed then.  The same
//      goes for the next two.
LONG CLibrary::_EnableMod(LIBRARYMOD *plm, BOOL fEnable)
{
    LONG lRet = ERROR_SUCCESS;
    if (plm->fEnabled != fEnable && !plm->pmod->pszBlocked)
    {
        lRet = Windhawk_EnableMod(plm->pmod, fEnable);
        if (lRet == ERROR_SUCCESS)
        {
            plm->fEnabled = fEnable;
        }
    }
    return lRet;
}

LONG CLibrary::_SetValues(LIBRARYMOD *plm, const SETTINGVALUE *psv)
{
    LONG lRet = Windhawk_SaveSettings(plm->pmod, plm->psv, psv);
    if (lRet == ERROR_SUCCESS && !_ReplaceValues(plm->pmod->cSettings, &plm->psv, psv))
    {
        lRet = ERROR_OUTOFMEMORY;
    }

    // What the modpacks don't know about goes along with the mod
    // n.b. psv may belong to one of them, so it is not good for anything now
    for (int i = 0; i < GetPackCount() && lRet == ERROR_SUCCESS; i++)
    {
        const MODPACK *ppack = GetPack(i);
        int iInPack = Pack_FindMod(ppack->hdpaMods, plm->pmod->pszId);
        if (iInPack >= 0)
        {
            _FillPackValues((PACKMOD *)DPA_GetPtr(ppack->hdpaMods, iInPack), plm->psv);
        }
    }
    return lRet;
}

LONG CLibrary::_SetAdvanced(LIBRARYMOD *plm, const SETTINGVALUE *psv)
{
    LONG lRet = Windhawk_SaveAdvanced(plm->pmod, plm->psvAdvanced, psv);
    if (lRet == ERROR_SUCCESS && !_ReplaceValues(ADV_MAX, &plm->psvAdvanced, psv))
    {
        lRet = ERROR_OUTOFMEMORY;
    }
    return lRet;
}

void CLibrary::EnableMod(int iMod, BOOL fEnable)
{
    LIBRARYMOD *plm = _GetMod(iMod);
    if (plm && plm->fEnabled != fEnable)
    {
        _CheckSaved(_EnableMod(plm, fEnable));

        // Even if it didn't work, somebody has to put the check box back
        _Notify();
    }
}

void CLibrary::HoldMod(int iMod, BOOL fHold)
{
    LIBRARYMOD *plm = _GetMod(iMod);
    if (!plm || plm->fHeld == fHold)
    {
        return;
    }

    // Since 2.0 Windhawk can do this too, and then it doesn't ask the user either.  Our
    // own option may still be there from before that.
    LPCTSTR pszId = plm->pmod->pszId;
    BOOL fWindhawk = Windhawk_IsVersion2();
    LONG lRet = fWindhawk ? Windhawk_HoldMod(plm->pmod, fHold) : ERROR_SUCCESS;
    if (lRet == ERROR_SUCCESS && !(fWindhawk && fHold))
    {
        lRet = UserOption_HoldMod(pszId, fHold);
    }
    if (_CheckSaved(lRet))
    {
        if (fWindhawk)
        {
            ReloadMod(pszId);       // for pszNoUpdates.  n.b. plm is gone after this
        }
        else
        {
            plm->fHeld = fHold;
            _Notify();
        }
    }
}

// Whether the user has told Windhawk that he doesn't want to have this version
static BOOL _IsVersionSkipped(const MODINFO *pmod)
{
    LPCTSTR psz = pmod->pszNoUpdates;
    const MODINFO *pmodNew = (psz && psz[0] == CH_SKIPVERSION) ? g_catalog.Find(pmod->pszId) : NULL;
    return pmodNew && StrCmp(psz + 1, pmodNew->pszVersion) == 0;
}

BOOL CLibrary::HasUpdate(int iMod) const
{
    const LIBRARYMOD *plm = GetMod(iMod);
    return !plm->fHeld && !_IsVersionSkipped(plm->pmod) && g_catalog.HasUpdate(plm->pmod);
}

BOOL CLibrary::SetModValues(int iMod, const SETTINGVALUE *psv)
{
    LIBRARYMOD *plm = _GetMod(iMod);
    BOOL fRet = plm && _CheckSaved(_SetValues(plm, psv));
    if (fRet)
    {
        _Notify();
    }
    return fRet;
}

BOOL CLibrary::SetModStore(int iMod, const CStoredValues *pstore, BOOL fNewLists)
{
    LIBRARYMOD *plm = _GetMod(iMod);
    if (!plm)
    {
        return FALSE;
    }

    const MODINFO *pmod = plm->pmod;
    if (fNewLists)
    {
        // n.b. plm is gone after this, but not pmod
        BOOL fSaved = _CheckSaved(Windhawk_ReplaceSettings(pmod, pstore));
        if (fSaved)
        {
            ReloadMod(pmod->pszId);
        }
        return fSaved;
    }

    SETTINGVALUE *psv;
    BOOL fRet = SettingValues_Create(pmod->cSettings, plm->psv, &psv);
    if (fRet)
    {
        for (int i = 0; i < pmod->cSettings; i++)
        {
            SettingValue_Read(&pmod->pSettings[i], pstore, &psv[i]);
        }
        fRet = SetModValues(iMod, psv);
        LocalFree(psv);
    }
    return fRet;
}

BOOL CLibrary::SetModAdvanced(int iMod, const SETTINGVALUE *psv)
{
    LIBRARYMOD *plm = _GetMod(iMod);
    BOOL fRet = plm && _CheckSaved(_SetAdvanced(plm, psv));
    if (fRet)
    {
        _Notify();
    }
    return fRet;
}

// *** Modpacks ***

void CLibrary::LoadPacks()
{
    _lPacksError = PackFile_Load(_hdpaPacks);

    // The ones from an older version don't have an id.  Save it right away, somebody
    // could get a file with it.
    BOOL fNewIds = FALSE;
    for (int i = 0; i < GetPackCount(); i++)
    {
        if (FindPack(GetPack(i)->szId) != i)
        {
            _CreatePackId((MODPACK *)DPA_GetPtr(_hdpaPacks, i));
            fNewIds = TRUE;
        }
    }
    if (fNewIds)
    {
        _SavePacks();
    }
}

// They stay in memory if this doesn't work, and the next change tries again
void CLibrary::_SavePacks()
{
    LONG lRet = PackFile_Save(_hdpaPacks);
    _fPacksModified = (lRet != ERROR_SUCCESS);
    if (_fPacksModified && _hwndNotify)
    {
        PostMessage(_hwndNotify, FM_SAVEFAILED, lRet, TRUE);
    }
}

void CLibrary::GetPackKeys(LPCTSTR pszId, CStoredValues *pstore) const
{
    for (int i = 0; i < GetPackCount(); i++)
    {
        int iMissing = Pack_FindMod(GetPack(i)->hdpaMissing, pszId);
        if (iMissing >= 0)
        {
            const CStoredValues *pstoreFrom = &GetMissing(i, iMissing)->store;
            for (int j = 0; j < pstoreFrom->GetCount(); j++)
            {
                pstore->Add(pstoreFrom->GetValue(j)->szKey, TEXT(""), FALSE);
            }
        }
    }
}

// Finds the mod in all of the modpacks where it has been missing so far
void CLibrary::_InstallInPacks(const LIBRARYMOD *plm)
{
    for (int i = 0; i < GetPackCount(); i++)
    {
        const MODPACK *ppack = GetPack(i);
        int iMissing = Pack_FindMod(ppack->hdpaMissing, plm->pmod->pszId);
        if (iMissing >= 0)
        {
            PACKMOD *ppm = (PACKMOD *)DPA_GetPtr(ppack->hdpaMissing, iMissing);
            ppm->pmod = plm->pmod;

            // If there is no memory for it, it is just still missing
            if (_FillPackValues(ppm, plm->psv) && DPA_AppendPtr(ppack->hdpaMods, ppm) >= 0)
            {
                DPA_DeletePtr(ppack->hdpaMissing, iMissing);
            }
            else
            {
                ppm->pmod = NULL;
            }
        }
    }
}

void CLibrary::RemoveMissing(int iPack, int iMissing)
{
    PackMod_Free((PACKMOD *)DPA_DeletePtr(GetPack(iPack)->hdpaMissing, iMissing));
    _SavePacks();
    _Notify();
}

int CLibrary::GetPackEnabledCount(int iPack) const
{
    int cEnabled = 0;
    for (int i = 0; i < GetPackModCount(iPack); i++)
    {
        if (GetMod(FindMod(GetPackMod(iPack, i)->pmod))->fEnabled)
        {
            cEnabled++;
        }
    }
    return cEnabled;
}

// Whether the mod has other settings than the copy in the modpack
BOOL CLibrary::IsPackModModified(int iPack, int iInPack) const
{
    const PACKMOD *ppm = GetPackMod(iPack, iInPack);
    return !SettingValues_AreEqual(ppm->pmod->pSettings, ppm->pmod->cSettings,
                                   ppm->psv, GetMod(FindMod(ppm->pmod))->psv);
}

int CLibrary::GetPackModifiedCount(int iPack) const
{
    int cModified = 0;
    for (int i = 0; i < GetPackModCount(iPack); i++)
    {
        if (IsPackModModified(iPack, i))
        {
            cModified++;
        }
    }
    return cModified;
}

//-----------------------------------------------------------------------------
// DESCRIPTION:  Makes ppm->psv out of ppm->store.  The file with the modpacks
//               may be older than the mod, or newer.
//
// PARAMETERS:   1. ppm - the mod in the modpack
//               2. psvMod - the settings that the mod has now, for everything
//                  that is not in the modpack
//
// RETURN:       FALSE if we are out of memory, nothing has changed then.
//-----------------------------------------------------------------------------
BOOL CLibrary::_FillPackValues(PACKMOD *ppm, const SETTINGVALUE *psvMod)
{
    SETTINGVALUE *psv;
    if (!SettingValues_Create(ppm->pmod->cSettings, psvMod, &psv))
    {
        return FALSE;
    }

    for (int i = 0; i < ppm->pmod->cSettings; i++)
    {
        const MODSETTING *pss = &ppm->pmod->pSettings[i];
        if (pss->pszKey && ppm->store.IsPastEnd(pss->pszKey))
        {
            // The mod has a longer list now.  The modpack does know about that
            // one, it says that there is nothing here.
            CStoredValues storeEmpty;
            storeEmpty.Add(pss->pszKey, pss->fNumber ? TEXT("0") : TEXT(""), pss->fNumber);
            ZeroMemory(&psv[i], sizeof(psv[i]));
            SettingValue_Read(pss, &storeEmpty, &psv[i]);
        }
        else
        {
            SettingValue_Read(pss, &ppm->store, &psv[i]);
        }
    }

    LocalFree(ppm->psv);
    ppm->psv = psv;
    return TRUE;
}

// Gives the settings that the mod has now to the modpack
BOOL CLibrary::_CopyToPack(PACKMOD *ppm, const SETTINGVALUE *psvMod)
{
    CStoredValues store;
    for (int i = 0; i < ppm->pmod->cSettings; i++)
    {
        // We don't have all of the value if it is read-only
        const MODSETTING *pss = &ppm->pmod->pSettings[i];
        if (!pss->fReadOnly && !SettingValue_Write(pss, &psvMod[i], &store))
        {
            return FALSE;
        }
    }

    // Maybe we only don't know which settings the mod has, so keep the old ones
    if (ppm->pmod->cSettings > 0)
    {
        ppm->store.TakeFrom(&store);
    }
    return _FillPackValues(ppm, psvMod);
}

// With a copy of the settings that the mod has now.  NULL if we are out of
// memory.
PACKMOD *CLibrary::_CreatePackMod(const MODINFO *pmod)
{
    PACKMOD *ppm = PackMod_Create(pmod->pszId, pmod->pszTitle);
    if (ppm)
    {
        ppm->pmod = pmod;
        if (!_CopyToPack(ppm, GetMod(FindMod(pmod))->psv))
        {
            PackMod_Free(ppm);
            ppm = NULL;
        }
    }
    return ppm;
}

//-----------------------------------------------------------------------------
// DESCRIPTION:  Changes a modpack, or adds a new one to the end of the list.
//               Mods that are new to it bring their settings along.  The ones
//               that have been there before keep the copy it already has.  This
//               doesn't touch the mods that are not installed.
//
// PARAMETERS:   1. iPack - the modpack to change, or -1 for a new one
//               2. pszName, pszAuthor, pszVersion, pszDescription - what the user
//                  has entered
//               3. hdpaMods - const MODINFO * of the mods that go into it.
//                  Still belongs to the caller afterwards.
//
// RETURN:       Index of the modpack, or -1 if we are out of memory.
//-----------------------------------------------------------------------------
int CLibrary::SavePack(int iPack, LPCTSTR pszName, LPCTSTR pszAuthor, LPCTSTR pszVersion,
                       LPCTSTR pszDescription, HDPA hdpaMods)
{
    HDPA hdpaNew = DPA_Create(CLIBRARYGROW);
    if (!hdpaNew)
    {
        return -1;
    }

    MODPACK *ppack = (MODPACK *)DPA_GetPtr(_hdpaPacks, iPack);
    if (!ppack)
    {
        ppack = Pack_Create(pszName);
        iPack = ppack ? DPA_AppendPtr(_hdpaPacks, ppack) : -1;
        if (iPack < 0)
        {
            Pack_Free(ppack);
            DPA_Destroy(hdpaNew);
            return -1;
        }
        _CreatePackId(ppack);
    }

    for (int i = 0; i < DPA_GetPtrCount(hdpaMods); i++)
    {
        const MODINFO *pmod = (const MODINFO *)DPA_GetPtr(hdpaMods, i);

        // n.b. deleting -1 returns NULL
        PACKMOD *ppm = (PACKMOD *)DPA_DeletePtr(ppack->hdpaMods,
                                                Pack_FindMod(ppack->hdpaMods, pmod->pszId));
        if (!ppm)
        {
            ppm = _CreatePackMod(pmod);
        }

        if (ppm && DPA_AppendPtr(hdpaNew, ppm) < 0)
        {
            PackMod_Free(ppm);
        }
    }

    // What is left in the old list are the mods that have been taken out
    _FreePackMods(ppack->hdpaMods);
    ppack->hdpaMods = hdpaNew;
    StrCpyN(ppack->szName, pszName, ARRAYSIZE(ppack->szName));
    StrCpyN(ppack->szAuthor, pszAuthor, ARRAYSIZE(ppack->szAuthor));
    StrCpyN(ppack->szVersion, pszVersion, ARRAYSIZE(ppack->szVersion));
    StrCpyN(ppack->szDescription, pszDescription, ARRAYSIZE(ppack->szDescription));

    _SavePacks();
    _Notify();
    return iPack;
}

int CLibrary::FindPack(LPCTSTR pszId) const
{
    for (int i = 0; i < GetPackCount() && pszId[0]; i++)
    {
        if (StrCmpI(GetPack(i)->szId, pszId) == 0)
        {
            return i;
        }
    }
    return -1;
}

// Whether another one has the same name
BOOL CLibrary::_HasPackName(const MODPACK *ppack) const
{
    for (int i = 0; i < GetPackCount(); i++)
    {
        if (GetPack(i) != ppack && StrCmpI(GetPack(i)->szName, ppack->szName) == 0)
        {
            return TRUE;
        }
    }
    return FALSE;
}

void CLibrary::_MakeNameUnique(MODPACK *ppack)
{
    TCHAR szName[ARRAYSIZE(ppack->szName)];
    StrCpyN(szName, ppack->szName, ARRAYSIZE(szName));
    for (int i = 2; _HasPackName(ppack); i++)
    {
        TCHAR szNumber[16];
        wnsprintf(szNumber, ARRAYSIZE(szNumber), TEXT(" (%d)"), i);
        StrCpyN(ppack->szName, szName, ARRAYSIZE(ppack->szName) - lstrlen(szNumber));
        StrCatBuff(ppack->szName, szNumber, ARRAYSIZE(ppack->szName));
    }
}

// For a modpack that has just come in.  How many settings a mod has depends on the
// modpacks, see GetPackKeys.  So the ones that are installed have to be loaded again,
// which also takes them off the list of missing ones.
void CLibrary::_ReloadPackMods(int iPack)
{
    for (int i = GetMissingCount(iPack) - 1; i >= 0; i--)
    {
        LPCTSTR pszId = GetMissing(iPack, i)->pszId;
        if (FindId(pszId) >= 0)
        {
            ReloadMod(pszId);
        }
    }
    _SavePacks();
    _Notify();
}

int CLibrary::AddPack(MODPACK *ppack)
{
    _MakeNameUnique(ppack);
    if (!ppack->szId[0] || FindPack(ppack->szId) >= 0)
    {
        _CreatePackId(ppack);
    }

    int iPack = DPA_AppendPtr(_hdpaPacks, ppack);
    if (iPack < 0)
    {
        Pack_Free(ppack);
        return -1;
    }
    _ReloadPackMods(iPack);
    return iPack;
}

void CLibrary::UpgradePack(int iPack, MODPACK *ppack)
{
    // n.b. the views know a modpack by its pointer, so that one has to stay.  Only what
    // is in there changes places.
    MODPACK *ppackOld = (MODPACK *)DPA_GetPtr(_hdpaPacks, iPack);
    MODPACK packTemp = *ppackOld;
    *ppackOld = *ppack;
    *ppack = packTemp;
    Pack_Free(ppack);

    _MakeNameUnique(ppackOld);
    _ReloadPackMods(iPack);
}

// Adds one mod to a modpack, or takes it out
void CLibrary::SetInPack(int iPack, const MODINFO *pmod, BOOL fInPack)
{
    HDPA hdpaMods = GetPack(iPack)->hdpaMods;
    int iInPack = Pack_FindMod(hdpaMods, pmod->pszId);

    if (fInPack && iInPack < 0)
    {
        PACKMOD *ppm = _CreatePackMod(pmod);
        if (ppm && DPA_AppendPtr(hdpaMods, ppm) < 0)
        {
            PackMod_Free(ppm);
        }
        _SavePacks();
        _Notify();
    }
    else if (!fInPack && iInPack >= 0)
    {
        PackMod_Free((PACKMOD *)DPA_DeletePtr(hdpaMods, iInPack));
        _SavePacks();
        _Notify();
    }
}

void CLibrary::DeletePack(int iPack)
{
    MODPACK *ppack = (MODPACK *)DPA_DeletePtr(_hdpaPacks, iPack);
    if (ppack)
    {
        Pack_Free(ppack);
        _SavePacks();
        _Notify();
    }
}

// Turns all of the mods in it on or off.  This doesn't touch their settings.
// n.b. all of these stop at the first mod that can't be saved, the next one
// would most likely fail for the same reason
void CLibrary::EnablePack(int iPack, BOOL fEnable)
{
    LONG lRet = ERROR_SUCCESS;
    for (int i = 0; i < GetPackModCount(iPack) && lRet == ERROR_SUCCESS; i++)
    {
        lRet = _EnableMod(_GetMod(FindMod(GetPackMod(iPack, i)->pmod)), fEnable);
    }
    _CheckSaved(lRet);
    _Notify();
}

// Turns the mods in it on, and all of the others off
void CLibrary::EnableOnlyPack(int iPack)
{
    LONG lRet = ERROR_SUCCESS;
    for (int i = 0; i < GetModCount() && lRet == ERROR_SUCCESS; i++)
    {
        lRet = _EnableMod(_GetMod(i), IsInPack(iPack, GetMod(i)->pmod));
    }
    _CheckSaved(lRet);
    _Notify();
}

// Gives the settings in the modpack to its mods
BOOL CLibrary::UsePackSettings(int iPack)
{
    LONG lRet = ERROR_SUCCESS;
    for (int i = 0; i < GetPackModCount(iPack) && lRet == ERROR_SUCCESS; i++)
    {
        const PACKMOD *ppm = GetPackMod(iPack, i);
        lRet = _SetValues(_GetMod(FindMod(ppm->pmod)), ppm->psv);
    }
    _Notify();
    return _CheckSaved(lRet);
}

// The other way around, saves the settings of its mods in the modpack
void CLibrary::UpdatePack(int iPack)
{
    for (int i = 0; i < GetPackModCount(iPack); i++)
    {
        PACKMOD *ppm = (PACKMOD *)DPA_GetPtr(GetPack(iPack)->hdpaMods, i);
        _CopyToPack(ppm, GetMod(FindMod(ppm->pmod))->psv);
    }
    _SavePacks();
    _Notify();
}
