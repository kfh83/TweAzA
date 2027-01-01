//---------------------------------------------------------------------------
// New Mod, Edit, Fork and Compile
//
// Editing is up to a program that the user already has.  It gets a draft, which
// is a copy of the source code.  Nothing happens to the mod itself until somebody
// compiles that.  Windhawk keeps its own drafts in the same place.
//---------------------------------------------------------------------------
#ifndef _EDITOR_H
#define _EDITOR_H

#include "mod.h"
#include "modsrc.h"

//
// The program that opens the source code.  This is a path or a name, and can have
// arguments behind it.  Empty stands for Notepad.
//
// Saved for the user, not in Windhawk's options.  Setting it returns an error
// code, ERROR_FILE_NOT_FOUND if there is no such program.
//
#define CCH_MAXEDITOR       512

void Editor_GetCommand(LPTSTR pszCommand, int cchCommand);
LONG Editor_SetCommand(LPCTSTR pszCommand);

//---------------------------------------------------------------------------
// Drafts that have something in them that isn't installed
//---------------------------------------------------------------------------
typedef struct tagDRAFT
{
    MODINFO     mod;                // what the file says, except for the id
    TCHAR       szOwner[256];       // id of the mod that it is for
    TCHAR       szPath[MAX_PATH];
    FILETIME    ftChanged;
    BOOL        fInstalled;         // the mod is, but not with these changes
} DRAFT;

// Call this when somebody may have saved one, or with TRUE when g_library has
// changed.  FALSE if they are still the same, o.w. the old ones are gone.
BOOL Drafts_Refresh(BOOL fLibraryChanged);
int Drafts_GetCount();
const DRAFT *Drafts_Get(int iDraft);

// NULL if there is nothing new for this mod
const DRAFT *Drafts_Find(LPCTSTR pszOwner);

//---------------------------------------------------------------------------
// Commands
//---------------------------------------------------------------------------

// The frame gets this for every new draft, before the editor opens.  Sent, lParam
// is the path.
#define FM_SHOWDRAFT        (WM_APP + 13)

// Opens a sample
void Editor_NewMod(HWND hwnd);

// Opens the draft of an installed local mod, or makes one
void Editor_EditMod(HWND hwnd, const MODINFO *pmod);

// Opens a copy of a mod from the web site, with another id and title.  The mod
// doesn't have to be installed.
void Editor_ForkMod(HWND hwnd, LPCTSTR pszId, const MODSOURCE *pms);

void Editor_EditDraft(HWND hwnd, const DRAFT *pd);
void Editor_DeleteDraft(HWND hwnd, const DRAFT *pd);

// Puts it into the queue, that installs it if there are no errors in it
void Editor_CompileDraft(HWND hwnd, const DRAFT *pd);

// Call the first one when that has worked.  The draft goes on to belong to the
// mod, even if it has got another id.  The second one is for later, once there is
// time for a question.
void Editor_OnInstalled(const MODINFO *pmod);
void Editor_AskAboutOriginal(HWND hwnd, const MODINFO *pmod);

// Call this while g_library is still there
void Editor_Terminate();

#endif  // _EDITOR_H
