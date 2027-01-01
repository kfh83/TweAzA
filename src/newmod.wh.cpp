// ==WindhawkMod==
// @id              new-mod
// @name            New Mod
// @description     Says in one line what the mod does
// @version         0.1
// @author          You
// @include         notepad.exe
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# New Mod
This text shows up in the Details tab. It can use
[Markdown](https://en.wikipedia.org/wiki/Markdown).

The sample adds a text to the title of every Notepad window. Compile it and turn
it on, then start Notepad to see it.

There is more about making mods in the
[documentation](https://github.com/ramensoftware/windhawk/wiki/Creating-a-new-mod).
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- suffix: " (modded)"
  $name: Text for the title
  $description: Goes to the end of the title
*/
// ==/WindhawkModSettings==

#include <string>

std::wstring g_suffix;

using SetWindowTextW_t = decltype(&SetWindowTextW);
SetWindowTextW_t SetWindowTextW_Original;
BOOL WINAPI SetWindowTextW_Hook(HWND hWnd, LPCWSTR lpString) {
    // Only the window itself, not the controls in it
    if (lpString && !(GetWindowLongW(hWnd, GWL_STYLE) & WS_CHILD)) {
        Wh_Log(L"%s", lpString);
        std::wstring title = lpString + g_suffix;
        return SetWindowTextW_Original(hWnd, title.c_str());
    }

    return SetWindowTextW_Original(hWnd, lpString);
}

void LoadSettings() {
    PCWSTR suffix = Wh_GetStringSetting(L"suffix");
    g_suffix = suffix;
    Wh_FreeStringSetting(suffix);
}

// The mod has been loaded into a process. Nothing is hooked if this returns
// FALSE.
BOOL Wh_ModInit() {
    Wh_Log(L"Init");

    LoadSettings();

    Wh_SetFunctionHook((void*)SetWindowTextW, (void*)SetWindowTextW_Hook,
                       (void**)&SetWindowTextW_Original);
    return TRUE;
}

// The mod is about to go away. The hooks are gone already.
void Wh_ModUninit() {
    Wh_Log(L"Uninit");
}

// The user has changed the settings.
void Wh_ModSettingsChanged() {
    Wh_Log(L"SettingsChanged");

    LoadSettings();
}
