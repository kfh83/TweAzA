#include "precomp.h"
#include "modsrc.h"

#define CSOURCESGROW        16

CModSources g_sources;

CModSources::CModSources() : _hdpaSources(NULL)
{
}

void CModSources::Terminate()
{
    if (_hdpaSources)
    {
        for (int i = DPA_GetPtrCount(_hdpaSources) - 1; i >= 0; i--)
        {
            MODSOURCE *pms = (MODSOURCE *)DPA_DeletePtr(_hdpaSources, i);
            LocalFree(pms->pszId);
            LocalFree(pms->pch);
            LocalFree(pms);
        }
        DPA_Destroy(_hdpaSources);
        _hdpaSources = NULL;
    }
}

const MODSOURCE *CModSources::Find(LPCTSTR pszId) const
{
    int cSources = _hdpaSources ? DPA_GetPtrCount(_hdpaSources) : 0;
    for (int i = 0; i < cSources; i++)
    {
        const MODSOURCE *pms = (const MODSOURCE *)DPA_GetPtr(_hdpaSources, i);
        if (StrCmp(pms->pszId, pszId) == 0)
        {
            return pms;
        }
    }
    return NULL;
}

BOOL CModSources::Add(LPCTSTR pszId, char **ppch, UINT cch)
{
    if (Find(pszId))
    {
        return TRUE;        // both of the More Info panes have asked for it
    }
    if (!_hdpaSources)
    {
        _hdpaSources = DPA_Create(CSOURCESGROW);
    }

    MODSOURCE *pms = (MODSOURCE *)LocalAlloc(LPTR, sizeof(*pms));
    if (pms)
    {
        pms->pszId = StrDup(pszId);
        pms->cch   = cch;
        if (pms->pszId && _hdpaSources && DPA_AppendPtr(_hdpaSources, pms) >= 0)
        {
            pms->pch = *ppch;
            *ppch = NULL;
            return TRUE;
        }
        LocalFree(pms->pszId);
        LocalFree(pms);
    }
    return FALSE;
}

BOOL ModSource_GetPath(LPCTSTR pszId, LPWSTR pszPath, int cchPath)
{
    // The ones that the user has made start with local@
    for (LPCTSTR psz = pszId; *psz; psz++)
    {
        if (*psz > 0x7F || !(IsCharAlphaNumeric(*psz) || *psz == TEXT('-') || *psz == TEXT('_')))
        {
            return FALSE;
        }
    }
    wnsprintfW(pszPath, cchPath, L"/mods/%s.wh.cpp", pszId);
    return TRUE;
}

static const char *_FindText(const char *pch, const char *pchEnd, LPCSTR psz)
{
    int cch = lstrlenA(psz);
    for (; pchEnd - pch >= cch; pch++)
    {
        if (*pch == *psz && StrCmpNA(pch, psz, cch) == 0)
        {
            return pch;
        }
    }
    return NULL;
}

static BOOL _IsSpace(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

static void _Trim(const char **ppch, const char **ppchEnd)
{
    while (*ppch < *ppchEnd && _IsSpace(**ppch))
    {
        (*ppch)++;
    }
    while (*ppch < *ppchEnd && _IsSpace((*ppchEnd)[-1]))
    {
        (*ppchEnd)--;
    }
}

//***   _GetBlock
// NOTES
//  Everything that isn't code is in one of these:
//
//      // ==WindhawkModReadme==
//      /*
//      # Title of the mod
//      */
//      // ==/WindhawkModReadme==
//
//  This returns what is between the first and the last line.
static BOOL _GetBlock(const MODSOURCE *pms, LPCSTR pszFirst, LPCSTR pszLast,
                      const char **ppch, const char **ppchEnd)
{
    const char *pchEnd = pms->pch + pms->cch;
    const char *pch = _FindText(pms->pch, pchEnd, pszFirst);
    if (pch)
    {
        pch = _FindText(pch, pchEnd, "\n");
    }
    *ppch = pch;
    *ppchEnd = pch ? _FindText(pch, pchEnd, pszLast) : NULL;
    return *ppchEnd != NULL;
}

// Takes off the comment marks
static BOOL _TrimComment(const char **ppch, const char **ppchEnd)
{
    _Trim(ppch, ppchEnd);
    if (*ppchEnd - *ppch < 4 || StrCmpNA(*ppch, "/*", 2) != 0 || StrCmpNA(*ppchEnd - 2, "*/", 2) != 0)
    {
        return FALSE;
    }
    *ppch += 2;
    *ppchEnd -= 2;
    return TRUE;
}

BOOL ModSource_GetReadme(const MODSOURCE *pms, const char **ppch, UINT *pcch)
{
    const char *pchEnd;
    if (!_GetBlock(pms, "// ==WindhawkModReadme==", "// ==/WindhawkModReadme==", ppch, &pchEnd) ||
        !_TrimComment(ppch, &pchEnd))
    {
        return FALSE;
    }

    _Trim(ppch, &pchEnd);
    *pcch = (UINT)(pchEnd - *ppch);
    return *pcch > 0;
}

// Gets the next line of the metadata, without the comment marks, and moves *ppch
// behind it
static void _GetLine(const char **ppch, const char *pchEnd, const char **ppchLine, const char **ppchLineEnd)
{
    const char *pchNext = *ppch;
    while (pchNext < pchEnd && *pchNext != '\n')
    {
        pchNext++;
    }

    *ppchLine = *ppch;
    *ppchLineEnd = pchNext;
    *ppch = (pchNext < pchEnd) ? pchNext + 1 : pchEnd;

    _Trim(ppchLine, ppchLineEnd);
    while (*ppchLine < *ppchLineEnd && **ppchLine == '/')
    {
        (*ppchLine)++;
    }
    _Trim(ppchLine, ppchLineEnd);
}

// returns:
//      what comes after the name, or '\0' if the line is about something else
static char _MatchName(const char *pchLine, const char *pchLineEnd, LPCSTR pszName)
{
    int cchName = lstrlenA(pszName);
    return (pchLineEnd - pchLine > cchName + 1 && *pchLine == '@' &&
            StrCmpNA(pchLine + 1, pszName, cchName) == 0) ? pchLine[cchName + 1] : '\0';
}

LPTSTR ModSource_GetMetadata(const MODSOURCE *pms, LPCSTR pszName, LPCTSTR pszSeparator)
{
    const char *pch;
    const char *pchEnd;
    if (!_GetBlock(pms, "// ==WindhawkMod==", "// ==/WindhawkMod==", &pch, &pchEnd))
    {
        return NULL;
    }

    // Nothing gets longer than the lines that it is from.  All of the separators
    // are shorter than what goes away in front of the text.
    int cchMax = (int)(pchEnd - pch) + 1;
    LPTSTR pszList = (LPTSTR)LocalAlloc(LMEM_FIXED, cchMax * sizeof(TCHAR));
    if (!pszList)
    {
        return NULL;
    }

    int cch = 0;
    BOOL fFound = FALSE;
    while (pch < pchEnd)
    {
        const char *pchLine;
        const char *pchLineEnd;
        _GetLine(&pch, pchEnd, &pchLine, &pchLineEnd);

        // n.b. a colon after the name is for the title in another language
        if (_IsSpace(_MatchName(pchLine, pchLineEnd, pszName)))
        {
            pchLine += lstrlenA(pszName) + 1;
            _Trim(&pchLine, &pchLineEnd);
            if (fFound)
            {
                lstrcpy(pszList + cch, pszSeparator);
                cch += lstrlen(pszSeparator);
            }
            cch += MultiByteToWideChar(CP_UTF8, 0, pchLine, (int)(pchLineEnd - pchLine),
                                       pszList + cch, cchMax - 1 - cch);
            fFound = TRUE;
        }
    }
    pszList[cch] = TEXT('\0');
    if (!fFound)
    {
        LocalFree(pszList);
        pszList = NULL;
    }
    return pszList;
}

void ModSource_GetInfo(const MODSOURCE *pms, MODINFO *pmod)
{
    pmod->pszTitle        = ModSource_GetMetadata(pms, "name", TEXT(", "));
    pmod->pszAuthor       = ModSource_GetMetadata(pms, "author", TEXT(", "));
    pmod->pszVersion      = ModSource_GetMetadata(pms, "version", TEXT(", "));
    pmod->pszDescription  = ModSource_GetMetadata(pms, "description", TEXT(", "));
    pmod->pszProcesses    = ModSource_GetMetadata(pms, "include", TEXT(", "));
    pmod->pszArchitecture = ModSource_GetMetadata(pms, "architecture", TEXT(", "));
    if (!pmod->pszAuthor)
    {
        pmod->pszAuthor = StrDup(SZ_NOAUTHOR);
    }
}

static void _Append(char **ppchTo, const char *pchFrom, const char *pchFromEnd)
{
    CopyMemory(*ppchTo, pchFrom, pchFromEnd - pchFrom);
    *ppchTo += pchFromEnd - pchFrom;
}

BOOL ModSource_Rename(const MODSOURCE *pms, LPCSTR pszIdSuffix, LPCSTR pszNameSuffix,
                      char **ppch, UINT *pcch)
{
    *ppch = NULL;
    *pcch = 0;

    const char *pch;
    const char *pchEnd;
    if (!_GetBlock(pms, "// ==WindhawkMod==", "// ==/WindhawkMod==", &pch, &pchEnd))
    {
        return FALSE;
    }

    // There is one title for every language
    UINT cLines = 1;
    for (const char *pchCount = pch; pchCount < pchEnd; pchCount++)
    {
        cLines += (*pchCount == '\n');
    }
    char *pchNew = (char *)LocalAlloc(LMEM_FIXED, pms->cch +
                                      cLines * max(lstrlenA(pszIdSuffix), lstrlenA(pszNameSuffix)));
    if (!pchNew)
    {
        return FALSE;
    }

    char *pchTo = pchNew;
    _Append(&pchTo, pms->pch, pch);
    while (pch < pchEnd)
    {
        const char *pchStart = pch;
        const char *pchLine;
        const char *pchLineEnd;
        _GetLine(&pch, pchEnd, &pchLine, &pchLineEnd);

        char chAfterName = _MatchName(pchLine, pchLineEnd, "name");
        LPCSTR pszSuffix = _IsSpace(_MatchName(pchLine, pchLineEnd, "id")) ? pszIdSuffix :
                           (_IsSpace(chAfterName) || chAfterName == ':') ? pszNameSuffix : "";
        _Append(&pchTo, pchStart, pchLineEnd);
        _Append(&pchTo, pszSuffix, pszSuffix + lstrlenA(pszSuffix));
        _Append(&pchTo, pchLineEnd, pch);
    }
    _Append(&pchTo, pchEnd, pms->pch + pms->cch);

    *ppch = pchNew;
    *pcch = (UINT)(pchTo - pchNew);
    return TRUE;
}

LPWSTR ModSource_GetSettings(const MODSOURCE *pms)
{
    const char *pch;
    const char *pchEnd;
    if (!_GetBlock(pms, "// ==WindhawkModSettings==", "// ==/WindhawkModSettings==", &pch, &pchEnd) ||
        !_TrimComment(&pch, &pchEnd))
    {
        return NULL;
    }

    // n.b. leave the spaces alone, the ones in front of the first line matter
    int cch = (int)(pchEnd - pch);
    int cwch = MultiByteToWideChar(CP_UTF8, 0, pch, cch, NULL, 0);
    LPWSTR pwz = (LPWSTR)LocalAlloc(LMEM_FIXED, (cwch + 1) * sizeof(WCHAR));
    if (pwz)
    {
        MultiByteToWideChar(CP_UTF8, 0, pch, cch, pwz, cwch);

        // The parser wants nothing but line feeds
        WCHAR *pwchTo = pwz;
        for (int i = 0; i < cwch; i++)
        {
            if (pwz[i] != L'\r')
            {
                *pwchTo++ = pwz[i];
            }
        }
        *pwchTo = L'\0';
    }
    return pwz;
}

LPWSTR ModSource_GetText(const MODSOURCE *pms)
{
    int cwch = MultiByteToWideChar(CP_UTF8, 0, pms->pch, pms->cch, NULL, 0);
    if (cwch == 0)
    {
        return NULL;
    }

    // An edit needs a carriage return in front of every line feed.  Convert it
    // into the second half of the buffer, there is always room in front of it.
    LPWSTR pwz = (LPWSTR)LocalAlloc(LMEM_FIXED, (2 * (SIZE_T)cwch + 1) * sizeof(WCHAR));
    if (pwz)
    {
        const WCHAR *pwchFrom = pwz + cwch;
        const WCHAR *pwchEnd = pwchFrom + cwch;
        WCHAR *pwchTo = pwz;
        MultiByteToWideChar(CP_UTF8, 0, pms->pch, pms->cch, pwz + cwch, cwch);

        while (pwchFrom < pwchEnd)
        {
            WCHAR wch = *pwchFrom++;
            if (wch == 0xFEFF || (wch == L'\r' && pwchFrom < pwchEnd && *pwchFrom == L'\n'))
            {
                continue;
            }

            // The compiler also ends the line at a carriage return without a line
            // feed.  Code must not look like it is a part of the comment before it.
            if (wch == L'\n' || wch == L'\r')
            {
                *pwchTo++ = L'\r';
                wch = L'\n';
            }
            *pwchTo++ = wch;
        }
        *pwchTo = L'\0';
    }
    return pwz;
}
