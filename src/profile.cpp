#include "precomp.h"
#include "profile.h"
#include "file.h"
#include "json.h"
#include "mod.h"

////////////////////////////////////////////////////////////////////////////
//
// profile.cpp
//
// This is what the file looks like:
//
//      {
//        "id": "...",
//        "mods": {
//          "msg-box-font-fix": {
//            "version": "2.3.0",
//            "latestVersion": "2.3.0",
//            "disabled": true,
//            "rating": 5
//          }
//        },
//        ...
//      }
//
// Everything that we don't know has to stay the way it is, so this copies the
// file from the reader to the writer and changes the one mod on the way.
//
////////////////////////////////////////////////////////////////////////////

#define CCH_MAXTEXT         1024

// NO Localize: what Windhawk remembers about a mod that is gone
static const LPCTSTR c_rgpszKeep[] = { TEXT("rating"), TEXT("reviewVotes") };

static BOOL _IsKept(LPCTSTR pszName)
{
    for (int i = 0; i < ARRAYSIZE(c_rgpszKeep); i++)
    {
        if (StrCmp(pszName, c_rgpszKeep[i]) == 0)
        {
            return TRUE;
        }
    }
    return FALSE;
}

static const TCHAR c_szNoUpdates[] = TEXT("updatesDisabledForVersion");

// returns:
//      FALSE if the text has been cut off
static BOOL _IsComplete(LPCTSTR psz)
{
    return lstrlen(psz) < CCH_MAXTEXT - 1;
}

static BOOL _CopyValue(CJsonReader *pfrom, CJsonWriter *pto)
{
    TCHAR szText[CCH_MAXTEXT];
    BOOL fOK;
    switch (pfrom->Peek())
    {
    case '{':
        fOK = pfrom->BeginObject();
        pto->BeginObject();
        while (fOK && pfrom->NextMember(szText, ARRAYSIZE(szText)))
        {
            pto->WriteName(szText);
            fOK = _IsComplete(szText) && _CopyValue(pfrom, pto);
        }
        pto->EndObject();
        return fOK;

    case '[':
        fOK = pfrom->BeginArray();
        pto->BeginArray();
        while (fOK && pfrom->NextElement())
        {
            fOK = _CopyValue(pfrom, pto);
        }
        pto->EndArray();
        return fOK;

    case '"':
        fOK = pfrom->ReadValue(szText, ARRAYSIZE(szText)) && _IsComplete(szText);
        pto->WriteString(szText);
        return fOK;

    default:
        // n.b. this is also for true, false and null
        fOK = pfrom->ReadValue(szText, ARRAYSIZE(szText)) && _IsComplete(szText);
        pto->WriteNumber(szText);
        return fOK;
    }
}

// Leaves the mod out, except for what Windhawk wants to keep
static BOOL _CopyRemovedMod(CJsonReader *pfrom, CJsonWriter *pto, LPCTSTR pszId)
{
    TCHAR szName[CCH_MAXTEXT];
    BOOL fAny = FALSE;
    BOOL fOK = pfrom->BeginObject();
    while (fOK && pfrom->NextMember(szName, ARRAYSIZE(szName)))
    {
        if (!_IsKept(szName))
        {
            pfrom->Skip();
            continue;
        }
        if (!fAny)
        {
            pto->WriteName(pszId);
            pto->BeginObject();
            fAny = TRUE;
        }
        pto->WriteName(szName);
        fOK = _CopyValue(pfrom, pto);
    }
    if (fAny)
    {
        pto->EndObject();
    }
    return fOK;
}

static BOOL _CopyMod(CJsonReader *pfrom, CJsonWriter *pto, LPCTSTR pszId, int iChange, LPCTSTR pszVersion)
{
    if (iChange == PROFILE_REMOVED)
    {
        return _CopyRemovedMod(pfrom, pto, pszId);
    }

    TCHAR szName[CCH_MAXTEXT];
    BOOL fOK = pfrom->BeginObject();

    pto->WriteName(pszId);
    pto->BeginObject();
    if (iChange == PROFILE_INSTALLED)
    {
        pto->WriteName(TEXT("version"));
        pto->WriteString(pszVersion);
    }
    while (fOK && pfrom->NextMember(szName, ARRAYSIZE(szName)))
    {
        BOOL fNoUpdates = (StrCmp(szName, c_szNoUpdates) == 0);
        BOOL fReplace;
        switch (iChange)
        {
        case PROFILE_INSTALLED:
            fReplace = (StrCmp(szName, TEXT("version")) == 0 || StrCmp(szName, TEXT("latestVersion")) == 0);
            break;

        case PROFILE_HELD:
        case PROFILE_NOTHELD:
            fReplace = fNoUpdates;
            break;

        default:
            fReplace = (StrCmp(szName, TEXT("disabled")) == 0);
            break;
        }

        if (fReplace)
        {
            pfrom->Skip();
        }
        else if (fNoUpdates && iChange == PROFILE_INSTALLED)
        {
            // Skipping a version is over as soon as there is another one
            TCHAR szNoUpdates[CCH_MAXTEXT];
            fOK = pfrom->ReadValue(szNoUpdates, ARRAYSIZE(szNoUpdates)) && _IsComplete(szNoUpdates);
            if (szNoUpdates[0] != CH_SKIPVERSION)
            {
                pto->WriteName(szName);
                pto->WriteString(szNoUpdates);
            }
        }
        else
        {
            pto->WriteName(szName);
            fOK = _IsComplete(szName) && _CopyValue(pfrom, pto);
        }
    }
    if (iChange == PROFILE_DISABLED)
    {
        pto->WriteName(TEXT("disabled"));
        pto->WriteNumber(TEXT("true"));
    }
    if (iChange == PROFILE_HELD)
    {
        pto->WriteName(c_szNoUpdates);
        pto->WriteString(SZ_NOUPDATES);
    }
    pto->EndObject();
    return fOK;
}

// Goes to the value of a member of the object that is next.  FALSE if there is none.
static BOOL _FindMember(CJsonReader *pjson, LPCTSTR pszMember)
{
    TCHAR szName[CCH_MAXTEXT];
    BOOL fFound = FALSE;
    if (pjson->BeginObject())
    {
        while (!fFound && pjson->NextMember(szName, ARRAYSIZE(szName)))
        {
            fFound = (StrCmp(szName, pszMember) == 0);
            if (!fFound)
            {
                pjson->Skip();
            }
        }
    }
    return fFound;
}

BOOL Profile_IsLatest(LPCTSTR pszPath, LPCTSTR pszId, LPCTSTR pszVersion)
{
    char *pch;
    UINT cch;
    BOOL fRet = FALSE;
    if (LoadFile(pszPath, &pch, &cch) == ERROR_SUCCESS)
    {
        CJsonReader json(pch, cch);
        TCHAR szLatest[CCH_MAXTEXT];
        fRet = _FindMember(&json, TEXT("mods")) && _FindMember(&json, pszId) &&
               _FindMember(&json, TEXT("latestVersion")) &&
               json.ReadValue(szLatest, ARRAYSIZE(szLatest)) && StrCmp(szLatest, pszVersion) == 0;
        LocalFree(pch);
    }
    return fRet;
}

void Profile_UpdateMod(LPCTSTR pszPath, LPCTSTR pszId, int iChange, LPCTSTR pszVersion)
{
    char *pch;
    UINT cch;
    if (LoadFile(pszPath, &pch, &cch) != ERROR_SUCCESS)
    {
        return;
    }

    CJsonReader from(pch, cch);
    CJsonWriter to;
    TCHAR szName[CCH_MAXTEXT];
    BOOL fOK = from.BeginObject();
    to.BeginObject();
    while (fOK && from.NextMember(szName, ARRAYSIZE(szName)))
    {
        fOK = _IsComplete(szName);
        to.WriteName(szName);
        if (StrCmp(szName, TEXT("mods")) != 0)
        {
            fOK = fOK && _CopyValue(&from, &to);
            continue;
        }

        BOOL fFound = FALSE;
        fOK = fOK && from.BeginObject();
        to.BeginObject();
        while (fOK && from.NextMember(szName, ARRAYSIZE(szName)))
        {
            if (StrCmp(szName, pszId) == 0)
            {
                fFound = TRUE;
                fOK = _CopyMod(&from, &to, pszId, iChange, pszVersion);
            }
            else
            {
                to.WriteName(szName);
                fOK = _IsComplete(szName) && _CopyValue(&from, &to);
            }
        }
        if (!fFound && iChange == PROFILE_INSTALLED)
        {
            to.WriteName(pszId);
            to.BeginObject();
            to.WriteName(TEXT("version"));
            to.WriteString(pszVersion);
            to.EndObject();
        }
        to.EndObject();
    }
    to.EndObject();

    if (fOK && from.IsValid())
    {
        to.Save(pszPath);
    }
    LocalFree(pch);
}
