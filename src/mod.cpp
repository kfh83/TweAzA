#include "precomp.h"
#include "mod.h"

BOOL ModInfo_IsLocal(LPCTSTR pszId)
{
    return StrCmpN(pszId, SZ_LOCALPREFIX, ARRAYSIZE(SZ_LOCALPREFIX) - 1) == 0;
}

BOOL ModInfo_HasWords(const MODINFO *pmod, LPCTSTR pszWords)
{
    LPCTSTR psz = pszWords;
    while (*psz)
    {
        TCHAR szWord[256];
        int cch = StrCSpn(psz, TEXT(" \t"));
        StrCpyN(szWord, psz, min(cch + 1, ARRAYSIZE(szWord)));
        psz += cch;
        psz += StrSpn(psz, TEXT(" \t"));

        if (szWord[0] && !StrStrI(pmod->pszTitle, szWord) && !StrStrI(pmod->pszDescription, szWord) &&
            !StrStrI(pmod->pszAuthor, szWord) && !StrStrI(pmod->pszId, szWord))
        {
            return FALSE;
        }
    }
    return TRUE;
}

// Not every mod has all of the strings, but everybody else counts on them
static BOOL _SetDefault(LPCTSTR *ppsz, LPCTSTR pszDefault)
{
    if (!*ppsz)
    {
        *ppsz = StrDup(pszDefault);
    }
    return *ppsz != NULL;
}

BOOL ModInfo_Finish(MODINFO *pmod)
{
    if (pmod->pszProcesses && StrCmp(pmod->pszProcesses, TEXT("*")) == 0)
    {
        LocalFree((LPTSTR)pmod->pszProcesses);
        pmod->pszProcesses = StrDup(SZ_ALLPROCESSES);
    }

    return pmod->pszId &&
           _SetDefault(&pmod->pszTitle, pmod->pszId) &&
           _SetDefault(&pmod->pszAuthor, TEXT("")) &&
           _SetDefault(&pmod->pszVersion, TEXT("")) &&
           _SetDefault(&pmod->pszDescription, TEXT("")) &&
           _SetDefault(&pmod->pszProcesses, SZ_NOPROCESSES) &&
           _SetDefault(&pmod->pszArchitecture, TEXT("All"));
}

void ModInfo_FreeStrings(MODINFO *pmod)
{
    LocalFree((LPTSTR)pmod->pszId);
    LocalFree((LPTSTR)pmod->pszTitle);
    LocalFree((LPTSTR)pmod->pszAuthor);
    LocalFree((LPTSTR)pmod->pszVersion);
    LocalFree((LPTSTR)pmod->pszProcesses);
    LocalFree((LPTSTR)pmod->pszArchitecture);
    LocalFree((LPTSTR)pmod->pszDescription);
    LocalFree((LPTSTR)pmod->pszBlocked);
    LocalFree((LPTSTR)pmod->pszNoUpdates);
}
