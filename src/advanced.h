//---------------------------------------------------------------------------
// Advanced tab of the More Info pane
//
// Windhawk has the same few options for every mod.  They are not part of the
// settings that the author of the mod came up with, but they look the same, so
// they use the same form.
//---------------------------------------------------------------------------
#ifndef _ADVANCED_H
#define _ADVANCED_H

#include "settings.h"

enum
{
    ADV_USER = 0,                   // says that only this user has the settings.  Not a value.
    ADV_LOGGING,                    // iValue: 0 = none, 1 = mod logs, 2 = detailed
    ADV_MODSETTINGS,                // to load and save the other settings as text
    ADV_INCLUDE,
    ADV_EXCLUDE,
    ADV_CUSTOMONLY,
    ADV_PATTERNS,
    ADV_MAX
};

// ADV_MAX of them, in the same order as above.  ADV_USER has no name if fUser is FALSE, the
// form doesn't show it then.
const MODSETTING *Advanced_GetSettings(BOOL fUser);

class CAdvancedPage : public CSettingsPage
{
protected:
    // *** CSettingsPage overrides ***
    void v_Load();
    BOOL v_IsCurrent();
    BOOL v_Save(const SETTINGVALUE *psvOld, const SETTINGVALUE *psvNew);
    void v_OnButton(int iSetting, BOOL fSecond);

    void _LoadModSettings();
    void _SaveModSettings();
};

#endif  // _ADVANCED_H
