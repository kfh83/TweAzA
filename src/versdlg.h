//---------------------------------------------------------------------------
// Mod > Install Other Version
//---------------------------------------------------------------------------
#ifndef _VERSDLG_H
#define _VERSDLG_H

#include "mod.h"

// FALSE for local mods, and while the mod is being installed
BOOL Versions_CanShow(const MODINFO *pmod);

// Lets the user pick one of the versions from the web site, and starts installing
// it.  The mod can be from the catalog or an installed one.
void Versions_Show(HWND hwnd, const MODINFO *pmod);

#endif  // _VERSDLG_H
