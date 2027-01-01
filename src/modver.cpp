#include "precomp.h"
#include "modver.h"
#include "json.h"
#include "modsrc.h"

#define CVERSIONSGROW       8
#define CCH_MAXVERSION      40

static HDPA s_hdpaVersions = NULL;  // MODINFO *

BOOL ModVersion_GetListPath(LPCTSTR pszId, LPWSTR pszPath, int cchPath)
{
    // n.b. the first one is only for looking at the id
    if (!ModSource_GetPath(pszId, pszPath, cchPath))
    {
        return FALSE;
    }
    wnsprintfW(pszPath, cchPath, L"/mods/%s/versions.json", pszId);
    return TRUE;
}

BOOL ModVersion_Read(CJsonReader *pjson, MODVERSION *pmv)
{
    ZeroMemory(pmv, sizeof(*pmv));
    if (!pjson->NextElement() || !pjson->BeginObject())
    {
        return FALSE;
    }

    TCHAR szName[40];
    while (pjson->NextMember(szName, ARRAYSIZE(szName)))
    {
        if (StrCmp(szName, TEXT("version")) == 0)
        {
            pjson->ReadValue(pmv->szVersion, ARRAYSIZE(pmv->szVersion));
        }
        else if (StrCmp(szName, TEXT("minWindhawkVersion")) == 0)
        {
            pjson->ReadValue(pmv->szNeeds, ARRAYSIZE(pmv->szNeeds));
        }
        else if (StrCmp(szName, TEXT("timestamp")) == 0)
        {
            pjson->ReadNumber(&pmv->dReleased);
            pmv->dReleased *= 1000;
        }
        else
        {
            pjson->Skip();
        }
    }
    return TRUE;
}

BOOL ModVersion_IsValid(LPCTSTR pszVersion)
{
    return pszVersion[0] && lstrlen(pszVersion) <= CCH_MAXVERSION &&
           !pszVersion[StrSpn(pszVersion, TEXT("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.-_+"))];
}

static void _FreeVersion(MODINFO *pmod)
{
    ModInfo_FreeStrings(pmod);
    LocalFree(pmod);
}

const MODINFO *ModVersion_Create(const MODINFO *pmod, LPCTSTR pszVersion)
{
    MODINFO *pmodNew = (MODINFO *)LocalAlloc(LPTR, sizeof(*pmodNew));
    if (!pmodNew)
    {
        return NULL;
    }
    pmodNew->pszId           = StrDup(pmod->pszId);
    pmodNew->pszTitle        = StrDup(pmod->pszTitle);
    pmodNew->pszAuthor       = StrDup(pmod->pszAuthor);
    pmodNew->pszVersion      = StrDup(pszVersion);
    pmodNew->pszProcesses    = StrDup(pmod->pszProcesses);
    pmodNew->pszArchitecture = StrDup(pmod->pszArchitecture);
    pmodNew->pszDescription  = StrDup(pmod->pszDescription);
    pmodNew->fThisVersion    = TRUE;

    if (!s_hdpaVersions)
    {
        s_hdpaVersions = DPA_Create(CVERSIONSGROW);
    }
    if (!pmodNew->pszVersion || !ModInfo_Finish(pmodNew) ||
        !s_hdpaVersions || DPA_AppendPtr(s_hdpaVersions, pmodNew) < 0)
    {
        _FreeVersion(pmodNew);
        return NULL;
    }
    return pmodNew;
}

void ModVersion_Terminate()
{
    if (s_hdpaVersions)
    {
        for (int i = DPA_GetPtrCount(s_hdpaVersions) - 1; i >= 0; i--)
        {
            _FreeVersion((MODINFO *)DPA_DeletePtr(s_hdpaVersions, i));
        }
        DPA_Destroy(s_hdpaVersions);
        s_hdpaVersions = NULL;
    }
}
