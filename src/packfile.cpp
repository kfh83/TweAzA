#include "precomp.h"
#include "packfile.h"
#include "file.h"
#include "json.h"
#include "library.h"
#include "util.h"

////////////////////////////////////////////////////////////////////////////
//
// packfile.cpp
//
// This is what the file looks like:
//
//      {
//        "modpacks": [
//          {
//            "id": "0f8fad5b-d9cb-469f-a165-70867728950e",
//            "name": "Windows XP Look",
//            "version": "1.0",
//            "author": "Somebody",
//            "description": "Everything that you need.",
//            "mods": [
//              {
//                "id": "msg-box-font-fix",
//                "title": "Message Box Fix",
//                "settings": {
//                  "style": "xp"
//                }
//              }
//            ]
//          }
//        ]
//      }
//
// The settings are the same object that Windhawk has in Advanced.  In a file for
// somebody else a local mod also has a "source", which is all of its source code.
//
// Only the name has to be there.  A modpack without an id is always a new one.
//
////////////////////////////////////////////////////////////////////////////

// NO Localize: in our folder, see Util_GetUserFolder
static const TCHAR c_szFile[]     = TEXT("Modpacks.json");
static const TCHAR c_szBadFile[]  = TEXT("Modpacks.bad.json");

static LONG s_lLoadError = ERROR_SUCCESS;   // set if we must not replace the file

static LONG _GetFolder(LPTSTR pszFolder)
{
    return Util_GetUserFolder(pszFolder) ? ERROR_SUCCESS : ERROR_PATH_NOT_FOUND;
}

//****************************************************************************
//
//  Loading
//
//  Members that we don't know are skipped.
//

static PACKMOD *_ReadMod(CJsonReader *pjson)
{
    TCHAR szName[40];
    TCHAR szId[256];
    TCHAR szTitle[256];
    CStoredValues store;
    MODSOURCE ms = { 0 };
    BOOL fOK = pjson->BeginObject();

    szId[0] = szTitle[0] = TEXT('\0');
    while (fOK && pjson->NextMember(szName, ARRAYSIZE(szName)))
    {
        if (StrCmp(szName, TEXT("id")) == 0)
        {
            fOK = pjson->ReadValue(szId, ARRAYSIZE(szId));
        }
        else if (StrCmp(szName, TEXT("title")) == 0)
        {
            fOK = pjson->ReadValue(szTitle, ARRAYSIZE(szTitle));
        }
        else if (StrCmp(szName, TEXT("settings")) == 0)
        {
            fOK = store.ReadJson(pjson);
        }
        else if (StrCmp(szName, TEXT("source")) == 0)
        {
            LocalFree(ms.pch);
            fOK = pjson->ReadUtf8(&ms.pch, &ms.cch);
        }
        else
        {
            pjson->Skip();
        }
    }

    PACKMOD *ppm = (fOK && szId[0]) ? PackMod_Create(szId, szTitle[0] ? szTitle : szId) : NULL;
    if (ppm)
    {
        ppm->store.TakeFrom(&store);

        // The others are on the web site, don't let anybody replace them
        if (ModInfo_IsLocal(szId))
        {
            ppm->src = ms;
            ms.pch = NULL;
        }
    }
    LocalFree(ms.pch);
    return ppm;
}

static MODPACK *_ReadPack(CJsonReader *pjson)
{
    MODPACK *ppack = Pack_Create(TEXT(""));
    BOOL fOK = ppack && pjson->BeginObject();
    TCHAR szName[40];
    while (fOK && pjson->NextMember(szName, ARRAYSIZE(szName)))
    {
        if (StrCmp(szName, TEXT("id")) == 0)
        {
            fOK = pjson->ReadValue(ppack->szId, ARRAYSIZE(ppack->szId));
        }
        else if (StrCmp(szName, TEXT("name")) == 0)
        {
            fOK = pjson->ReadValue(ppack->szName, ARRAYSIZE(ppack->szName));
        }
        else if (StrCmp(szName, TEXT("version")) == 0)
        {
            fOK = pjson->ReadValue(ppack->szVersion, ARRAYSIZE(ppack->szVersion));
        }
        else if (StrCmp(szName, TEXT("author")) == 0)
        {
            fOK = pjson->ReadValue(ppack->szAuthor, ARRAYSIZE(ppack->szAuthor));
        }
        else if (StrCmp(szName, TEXT("description")) == 0)
        {
            fOK = pjson->ReadValue(ppack->szDescription, ARRAYSIZE(ppack->szDescription));
        }
        else if (StrCmp(szName, TEXT("mods")) == 0)
        {
            fOK = pjson->BeginArray();
            while (fOK && pjson->NextElement())
            {
                PACKMOD *ppm = _ReadMod(pjson);
                if (ppm && Pack_FindMod(ppack->hdpaMissing, ppm->pszId) >= 0)
                {
                    PackMod_Free(ppm);      // somebody has edited the file
                }
                else if (!ppm || DPA_AppendPtr(ppack->hdpaMissing, ppm) < 0)
                {
                    PackMod_Free(ppm);
                    fOK = FALSE;
                }
            }
        }
        else
        {
            pjson->Skip();
        }
    }

    if (fOK)
    {
        Pack_CleanText(ppack->szId);
        Pack_CleanText(ppack->szName);
        Pack_CleanText(ppack->szVersion);
        Pack_CleanText(ppack->szAuthor);
        Pack_CleanText(ppack->szDescription);
        if (!ppack->szVersion[0])
        {
            StrCpyN(ppack->szVersion, SZ_FIRSTPACKVERSION, ARRAYSIZE(ppack->szVersion));
        }
    }

    if (!fOK || !ppack->szName[0])
    {
        Pack_Free(ppack);
        ppack = NULL;
    }
    return ppack;
}

static BOOL _ReadPacks(const char *pch, UINT cch, HDPA hdpaPacks)
{
    // Notepad may have put a byte order mark there
    if (cch >= 3 && StrCmpNA(pch, "\xEF\xBB\xBF", 3) == 0)
    {
        pch += 3;
        cch -= 3;
    }

    CJsonReader json(pch, cch);
    BOOL fOK = json.BeginObject();
    TCHAR szName[40];
    while (fOK && json.NextMember(szName, ARRAYSIZE(szName)))
    {
        if (StrCmp(szName, TEXT("modpacks")) != 0)
        {
            json.Skip();
            continue;
        }

        fOK = json.BeginArray();
        while (fOK && json.NextElement())
        {
            MODPACK *ppack = _ReadPack(&json);
            if (!ppack || DPA_AppendPtr(hdpaPacks, ppack) < 0)
            {
                Pack_Free(ppack);
                fOK = FALSE;
            }
        }
    }

    fOK = fOK && json.IsValid();
    if (!fOK)
    {
        for (int i = DPA_GetPtrCount(hdpaPacks) - 1; i >= 0; i--)
        {
            Pack_Free((MODPACK *)DPA_DeletePtr(hdpaPacks, i));
        }
    }
    return fOK;
}

LONG PackFile_Load(HDPA hdpaPacks)
{
    TCHAR szFolder[MAX_PATH];
    TCHAR szPath[MAX_PATH];
    TCHAR szBadPath[MAX_PATH];
    LONG lRet = _GetFolder(szFolder);
    if (lRet == ERROR_SUCCESS &&
        (!PathCombine(szPath, szFolder, c_szFile) || !PathCombine(szBadPath, szFolder, c_szBadFile)))
    {
        lRet = ERROR_FILENAME_EXCED_RANGE;
    }

    if (lRet == ERROR_SUCCESS)
    {
        char *pch;
        UINT cch;
        lRet = LoadFile(szPath, &pch, &cch);
        if (lRet == ERROR_FILE_NOT_FOUND || lRet == ERROR_PATH_NOT_FOUND)
        {
            return ERROR_SUCCESS;
        }
        if (lRet == ERROR_SUCCESS)
        {
            if (!_ReadPacks(pch, cch, hdpaPacks))
            {
                lRet = ERROR_INVALID_DATA;
            }
            LocalFree(pch);
        }

        // Keep it for the user, the next change would replace it
        if (lRet == ERROR_INVALID_DATA &&
            !MoveFileEx(szPath, szBadPath, MOVEFILE_REPLACE_EXISTING))
        {
            lRet = GetLastError();
        }
    }

    s_lLoadError = (lRet == ERROR_INVALID_DATA) ? ERROR_SUCCESS : lRet;
    return lRet;
}

LONG PackFile_Import(LPCTSTR pszPath, HDPA hdpaPacks)
{
    char *pch;
    UINT cch;
    LONG lRet = LoadFile(pszPath, &pch, &cch);
    if (lRet == ERROR_SUCCESS)
    {
        if (!_ReadPacks(pch, cch, hdpaPacks) || DPA_GetPtrCount(hdpaPacks) == 0)
        {
            lRet = ERROR_INVALID_DATA;
        }
        LocalFree(pch);
    }
    return lRet;
}

//****************************************************************************
//
//  Saving
//

// hdpaShared is NULL for our own file, which has all of the mods in it
static void _WriteMods(CJsonWriter *pjson, HDPA hdpaMods, HDPA hdpaShared)
{
    for (int i = 0; i < DPA_GetPtrCount(hdpaMods); i++)
    {
        const PACKMOD *ppm = (const PACKMOD *)DPA_GetPtr(hdpaMods, i);
        BOOL fShared = hdpaShared && DPA_GetPtrIndex(hdpaShared, ppm) >= 0;
        if (hdpaShared && !fShared && ModInfo_IsLocal(ppm->pszId))
        {
            continue;
        }

        pjson->BeginObject();
        pjson->WriteName(TEXT("id"));
        pjson->WriteString(ppm->pszId);
        pjson->WriteName(TEXT("title"));
        pjson->WriteString(ppm->pszTitle);
        pjson->WriteName(TEXT("settings"));
        ppm->store.WriteJson(pjson);
        if (fShared)
        {
            pjson->WriteName(TEXT("source"));
            pjson->WriteUtf8(ppm->pmod->psrc->pch, ppm->pmod->psrc->cch);
        }
        pjson->EndObject();
    }
}

static void _WritePack(CJsonWriter *pjson, const MODPACK *ppack, HDPA hdpaShared)
{
    pjson->BeginObject();
    pjson->WriteName(TEXT("id"));
    pjson->WriteString(ppack->szId);
    pjson->WriteName(TEXT("name"));
    pjson->WriteString(ppack->szName);
    pjson->WriteName(TEXT("version"));
    pjson->WriteString(ppack->szVersion);
    pjson->WriteName(TEXT("author"));
    pjson->WriteString(ppack->szAuthor);
    pjson->WriteName(TEXT("description"));
    pjson->WriteString(ppack->szDescription);
    pjson->WriteName(TEXT("mods"));
    pjson->BeginArray();
    _WriteMods(pjson, ppack->hdpaMods, hdpaShared);
    _WriteMods(pjson, ppack->hdpaMissing, hdpaShared);
    pjson->EndArray();
    pjson->EndObject();
}

LONG PackFile_Export(LPCTSTR pszPath, const MODPACK *ppack, HDPA hdpaShared)
{
    CJsonWriter json;
    json.BeginObject();
    json.WriteName(TEXT("modpacks"));
    json.BeginArray();
    _WritePack(&json, ppack, hdpaShared);
    json.EndArray();
    json.EndObject();
    return json.Save(pszPath);
}

LONG PackFile_Save(HDPA hdpaPacks)
{
    if (s_lLoadError != ERROR_SUCCESS)
    {
        return s_lLoadError;
    }

    CJsonWriter json;
    json.BeginObject();
    json.WriteName(TEXT("modpacks"));
    json.BeginArray();
    for (int i = 0; i < DPA_GetPtrCount(hdpaPacks); i++)
    {
        _WritePack(&json, (const MODPACK *)DPA_GetPtr(hdpaPacks, i), NULL);
    }
    json.EndArray();
    json.EndObject();

    TCHAR szFolder[MAX_PATH];
    TCHAR szPath[MAX_PATH];
    LONG lRet = _GetFolder(szFolder);
    if (lRet == ERROR_SUCCESS)
    {
        CreateDirectory(szFolder, NULL);
        lRet = PathCombine(szPath, szFolder, c_szFile) ? json.Save(szPath) : ERROR_FILENAME_EXCED_RANGE;
    }
    return lRet;
}
