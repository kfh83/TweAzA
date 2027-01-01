//---------------------------------------------------------------------------
// The file with the modpacks of the user
//---------------------------------------------------------------------------
#ifndef _PACKFILE_H
#define _PACKFILE_H

typedef struct tagMODPACK MODPACK;

//
// Adds the modpacks to hdpaPacks, which is a list of MODPACK *.  All of their
// mods are in hdpaMissing, nobody has looked for them yet.
//
// returns:
//      ERROR_SUCCESS, also if there is no file.  ERROR_INVALID_DATA if it is
//      damaged, there is a copy of it with another name then.  After any other
//      error PackFile_Save fails too, so that we don't replace a file that we
//      haven't seen.
//
LONG PackFile_Load(HDPA hdpaPacks);

// Replaces the file.  If that fails, the old one is still there.
LONG PackFile_Save(HDPA hdpaPacks);

//
// The same kind of file, for somebody else.  Local mods are left out, because there
// is no way to get them, except for the ones in hdpaShared.  That is a list of
// PACKMOD * from the modpack, which have to be installed.  Their source code goes
// into the file.
//
// Importing adds to hdpaPacks in the same way as PackFile_Load, and also returns
// ERROR_INVALID_DATA if there is no modpack in the file.
//
LONG PackFile_Export(LPCTSTR pszPath, const MODPACK *ppack, HDPA hdpaShared);
LONG PackFile_Import(LPCTSTR pszPath, HDPA hdpaPacks);

#endif  // _PACKFILE_H
