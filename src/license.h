//---------------------------------------------------------------------------
// License dialog, for our own one and the ones of the skins
//---------------------------------------------------------------------------
#ifndef _LICENSE_H
#define _LICENSE_H

// pszSkin is NULL for our own with everything that we use, or the name of a skin that
// has one.  See Skin_GetLicenseFile.  It is empty for only the built-in icons.
void License_Show(HWND hwndOwner, LPCTSTR pszSkin);

#endif  // _LICENSE_H
