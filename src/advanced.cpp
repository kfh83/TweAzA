#include "precomp.h"
#include "advanced.h"
#include "library.h"
#include "resource.h"
#include "util.h"

// WARNING!  Must be in the same order as the ADV_* values
static const struct
{
    int     iType;
    UINT    idsName;
    UINT    idsDescription;
} c_rgAdvanced[] =
{
    { ST_GROUP, IDS_ADV_USER,           IDS_ADV_USERDESC },
    { ST_ENUM,  IDS_ADV_LOGGING,        IDS_ADV_LOGGINGDESC },
    { ST_JSON,  IDS_ADV_MODSETTINGS,    IDS_ADV_MODSETTINGSDESC },
    { ST_LINES, IDS_ADV_INCLUDE,        IDS_ADV_INCLUDEDESC },
    { ST_LINES, IDS_ADV_EXCLUDE,        IDS_ADV_EXCLUDEDESC },
    { ST_BOOL,  IDS_ADV_CUSTOMONLY,     IDS_ADV_CUSTOMONLYDESC },
    { ST_BOOL,  IDS_ADV_PATTERNS,       IDS_ADV_PATTERNSDESC },
};

C_ASSERT(ARRAYSIZE(c_rgAdvanced) == ADV_MAX);

const MODSETTING *Advanced_GetSettings(BOOL fUser)
{
    static MODSETTING s_rgss[ADV_MAX];
    static TCHAR s_rgszName[ADV_MAX][80];
    static TCHAR s_rgszDescription[ADV_MAX][256];
    static TCHAR s_szLogging[128];      // the choices, with a null after each one

    if (!s_rgss[ADV_LOGGING].pszName)
    {
        for (int i = 0; i < ADV_MAX; i++)
        {
            LoadString(g_hinst, c_rgAdvanced[i].idsName, s_rgszName[i], ARRAYSIZE(s_rgszName[i]));
            LoadString(g_hinst, c_rgAdvanced[i].idsDescription,
                       s_rgszDescription[i], ARRAYSIZE(s_rgszDescription[i]));
            s_rgss[i].iType          = c_rgAdvanced[i].iType;
            s_rgss[i].pszName        = s_rgszName[i];
            s_rgss[i].pszDescription = s_rgszDescription[i];
        }

        const UINT rgids[] = { IDS_ADV_LOGNONE, IDS_ADV_LOGMOD, IDS_ADV_LOGDETAILED };
        int cch = 0;
        for (int i = 0; i < ARRAYSIZE(rgids); i++)
        {
            cch += LoadString(g_hinst, rgids[i], s_szLogging + cch, ARRAYSIZE(s_szLogging) - cch) + 1;
        }
        s_rgss[ADV_LOGGING].pszChoices = s_szLogging;
        s_rgss[ADV_LOGGING].cChoices   = ARRAYSIZE(rgids);
    }
    s_rgss[ADV_USER].pszName = fUser ? s_rgszName[ADV_USER] : NULL;
    return s_rgss;
}

// *** CSettingsPage overrides ***

void CAdvancedPage::v_Load()
{
    LocalFree(_psvLoaded);
    _pSettings = Advanced_GetSettings(_pmod->fUserSettings);
    _cSettings = ADV_MAX;
    SettingValues_Create(_cSettings, g_library.GetMod(g_library.FindMod(_pmod))->psvAdvanced, &_psvLoaded);
}

BOOL CAdvancedPage::v_IsCurrent()
{
    return SettingValues_AreEqual(_pSettings, _cSettings, _psvLoaded,
                                  g_library.GetMod(g_library.FindMod(_pmod))->psvAdvanced);
}

BOOL CAdvancedPage::v_Save(const SETTINGVALUE *, const SETTINGVALUE *psvNew)
{
    return g_library.SetModAdvanced(g_library.FindMod(_pmod), psvNew);
}

void CAdvancedPage::v_OnButton(int iSetting, BOOL fSecond)
{
    if (iSetting == ADV_MODSETTINGS)
    {
        if (fSecond)
        {
            _SaveModSettings();
        }
        else
        {
            _LoadModSettings();
        }
    }
}

void CAdvancedPage::_LoadModSettings()
{
    LPTSTR psz = SettingValues_ToJson(_pmod, g_library.GetMod(g_library.FindMod(_pmod))->psv);
    if (psz)
    {
        _form.SetFieldText(ADV_MODSETTINGS, psz);
        LocalFree(psz);
    }
}

// n.b. this doesn't wait for Apply, that is only for the other options
void CAdvancedPage::_SaveModSettings()
{
    int iMod = g_library.FindMod(_pmod);
    LPTSTR psz = _form.GetFieldText(ADV_MODSETTINGS);
    SETTINGVALUE *psv;
    if (psz && SettingValues_Create(_pmod->cSettings, g_library.GetMod(iMod)->psv, &psv))
    {
        if (SettingValues_FromJson(_pmod, psz, psv))
        {
            if (g_library.SetModValues(iMod, psv))
            {
                _form.SetFieldText(ADV_MODSETTINGS, psz);   // there is nothing left to save
            }
        }
        else
        {
            ShowMessage(_hwnd, IDS_ADV_INVALIDDATA, NULL);
        }
        LocalFree(psv);
    }
    LocalFree(psz);
}
