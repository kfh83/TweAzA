#include "precomp.h"
#include "modfile.h"
#include "file.h"
#include "resource.h"

#define CFILEMODSGROW       16
#define CCH_MAXID           120     // it is a part of some long paths

static HDPA s_hdpaFileMods = NULL;  // FILEMOD *

//****************************************************************************
//
//  Text
//

// Replaces pms->pch
static BOOL _SetFromUnicode(MODSOURCE *pms, LPCWSTR pwz, int cwch)
{
    int cch = WideCharToMultiByte(CP_UTF8, 0, pwz, cwch, NULL, 0, NULL, NULL);
    char *pch = (cch > 0) ? (char *)LocalAlloc(LMEM_FIXED, cch) : NULL;
    if (!pch)
    {
        return FALSE;
    }
    WideCharToMultiByte(CP_UTF8, 0, pwz, cwch, pch, cch, NULL, NULL);
    LocalFree(pms->pch);
    pms->pch = pch;
    pms->cch = cch;
    return TRUE;
}

//***   _MakeUtf8
// NOTES
//  Notepad has saved text in four different ways over the years.  Windhawk and
//  the compiler only know UTF-8, and Windhawk doesn't find the start of the mod
//  if there is a byte order mark in front of it.
static BOOL _MakeUtf8(MODSOURCE *pms)
{
    BYTE *pb = (BYTE *)pms->pch;
    if (pms->cch >= 3 && pb[0] == 0xEF && pb[1] == 0xBB && pb[2] == 0xBF)
    {
        pms->cch -= 3;
        MoveMemory(pms->pch, pms->pch + 3, pms->cch);
        return TRUE;
    }

    BOOL fBigEndian = (pms->cch >= 2 && pb[0] == 0xFE && pb[1] == 0xFF);
    BOOL fMark = fBigEndian || (pms->cch >= 2 && pb[0] == 0xFF && pb[1] == 0xFE);
    if (fMark || (pms->cch >= 2 && pb[0] && !pb[1]))
    {
        if (fBigEndian)
        {
            for (UINT i = 0; i + 1 < pms->cch; i += 2)
            {
                BYTE b = pb[i];
                pb[i] = pb[i + 1];
                pb[i + 1] = b;
            }
        }
        int cwchMark = fMark ? 1 : 0;
        return _SetFromUnicode(pms, (LPCWSTR)pb + cwchMark, pms->cch / sizeof(WCHAR) - cwchMark);
    }

    if (pms->cch == 0 || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, pms->pch, pms->cch, NULL, 0) > 0)
    {
        return TRUE;
    }

    // From before UTF-8, in the code page of whoever has written it.  Ours is as
    // good a guess as any.
    BOOL fRet = FALSE;
    int cwch = MultiByteToWideChar(CP_ACP, 0, pms->pch, pms->cch, NULL, 0);
    LPWSTR pwz = (LPWSTR)LocalAlloc(LMEM_FIXED, max(cwch, 1) * sizeof(WCHAR));
    if (pwz)
    {
        MultiByteToWideChar(CP_ACP, 0, pms->pch, pms->cch, pwz, cwch);
        fRet = _SetFromUnicode(pms, pwz, cwch);
        LocalFree(pwz);
    }
    return fRet;
}

UINT ModFile_Load(LPCTSTR pszPath, MODSOURCE *pms)
{
    ZeroMemory(pms, sizeof(*pms));
    switch (LoadFile(pszPath, &pms->pch, &pms->cch))
    {
    case ERROR_SUCCESS:
        break;

    case ERROR_INVALID_DATA:
        return IDS_RESULT_NOTAMOD;      // empty, or way too big

    default:
        return IDS_RESULT_NOFILE;
    }

    if (!_MakeUtf8(pms))
    {
        LocalFree(pms->pch);
        ZeroMemory(pms, sizeof(*pms));
        return IDS_RESULT_NOFILE;
    }
    return 0;
}

//****************************************************************************
//
//  Mods
//

// Windhawk doesn't show a mod that has any of these characters in its lists
static BOOL _AreProcessesValid(const MODSOURCE *pms, LPCSTR pszName)
{
    LPTSTR psz = ModSource_GetMetadata(pms, pszName, TEXT("\n"));
    BOOL fRet = !psz || !StrPBrk(psz, TEXT("/\"<>|"));
    LocalFree(psz);
    return fRet;
}

UINT ModFile_GetId(const MODSOURCE *pms, LPTSTR *ppszId)
{
    *ppszId = NULL;
    LPTSTR psz = ModSource_GetMetadata(pms, "id", TEXT("|"));
    if (!psz)
    {
        return IDS_RESULT_NOTAMOD;
    }

    UINT ids = 0;
    int cch = lstrlen(psz);
    if (cch > CCH_MAXID || psz[StrSpn(psz, TEXT("0123456789abcdefghijklmnopqrstuvwxyz-"))])
    {
        ids = IDS_RESULT_BADID;
    }
    else if (!_AreProcessesValid(pms, "include") || !_AreProcessesValid(pms, "exclude"))
    {
        ids = IDS_RESULT_BADPROCESSES;
    }
    else
    {
        TCHAR szId[ARRAYSIZE(SZ_LOCALPREFIX) + CCH_MAXID];
        wnsprintf(szId, ARRAYSIZE(szId), TEXT("%s%s"), SZ_LOCALPREFIX, psz);
        *ppszId = StrDup(szId);
        ids = *ppszId ? 0 : IDS_RESULT_NOFILE;
    }
    LocalFree(psz);
    return ids;
}

static void _FreeFileMod(FILEMOD *pfm)
{
    ModInfo_FreeStrings(&pfm->mod);
    LocalFree(pfm->pszPath);
    LocalFree(pfm->src.pch);
    LocalFree(pfm->pszOldId);
    LocalFree(pfm);
}

static BOOL _CopySource(MODSOURCE *pmsTo, const MODSOURCE *pmsFrom)
{
    ZeroMemory(pmsTo, sizeof(*pmsTo));
    pmsTo->pch = (char *)LocalAlloc(LMEM_FIXED, pmsFrom->cch);
    if (pmsTo->pch)
    {
        CopyMemory(pmsTo->pch, pmsFrom->pch, pmsFrom->cch);
        pmsTo->cch = pmsFrom->cch;
    }
    return pmsTo->pch != NULL;
}

// Without a path it keeps a copy of the source code
static UINT _Create(const MODSOURCE *pms, LPCTSTR pszPath, UINT uFlags, LPCTSTR pszOldId,
                    const MODINFO **ppmod)
{
    LPTSTR pszId;
    UINT ids = ModFile_GetId(pms, &pszId);
    if (ids)
    {
        return ids;
    }

    FILEMOD *pfm = (FILEMOD *)LocalAlloc(LPTR, sizeof(*pfm));
    if (!pfm)
    {
        LocalFree(pszId);
        return IDS_RESULT_NOFILE;
    }

    ModSource_GetInfo(pms, &pfm->mod);
    pfm->mod.pszId = pszId;
    pfm->mod.pfile = pfm;
    pfm->uFlags    = uFlags;
    if (pszOldId && StrCmp(pszOldId, pszId) != 0)
    {
        pfm->pszOldId = StrDup(pszOldId);
    }

    BOOL fOK;
    if (pszPath)
    {
        pfm->pszPath = StrDup(pszPath);
        fOK = (pfm->pszPath != NULL);
    }
    else
    {
        fOK = _CopySource(&pfm->src, pms);
    }

    if (!s_hdpaFileMods)
    {
        s_hdpaFileMods = DPA_Create(CFILEMODSGROW);
    }
    if (!fOK || !ModInfo_Finish(&pfm->mod) ||
        !s_hdpaFileMods || DPA_AppendPtr(s_hdpaFileMods, pfm) < 0)
    {
        _FreeFileMod(pfm);
        return IDS_RESULT_NOFILE;
    }
    *ppmod = &pfm->mod;
    return 0;
}

UINT ModFile_Create(LPCTSTR pszPath, UINT uFlags, LPCTSTR pszOldId, const MODINFO **ppmod)
{
    *ppmod = NULL;

    MODSOURCE ms;
    UINT ids = ModFile_Load(pszPath, &ms);
    if (!ids)
    {
        ids = _Create(&ms, pszPath, uFlags, pszOldId, ppmod);
        LocalFree(ms.pch);
    }
    return ids;
}

UINT ModFile_CreateFromSource(const MODSOURCE *pms, const MODINFO **ppmod)
{
    *ppmod = NULL;
    return _Create(pms, NULL, 0, NULL, ppmod);
}

UINT ModFile_LoadSource(const FILEMOD *pfm, MODSOURCE *pms)
{
    if (pfm->pszPath)
    {
        return ModFile_Load(pfm->pszPath, pms);
    }
    return _CopySource(pms, &pfm->src) ? 0 : IDS_RESULT_NOFILE;
}

void ModFile_Terminate()
{
    if (s_hdpaFileMods)
    {
        for (int i = DPA_GetPtrCount(s_hdpaFileMods) - 1; i >= 0; i--)
        {
            _FreeFileMod((FILEMOD *)DPA_DeletePtr(s_hdpaFileMods, i));
        }
        DPA_Destroy(s_hdpaFileMods);
        s_hdpaFileMods = NULL;
    }
}
