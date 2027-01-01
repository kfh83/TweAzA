//---------------------------------------------------------------------------
// Starting together with Windows
//---------------------------------------------------------------------------
#ifndef _STARTUP_H
#define _STARTUP_H

// NO Localize: we get this one then.  There is only the icon in the notification area until
// the user wants to see the window.
#define SZ_STARTUPARGUMENT  TEXT("/background")

// Whether this exe starts when the user logs on.  Not if it is another copy of it.
BOOL Startup_IsEnabled();

// Returns an error code
LONG Startup_Enable(BOOL fEnable);

#endif  // _STARTUP_H
