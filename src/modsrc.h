//---------------------------------------------------------------------------
// Source code of the mods, which has their readme in it
//
// Everything that has been downloaded stays in memory until the end, so that
// going back to a mod doesn't download it again.
//---------------------------------------------------------------------------
#ifndef _MODSRC_H
#define _MODSRC_H

#include "mod.h"

typedef struct tagMODSOURCE
{
    LPTSTR      pszId;
    char        *pch;               // UTF-8, not terminated
    UINT        cch;
} MODSOURCE;

class CModSources
{
public:
    CModSources();
    void Terminate();

    // NULL if we don't have it yet
    const MODSOURCE *Find(LPCTSTR pszId) const;

    // Takes over *ppch, if that works out
    BOOL Add(LPCTSTR pszId, char **ppch, UINT cch);

private:
    HDPA        _hdpaSources;       // MODSOURCE *
};

extern CModSources g_sources;

// File name on the web site, for Download_Start.  FALSE if the mod can't be
// there, because it is one that the user has made.
BOOL ModSource_GetPath(LPCTSTR pszId, LPWSTR pszPath, int cchPath);

// The Markdown part of it.  FALSE if the mod has none.
BOOL ModSource_GetReadme(const MODSOURCE *pms, const char **ppch, UINT *pcch);

// One of the lines at the top, like "// @name Title of the mod".  If there is
// more than one of them, the result has pszSeparator between them.  Free it with
// LocalFree.  NULL if there is no such line.
LPTSTR ModSource_GetMetadata(const MODSOURCE *pms, LPCSTR pszName, LPCTSTR pszSeparator);

// Fills in all of the strings that come from there, except for the id.  The ones
// that are missing are NULL, and ModInfo_Finish has to do the rest.
void ModSource_GetInfo(const MODSOURCE *pms, MODINFO *pmod);

// Makes a copy with something added to the end of the id and the title.  Free
// *ppch with LocalFree.  FALSE if this isn't a mod.
BOOL ModSource_Rename(const MODSOURCE *pms, LPCSTR pszIdSuffix, LPCSTR pszNameSuffix,
                      char **ppch, UINT *pcch);

// The YAML part of it.  Free it with LocalFree.  NULL if the mod has none.
LPWSTR ModSource_GetSettings(const MODSOURCE *pms);

// Text for an edit.  Free it with LocalFree.
LPWSTR ModSource_GetText(const MODSOURCE *pms);

#endif  // _MODSRC_H
