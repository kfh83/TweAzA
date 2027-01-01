//---------------------------------------------------------------------------
// Tools > Options: the settings of Windhawk itself, and our own ones
//---------------------------------------------------------------------------
#ifndef _OPTIONS_H
#define _OPTIONS_H

// The owner gets this when it has to look at our own options again.  Sent, the
// dialog may still be open.
#define FM_APPLYOPTIONS     (WM_APP + 14)

void Options_Show(HWND hwndOwner);

#endif  // _OPTIONS_H
