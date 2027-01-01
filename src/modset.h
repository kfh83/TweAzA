//---------------------------------------------------------------------------
// Makes the settings of an installed mod out of what its source code says about
// them, and the values that Windhawk has saved
//---------------------------------------------------------------------------
#ifndef _MODSET_H
#define _MODSET_H

#include "setval.h"

//
// The list has a row for every element that is in pstore, so it is only good
// for these values.  If there are more elements in pstoreMore they get empty
// rows, that is for the settings that a modpack has.
//
// A setting without a value is off, 0 or empty.  That is what the mod gets to
// see then, and not the default from its source code.
//
// returns:
//      FALSE if there is something in the text that we can't handle.  Free the
//      first one with ModSettings_Free, and the values with LocalFree.
//
BOOL ModSettings_Create(LPCTSTR pszYaml, const CStoredValues *pstore, const CStoredValues *pstoreMore,
                        MODSETTING **ppSettings, int *pcSettings, SETTINGVALUE **ppsv);

// Does nothing for NULL, no matter what the number is
void ModSettings_Free(MODSETTING *pSettings, int cSettings);

// What Windhawk saves for a mod that has just been installed.  FALSE if there is
// something in the text that we can't handle.
BOOL ModSettings_GetDefaults(LPCTSTR pszYaml, CStoredValues *pstore);

#endif  // _MODSET_H
