//---------------------------------------------------------------------------
// Whole files at once.  The first two return an error code.
//---------------------------------------------------------------------------
#ifndef _FILE_H
#define _FILE_H

// Free it with LocalFree, it isn't terminated.  ERROR_INVALID_DATA for a file
// that is empty or huge.
LONG LoadFile(LPCTSTR pszPath, char **ppch, UINT *pcch);

// Replaces the file in one step.  If that fails, the old one is still there.
LONG SaveFile(LPCTSTR pszPath, const char *pch, UINT cch);

// For a file, or a folder with everything in it.  FALSE if it is still there.
BOOL DeletePath(LPCTSTR pszPath, BOOL fRecycle);

#endif  // _FILE_H
