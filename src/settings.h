//---------------------------------------------------------------------------
// Settings tab of the More Info pane
//---------------------------------------------------------------------------
#ifndef _SETTINGS_H
#define _SETTINGS_H

#include "cwndproc.h"
#include "setval.h"

// Sent by the form to the page
#define SFM_CHANGED         (WM_APP + 1)    // the user changed a value
#define SFM_BUTTON          (WM_APP + 2)    // wParam = index of the setting, lParam = second button.
                                            // Posted, this can replace all of the controls.

// What is known about the text of a row already.  Measuring it takes a while, and the form
// does that for every step while the frame is being sized.
typedef struct tagTEXTHEIGHT
{
    int     cxMin;                  // it is as high as cy if there is that much room for it
    int     cxMax;                  // 0 if nobody knows yet
    int     cy;
} TEXTHEIGHT;

typedef struct tagROWTEXT
{
    TEXTHEIGHT  thName;
    TEXTHEIGHT  thDescription;
    int         cxCombo;            // 0 if nobody knows yet
} ROWTEXT;

//
// One row for every setting: its name, its description and the control for it, from top to
// bottom.  Reset and Apply are in here too, but don't scroll.  The page gets their
// WM_COMMAND.
//
class CSettingsForm : public CImpDlgProc
{
public:
    CSettingsForm();

    // fKeepPos is for other settings of the same mod, o.w. this goes back to the top
    void SetSettings(const MODSETTING *pSettings, int cSettings, const SETTINGVALUE *psv, BOOL fKeepPos);

    // What to show if there are no settings
    void SetEmptyText(UINT ids);

    // For the names and for the descriptions.  Still belong to the caller.
    void SetFonts(HFONT hfontBold, HFONT hfontSmall) { _hfontBold = hfontBold; _hfontSmall = hfontSmall; }

    // Reset and Apply.  If the page takes them out of the form, the rows get their place.
    HWND GetResetButton() const { return _hwndReset; }
    HWND GetApplyButton() const { return _hwndApply; }

    // Changes the values that the user can change, the others stay the same
    void GetValues(SETTINGVALUE *psv);

    // For ST_JSON, that is not one of the values.  Free the text with LocalFree.
    void SetFieldText(int iSetting, LPCTSTR psz);
    LPTSTR GetFieldText(int iSetting);

    // The second one is for the button that adds an element to a list
    void FocusField(int iSetting);
    void FocusAddButton(int iSetting);

protected:
    // *** CImpDlgProc override ***
    INT_PTR v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _CreateRow(int iSetting, const SETTINGVALUE *psv);
    HWND _CreateRowControl(int iSetting, int iControl, LPCTSTR pszClass, LPCTSTR pszText,
                           DWORD dwStyle, DWORD dwExStyle);
    void _UpdateThemes();
    int _LayoutRows(int cxForm, BOOL fMove);
    void _Layout();
    void _UpdateScrollBar();
    void _ScrollTo(int yPos);
    void _EnsureVisible(int iSetting, HWND hwndControl);
    void _OnCommand(int id, UINT uCode, HWND hwndControl);
    void _OnVScroll(UINT uCode);

    const MODSETTING *_pSettings;
    int         _cSettings;
    ROWTEXT     *_prgText;          // one for every setting, may be NULL
    HWND        _hwndReset;
    HWND        _hwndApply;
    int         _yPos;              // scroll position in pixels
    int         _iWheelDelta;       // leftover from the last WM_MOUSEWHEEL
    BOOL        _fLoading;          // ignore change notifications
    HFONT       _hfontBold;         // these two may be NULL
    HFONT       _hfontSmall;
};

//
// The form, and what its buttons do.  Only for mods that are in g_library.
// CAdvancedPage has other settings in it.
//
// This doesn't use the settings in MODINFO, but makes its own.  The user can add elements
// to a list and take them out again, and there are other settings after that.  MODINFO
// gets those after Apply.
//
class CSettingsPage : public CImpDlgProc
{
public:
    CSettingsPage();
    void SetMod(const MODINFO *pmod);

    // Call this when somebody else may have changed the settings of the mod
    void Refresh();

protected:
    // *** CImpDlgProc override ***
    INT_PTR v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    // Fills in the three members below with what _pmod has now
    virtual void v_Load();

    // Whether that is still what it has
    virtual BOOL v_IsCurrent();

    // FALSE if they can't be saved.  The user already knows about it then.  When this
    // returns, the page may already be about another MODINFO.
    virtual BOOL v_Save(const SETTINGVALUE *psvOld, const SETTINGVALUE *psvNew);
    virtual void v_OnButton(int iSetting, BOOL fSecond);

    BOOL _BuildSettings(const CStoredValues *pstore);
    BOOL _AddElement(int iHeading, LPCTSTR pszElement, CStoredValues *pstore);
    void _ChangeList(int iHeading, BOOL fRemove);
    BOOL _CheckValues(const SETTINGVALUE *psv);
    void _Apply();
    void _SetChanged(BOOL fChanged);
    void _Layout();
    void _CreateFonts();

    CSettingsForm       _form;
    const MODINFO       *_pmod;
    const MODSETTING    *_pSettings;
    int                 _cSettings;
    SETTINGVALUE        *_psvLoaded;        // what the form has started out with
    MODSETTING          *_pOwnSettings;     // same as _pSettings, NULL if they are not ours
    CStoredValues       _storeSaved;        // what Windhawk has
    CStoredValues       _store;             // the same with our changes to the lists, but
                                            // without what is only in the form yet
    BOOL                _fNewLists;         // there are some
    BOOL                _fSaving;           // v_Save is what changes the mod
    HFONT               _hfontBold;
    HFONT               _hfontSmall;
};

#endif  // _SETTINGS_H
