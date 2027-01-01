//---------------------------------------------------------------------------
// All of the versions of a mod that are on the web site
//---------------------------------------------------------------------------
#ifndef _MODVER_H
#define _MODVER_H

#include "mod.h"

class CJsonReader;

typedef struct tagMODVERSION
{
    TCHAR       szVersion[80];
    TCHAR       szNeeds[80];        // oldest Windhawk that it works with, may be empty
    double      dReleased;          // ms since 1970
} MODVERSION;

// File name on the web site, for Download_Start.  FALSE if the mod can't be there.
BOOL ModVersion_GetListPath(LPCTSTR pszId, LPWSTR pszPath, int cchPath);

// Reads the next one from that file, after BeginArray.  The oldest one comes first.
// FALSE at the end, and if there is something wrong with the file.
BOOL ModVersion_Read(CJsonReader *pjson, MODVERSION *pmv);

// Whether it can be a part of a file name
BOOL ModVersion_IsValid(LPCTSTR pszVersion);

// Something that the queue can install instead of the latest version.  It stays
// around until ModVersion_Terminate.  NULL if we are out of memory.
const MODINFO *ModVersion_Create(const MODINFO *pmod, LPCTSTR pszVersion);
void ModVersion_Terminate();

#endif  // _MODVER_H
