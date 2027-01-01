//---------------------------------------------------------------------------
// Mods that come from a file on this computer
//
// They always become local mods, which is what Windhawk calls the ones that are
// not from its web site.  All of the functions that return a UINT return a
// string with what is wrong, or 0.
//---------------------------------------------------------------------------
#ifndef _MODFILE_H
#define _MODFILE_H

#include "mod.h"
#include "modsrc.h"

#define FMF_DRAFT           0x0001  // from Editor_CompileDraft
#define FMF_FIRST           0x0002  // it hasn't been installed before

typedef struct tagFILEMOD
{
    MODINFO     mod;                // mod.pfile points to this
    LPTSTR      pszPath;            // NULL if the source code is in src
    MODSOURCE   src;                // no pszId
    UINT        uFlags;             // FMF_*
    LPTSTR      pszOldId;           // the mod had this id before, NULL if it is the same
} FILEMOD;

// Any text file will do, pms->pch gets what Windhawk wants to have.  Free that
// with LocalFree.  There is no pms->pszId.
UINT ModFile_Load(LPCTSTR pszPath, MODSOURCE *pms);

// The id of the mod with SZ_LOCALPREFIX, free it with LocalFree.  This also
// checks everything else that can be checked without the compiler.
UINT ModFile_GetId(const MODSOURCE *pms, LPTSTR *ppszId);

// The queue can hold on to these, they stay around until ModFile_Terminate.  The
// source code is not in there, installing the mod loads the file again.
// pszOldId can be NULL.
UINT ModFile_Create(LPCTSTR pszPath, UINT uFlags, LPCTSTR pszOldId, const MODINFO **ppmod);

// For source code that is not in a file of its own.  This makes a copy of it.
UINT ModFile_CreateFromSource(const MODSOURCE *pms, const MODINFO **ppmod);

// Gets the source code for either kind, in the same way as ModFile_Load
UINT ModFile_LoadSource(const FILEMOD *pfm, MODSOURCE *pms);
void ModFile_Terminate();

#endif  // _MODFILE_H
