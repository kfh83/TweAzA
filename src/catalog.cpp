#include "precomp.h"
#include "catalog.h"
#include "json.h"

#define CCATALOGGROW        256

CCatalog g_catalog;

CCatalog::CCatalog() : _hdpaMods(NULL), _hdpaOld(NULL)
{
}

void CCatalog::_FreeMod(CATALOGMOD *pcm)
{
    ModInfo_FreeStrings(&pcm->mod);
    LocalFree(pcm);
}

void CCatalog::_FreeMods(HDPA hdpaMods)
{
    if (hdpaMods)
    {
        for (int i = DPA_GetPtrCount(hdpaMods) - 1; i >= 0; i--)
        {
            _FreeMod((CATALOGMOD *)DPA_DeletePtr(hdpaMods, i));
        }
        DPA_Destroy(hdpaMods);
    }
}

void CCatalog::Terminate()
{
    _FreeMods(_hdpaMods);
    _FreeMods(_hdpaOld);
    _hdpaMods = _hdpaOld = NULL;
}

const CATALOGMOD *CCatalog::_Find(LPCTSTR pszId) const
{
    for (int i = 0; i < GetCount(); i++)
    {
        if (StrCmp(GetMod(i)->mod.pszId, pszId) == 0)
        {
            return GetMod(i);
        }
    }
    return NULL;
}

const MODINFO *CCatalog::Find(LPCTSTR pszId) const
{
    const CATALOGMOD *pcm = _Find(pszId);
    return pcm ? &pcm->mod : NULL;
}

BOOL CCatalog::HasReviews(LPCTSTR pszId) const
{
    const CATALOGMOD *pcm = _Find(pszId);
    return pcm && pcm->cReviews > 0;
}

BOOL CCatalog::HasUpdate(const MODINFO *pmod) const
{
    // The web site only has the latest one
    const MODINFO *pmodNew = Find(pmod->pszId);
    return pmodNew && StrCmp(pmodNew->pszVersion, pmod->pszVersion) != 0;
}

//****************************************************************************
//
//  Parsing
//
//  Members that we don't know are skipped, the web site is free to add more.
//

// Replaces *ppsz with a copy of the string
static void _ReadString(CJsonReader *pjson, LPCTSTR *ppsz)
{
    TCHAR szText[1024];
    if (pjson->ReadValue(szText, ARRAYSIZE(szText)))
    {
        LocalFree((LPTSTR)*ppsz);
        *ppsz = StrDup(szText);
    }
}

// The same for an array, with commas between the strings
static void _ReadList(CJsonReader *pjson, LPCTSTR *ppsz)
{
    TCHAR szList[2048];
    szList[0] = TEXT('\0');

    if (pjson->BeginArray())
    {
        while (pjson->NextElement())
        {
            TCHAR szText[MAX_PATH];
            if (pjson->ReadValue(szText, ARRAYSIZE(szText)))
            {
                if (szList[0])
                {
                    StrCatBuff(szList, TEXT(", "), ARRAYSIZE(szList));
                }
                StrCatBuff(szList, szText, ARRAYSIZE(szList));
            }
        }
        LocalFree((LPTSTR)*ppsz);
        *ppsz = StrDup(szList);
    }
}

static void _ReadDetails(CJsonReader *pjson, CATALOGMOD *pcm)
{
    TCHAR szName[40];
    if (pjson->BeginObject())
    {
        while (pjson->NextMember(szName, ARRAYSIZE(szName)))
        {
            double d = 0;
            if (StrCmp(szName, TEXT("users")) == 0)
            {
                pjson->ReadNumber(&d);
                pcm->cUsers = (int)d;
            }
            else if (StrCmp(szName, TEXT("rating")) == 0)
            {
                pjson->ReadNumber(&d);
                pcm->iRating = min(max((int)d, 0), 10);
            }
            else if (StrCmp(szName, TEXT("reviews")) == 0)
            {
                pjson->ReadNumber(&d);
                pcm->cReviews = (int)d;
            }
            else if (StrCmp(szName, TEXT("defaultSorting")) == 0)
            {
                pjson->ReadNumber(&pcm->dPopularity);
            }
            else if (StrCmp(szName, TEXT("trendingSorting")) == 0)
            {
                pjson->ReadNumber(&pcm->dTrend);
            }
            else if (StrCmp(szName, TEXT("published")) == 0)
            {
                pjson->ReadNumber(&pcm->dPublished);
            }
            else if (StrCmp(szName, TEXT("updated")) == 0)
            {
                pjson->ReadNumber(&pcm->dUpdated);
            }
            else
            {
                pjson->Skip();
            }
        }
    }
}

static void _ReadMetadata(CJsonReader *pjson, MODINFO *pmod)
{
    TCHAR szName[40];
    if (pjson->BeginObject())
    {
        while (pjson->NextMember(szName, ARRAYSIZE(szName)))
        {
            if (StrCmp(szName, TEXT("name")) == 0)
            {
                _ReadString(pjson, &pmod->pszTitle);
            }
            else if (StrCmp(szName, TEXT("author")) == 0)
            {
                _ReadString(pjson, &pmod->pszAuthor);
            }
            else if (StrCmp(szName, TEXT("version")) == 0)
            {
                _ReadString(pjson, &pmod->pszVersion);
            }
            else if (StrCmp(szName, TEXT("description")) == 0)
            {
                _ReadString(pjson, &pmod->pszDescription);
            }
            else if (StrCmp(szName, TEXT("include")) == 0)
            {
                _ReadList(pjson, &pmod->pszProcesses);
            }
            else if (StrCmp(szName, TEXT("architecture")) == 0)
            {
                _ReadList(pjson, &pmod->pszArchitecture);
            }
            else
            {
                pjson->Skip();
            }
        }
    }
}

BOOL CCatalog::Load(const char *pch, UINT cch)
{
    HDPA hdpaNew = DPA_Create(CCATALOGGROW);
    BOOL fOK = (hdpaNew != NULL);

    CJsonReader json(pch, cch);
    TCHAR szName[80];
    if (json.BeginObject())
    {
        while (json.NextMember(szName, ARRAYSIZE(szName)))
        {
            if (StrCmp(szName, TEXT("mods")) != 0)
            {
                json.Skip();
                continue;
            }

            // The names in here are the ids of the mods
            json.BeginObject();
            while (fOK && json.NextMember(szName, ARRAYSIZE(szName)))
            {
                CATALOGMOD *pcm = (CATALOGMOD *)LocalAlloc(LPTR, sizeof(*pcm));
                if (!pcm)
                {
                    fOK = FALSE;
                    break;
                }

                pcm->mod.pszId = StrDup(szName);
                json.BeginObject();
                while (json.NextMember(szName, ARRAYSIZE(szName)))
                {
                    if (StrCmp(szName, TEXT("details")) == 0)
                    {
                        _ReadDetails(&json, pcm);
                    }
                    else if (StrCmp(szName, TEXT("metadata")) == 0)
                    {
                        _ReadMetadata(&json, &pcm->mod);
                    }
                    else
                    {
                        json.Skip();
                    }
                }

                if (!ModInfo_Finish(&pcm->mod) || DPA_AppendPtr(hdpaNew, pcm) < 0)
                {
                    _FreeMod(pcm);
                    fOK = FALSE;
                }
            }
            if (!fOK)
            {
                break;
            }
        }
    }

    if (fOK && !_hdpaOld)
    {
        _hdpaOld = DPA_Create(CCATALOGGROW);
    }
    if (!fOK || !_hdpaOld || !json.IsValid() || DPA_GetPtrCount(hdpaNew) == 0)
    {
        _FreeMods(hdpaNew);
        return FALSE;
    }

    // n.b. if there is no memory for the list they are leaked, somebody may still
    // need them
    for (int i = 0; i < GetCount(); i++)
    {
        DPA_AppendPtr(_hdpaOld, DPA_GetPtr(_hdpaMods, i));
    }
    if (_hdpaMods)
    {
        DPA_Destroy(_hdpaMods);
    }
    _hdpaMods = hdpaNew;
    return TRUE;
}
