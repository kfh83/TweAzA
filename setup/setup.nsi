;---------------------------------------------------------------------------
;
; setup.nsi
;
; Installs TweAzA, and Windhawk without its own window if there is none.  Build it with
; build.ps1, which passes everything that comes from somewhere else.
;
; There can only be one Windhawk on a computer, because the name of its service is always
; the same.  So if somebody has one already, we leave it alone.  Ours uses the same folder
; and the same key for the mods as the one with its own setup program, and either of them
; can take over from the other.
;
;   /S              no questions, installs everything
;   /D=C:\Folder    where to, has to be the last one
;   /WINDHAWK       from TweAzA, if Windhawk is missing.  Goes right to installing.
;   /UPDATE         from TweAzA, for a new version.  The same, but only replaces what is there
;                   already.  Windhawk keeps running if it is still the same version.
;
;---------------------------------------------------------------------------
Unicode true
ManifestSupportedOS all
ManifestDPIAware true
RequestExecutionLevel admin
SetCompressor /SOLID lzma

!include "FileFunc.nsh"
!include "LogicLib.nsh"
!include "Sections.nsh"
!include "WinVer.nsh"
!include "x64.nsh"

!addplugindir /x86-unicode "${OUT}\plugin"

;
; NO Localize: names
;
; WARNING!  The ones for the test have to be different from the real ones, every single
; one of them.  It runs on computers with a real Windhawk.
;
!ifdef TEST
    !define APPNAME     "TweAzA Test"
    !define APPKEY      "SOFTWARE\TweAzATest\TweAzA"
    !define APPWINDOW   "KhTestFrame"
    !define FILETYPE    "TweAzATest.Modpack"
    !define EXTENSION   ".twptest"
    !define WH_SERVICE  "TweAzATestWindhawk"
    !define WH_KEY      "SOFTWARE\TweAzATest\Windhawk"
    !define WH_FOLDER   "TweAzATest_Windhawk"
    !define USERFOLDER  "TweAzA_test"
    !define USERKEY     "Software\KhTest"
    !define MUTEX       "TweAzATestSetup"
    !define TASKFOLDER  "KhTest"
!else
    !define APPNAME     "TweAzA"
    !define APPKEY      "SOFTWARE\TweAzA"
    !define APPWINDOW   "TweAzAFrame"
    !define FILETYPE    "TweAzA.Modpack"
    !define EXTENSION   ".twp"
    !define WH_SERVICE  "Windhawk"
    !define WH_KEY      "SOFTWARE\Windhawk"
    !define WH_FOLDER   "Windhawk"
    !define USERFOLDER  "TweAzA"
    !define USERKEY     "Software\TweAzA"
    !define MUTEX       "TweAzASetup"
    !define TASKFOLDER  "TweAzA"                ; in startup.cpp
!endif
!define LONGNAME        "${APPNAME} Mod Manager"
!define UNINSTALLKEY    "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}"
!define WH_PROGRAM      "$INSTDIR\Windhawk\windhawk.exe"
!define WM_COMMAND      0x0111
!define IDM_FILE_EXIT   1003                    ; in resource.h

;
; NO Localize: permissions, the same ones that Windhawk's own setup program sets.  Its
; engine gets loaded into every process, also into the ones that can hardly do anything.
;
!define SD_SERVICE      "D:(A;;CCLCSWRPWPDTLOCRRC;;;SY)(A;;CCDCLCSWRPWPDTLOCRSDRCWDWO;;;BA)(A;;CCLCSWLOCRRC;;;IU)(A;;CCLCSWLOCRRC;;;SU)"
!define SD_DATA         "D:(A;OICIIO;GA;;;CO)(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;0x1200a9;;;BU)"
!define SD_READ         "D:(A;OICI;0x1200a9;;;WD)(A;OICI;0x1200a9;;;S-1-15-2-1)(A;OICI;0x1200a9;;;S-1-15-2-2)"
!define SD_WRITE        "D:(A;OICI;FA;;;WD)(A;OICI;FA;;;S-1-15-2-1)(A;OICI;FA;;;S-1-15-2-2)"
!define SD_READKEY      "D:(A;CI;KR;;;WD)(A;CI;KR;;;S-1-15-2-1)(A;CI;KR;;;S-1-15-2-2)"

Name "${APPNAME}"
Caption "${APPNAME} ${VERSION} Setup"
BrandingText "${LONGNAME} ${VERSION}"
OutFile "${OUTFILE}"
Icon "${ROOT}\skins\Default\app.ico"
UninstallIcon "${ROOT}\skins\Default\app.ico"
XPStyle on
ShowInstDetails nevershow
ShowUninstDetails nevershow
LicenseData "${OUT}\license.txt"
ComponentText "Check the components you want to install and uncheck the components you don't want to install. The compiler will be downloaded from the Internet (53 MB)."

VIProductVersion "${NUMBERS}"
VIAddVersionKey "ProductName" "${APPNAME}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "FileDescription" "${LONGNAME} Setup"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "kfh83"

Page license SkipPage
Page components SkipPage
Page directory SkipPage
Page instfiles
UninstPage uninstConfirm
UninstPage components
UninstPage instfiles

Var WindhawkOnly        ; 1 for /WINDHAWK
Var Update              ; 1 for /UPDATE
Var HasWindhawk         ; 1 if there is one that isn't ours
Var Error

;---------------------------------------------------------------------------
; Helpers
;---------------------------------------------------------------------------

; Shows $Error and ends the setup.  Nobody sees a message box with /S, so whoever has
; started us gets the text instead.
!macro _FAIL UN
    Function ${UN}Fail
        ${If} ${Silent}
            System::Call 'kernel32::GetStdHandle(i -11) p .r0'
            FileWrite $0 "$Error$\r$\n"
        ${Else}
            MessageBox MB_OK|MB_ICONSTOP "$Error"
        ${EndIf}
        SetErrorLevel 2
        Abort
    FunctionEnd
!macroend
!insertmacro _FAIL ""
!insertmacro _FAIL "un."

; For the things that have to work.  Call this right after a function of the plugin.
Function Check
    Pop $Error
    ${If} $Error != ""
        StrCpy $Error "Setup could not be completed.$\r$\n$\r$\n$Error"
        Call Fail
    ${EndIf}
FunctionEnd

; The program saves things when it exits, so ask it to do that itself
!macro _CLOSEAPP UN
    Function ${UN}CloseApp
        StrCpy $0 0
        ${DoWhile} $0 < 50
            FindWindow $1 "${APPWINDOW}"
            ${If} $1 <> 0
            ${AndIf} $0 = 0
                ; For an update the user knows that already
                ${If} $Update <> 1
                    MessageBox MB_OKCANCEL|MB_ICONINFORMATION "${APPNAME} has to be closed before Setup can continue. Click OK to close it now." /SD IDOK IDOK +2
                    Abort
                ${EndIf}
                SendMessage $1 ${WM_COMMAND} ${IDM_FILE_EXIT} 0 /TIMEOUT=5000
            ${EndIf}

            ; It is in use for a moment after the window is gone
            ClearErrors
            ${IfNot} ${FileExists} "$INSTDIR\TweAzA.exe"
                Return
            ${EndIf}
            FileOpen $2 "$INSTDIR\TweAzA.exe" a
            ${IfNot} ${Errors}
                FileClose $2
                Return
            ${EndIf}
            Sleep 200
            IntOp $0 $0 + 1
        ${Loop}
        StrCpy $Error "${APPNAME} is still running. Please close it and try again."
        Call ${UN}Fail
    FunctionEnd
!macroend
!insertmacro _CLOSEAPP ""
!insertmacro _CLOSEAPP "un."

!macro _INIT UN
    SetShellVarContext all
    ${If} ${RunningX64}
        SetRegView 64
    ${EndIf}
    System::Call 'kernel32::CreateMutexW(p 0, i 0, w "${MUTEX}") p .r0 ?e'
    Pop $0
    ${If} $0 = 183      ; ERROR_ALREADY_EXISTS
        StrCpy $Error "Setup is already running."
        Call ${UN}Fail
    ${EndIf}
!macroend

Function SkipPage
    ${If} $WindhawkOnly = 1
    ${OrIf} $Update = 1
        Abort
    ${EndIf}
FunctionEnd

;---------------------------------------------------------------------------
; TweAzA
;---------------------------------------------------------------------------
Section "${APPNAME} (required)" SEC_APP
    SectionIn RO
    Call CloseApp

    SetOutPath "$INSTDIR"
    ${If} ${IsNativeAMD64}
        File "${OUT}\app\x64\TweAzA.exe"
    ${Else}
        ; Also for ARM64, Windows 10 can't run the other one there
        File "${OUT}\app\x86\TweAzA.exe"
    ${EndIf}
    File /oname=License.txt "${ROOT}\LICENSE"
    WriteUninstaller "$INSTDIR\Uninstall.exe"

    ; TweAzA doesn't start without this one
    SetOutPath "$INSTDIR\Skins"
    File /r "${ROOT}\skins\Default"
    SetOutPath "$INSTDIR"

    ; TweAzA starts this if Windhawk is missing later on, and replaces it for an update.  Only
    ; we can write there.
    ${If} $EXEPATH != "$INSTDIR\Setup.exe"
        CopyFiles /SILENT "$EXEPATH" "$INSTDIR\Setup.exe"
    ${EndIf}
    WriteRegStr HKLM "${APPKEY}" "InstallDir" "$INSTDIR"
    WriteRegStr HKLM "${APPKEY}" "Setup" "$INSTDIR\Setup.exe"

    ; The user may have moved or deleted it since the last time
    ${If} $Update <> 1
        CreateShortcut "$SMPROGRAMS\${LONGNAME}.lnk" "$INSTDIR\TweAzA.exe"
    ${EndIf}

    WriteRegStr HKLM "${UNINSTALLKEY}" "DisplayName" "${LONGNAME}"
    WriteRegStr HKLM "${UNINSTALLKEY}" "DisplayVersion" "${VERSION}"
    WriteRegStr HKLM "${UNINSTALLKEY}" "DisplayIcon" "$INSTDIR\TweAzA.exe"
    WriteRegStr HKLM "${UNINSTALLKEY}" "Publisher" "kfh83"
    WriteRegStr HKLM "${UNINSTALLKEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKLM "${UNINSTALLKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegStr HKLM "${UNINSTALLKEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
    WriteRegDWORD HKLM "${UNINSTALLKEY}" "NoModify" 1
    WriteRegDWORD HKLM "${UNINSTALLKEY}" "NoRepair" 1
SectionEnd

;---------------------------------------------------------------------------
; Windhawk
;---------------------------------------------------------------------------

; The two files that say where everything is.  $0 is the path, $1 is what goes between the
; first and the last lines, $2 is what comes after the folder and the key.
Function WriteIni
    FileOpen $3 $0 w
    FileWriteUTF16LE /BOM $3 "[Storage]$\r$\nPortable=0$\r$\n$1"
    FileWriteUTF16LE $3 "AppDataPath=%ProgramData%\${WH_FOLDER}$2$\r$\n"
    FileWriteUTF16LE $3 "RegistryKey=HKLM\${WH_KEY}$2$\r$\n"
    FileClose $3
FunctionEnd

Section "Windhawk ${WH_VERSION}" SEC_WINDHAWK
    TwSetup::StopService "${WH_SERVICE}" "${WH_PROGRAM}"
    Call Check

    DetailPrint "Installing Windhawk..."
    SetOutPath "$INSTDIR\Windhawk"
    File "${OUT}\windhawk\*.*"
    File /r "${OUT}\windhawk\Engine"
    WriteRegDWORD HKLM "${APPKEY}" "Windhawk" 1

    StrCpy $0 "$INSTDIR\Windhawk\windhawk.ini"
    StrCpy $1 "CompilerPath=Compiler$\r$\nEnginePath=Engine\${WH_VERSION}$\r$\nUIPath=UI$\r$\n"
    StrCpy $2 ""
    Call WriteIni
    StrCpy $0 "$INSTDIR\Windhawk\Engine\${WH_VERSION}\engine.ini"
    StrCpy $1 ""
    StrCpy $2 "\Engine"
    Call WriteIni
    TwSetup::AddFolderAccess "$INSTDIR\Windhawk\Engine" "${SD_READ}"
    Call Check

    ; The folder for the mods.  $APPDATA is ProgramData here, see _INIT.
    StrCpy $4 "$APPDATA\${WH_FOLDER}"
    CreateDirectory "$4"
    TwSetup::SetFolderAccess "$4" "${SD_DATA}"
    Call Check
    CreateDirectory "$4\ModsSource"
    CreateDirectory "$4\Engine\ModsWritable"
    CreateDirectory "$4\Engine\Symbols"
    TwSetup::AddFolderAccess "$4\Engine" "${SD_READ}"
    Call Check
    TwSetup::AddFolderAccess "$4\Engine\ModsWritable" "${SD_WRITE}"
    Call Check
    TwSetup::AddFolderAccess "$4\Engine\Symbols" "${SD_WRITE}"
    Call Check
    FileOpen $3 "$4\Engine\warning.txt" w
    FileWrite $3 "Don't delete this folder, even if it's empty$\r$\n"
    FileClose $3
    SetOutPath "$4\Engine\Mods\32"
    File "${OUT}\modlibs\32\*.*"
    ${If} ${RunningX64}
        SetOutPath "$4\Engine\Mods\64"
        File "${OUT}\modlibs\64\*.*"
    ${EndIf}
    ${If} ${IsNativeARM64}
        SetOutPath "$4\Engine\Mods\arm64"
        File "${OUT}\modlibs\arm64\*.*"
    ${EndIf}
    SetOutPath "$INSTDIR"

    WriteRegStr HKLM "${WH_KEY}\Engine" "Warning" "Don't delete this key, even if it's empty"
    TwSetup::AddKeyAccess "${WH_KEY}\Engine" "${SD_READKEY}"
    Call Check

    ; Nobody needs its icon without its window.  The user may have changed that already.
    ReadRegDWORD $0 HKLM "${WH_KEY}\Settings" "HideTrayIcon"
    ${If} $0 == ""
        WriteRegDWORD HKLM "${WH_KEY}\Settings" "HideTrayIcon" 1
    ${EndIf}

    TwSetup::AddService "${WH_SERVICE}" "${WH_SERVICE}" "${WH_PROGRAM}" "-service" "${SD_SERVICE}"
    Call Check
    WriteRegStr HKLM "${APPKEY}" "WindhawkVersion" "${WH_VERSION}"
SectionEnd

Section "Compiler for local mods" SEC_COMPILER
    AddSize 475000
    StrCpy $5 "$INSTDIR\Windhawk"
    ReadRegStr $0 HKLM "${APPKEY}" "Compiler"
    ${If} $0 == "${COMPILER_HASH}"
    ${AndIf} ${FileExists} "$5\Compiler\bin\clang++.exe"
        Goto lDownloaded
    ${EndIf}

    ; n.b. not in the folder for temporary files, other programs can write there
    SetOutPath "$5"
lRetry:
    DetailPrint "Downloading the compiler..."
    TwSetup::Download "Downloading the compiler" "${COMPILER_URL}" "$5\compiler.7z" ${COMPILER_SIZE} "${COMPILER_HASH}"
    Pop $Error
    ${If} $Error != ""
        MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "The compiler could not be downloaded.$\r$\n$\r$\n$Error$\r$\n$\r$\nPlease check your Internet connection and try again. If you click Cancel, Setup will continue without the compiler. You can run Setup again later to install it." /SD IDCANCEL IDRETRY lRetry
        SetErrorLevel 3
        Goto lDone
    ${EndIf}

    DetailPrint "Extracting the compiler..."
    File "/oname=$PLUGINSDIR\7zr.exe" "${SEVENZR}"
    RMDir /r "$5\Compiler.new"
    nsExec::Exec '"$PLUGINSDIR\7zr.exe" x -y -bd "-o$5\Compiler.new" "$5\compiler.7z"'
    Pop $0
    Delete "$5\compiler.7z"
    ${If} $0 != 0
        RMDir /r "$5\Compiler.new"
        Push "The compiler could not be extracted. There may not be enough free space on the disk."
        Call Check
    ${EndIf}
    RMDir /r "$5\Compiler"
    ClearErrors
    Rename "$5\Compiler.new" "$5\Compiler"
    ${If} ${Errors}
        Push "The compiler could not be installed because some of its files are in use."
        Call Check
    ${EndIf}
    WriteRegStr HKLM "${APPKEY}" "Compiler" "${COMPILER_HASH}"

    ; Windhawk adds some files of its own
lDownloaded:
    SetOutPath "$5"
    File /r "${OUT}\windhawk\Compiler"
lDone:
    SetOutPath "$INSTDIR"
SectionEnd

; After the compiler, the mods may start using it right away
Section "-Start"
    ${If} ${SectionIsSelected} ${SEC_WINDHAWK}
!ifndef TEST
        DetailPrint "Starting Windhawk..."
        TwSetup::RunService "${WH_SERVICE}"
        Call Check
!endif
    ${EndIf}
SectionEnd

;---------------------------------------------------------------------------
; The rest
;---------------------------------------------------------------------------
; For everybody on this computer, TweAzA also looks for skins in its own folder.  It has
; its license in there with it.
Section "Ares skin" SEC_ARES
    SetOutPath "$INSTDIR\Skins"
    File /r "${ROOT}\skins\Ares"
    SetOutPath "$INSTDIR"
SectionEnd

Section "Shortcut on the desktop" SEC_DESKTOP
    CreateShortcut "$DESKTOP\${LONGNAME}.lnk" "$INSTDIR\TweAzA.exe"
SectionEnd

Section "Open modpacks (${EXTENSION}) with ${APPNAME}" SEC_FILETYPE
    WriteRegStr HKLM "Software\Classes\${FILETYPE}" "" "${APPNAME} Modpack"
    WriteRegStr HKLM "Software\Classes\${FILETYPE}\DefaultIcon" "" "$INSTDIR\TweAzA.exe,0"
    WriteRegStr HKLM "Software\Classes\${FILETYPE}\shell\open\command" "" '"$INSTDIR\TweAzA.exe" "%1"'
    WriteRegStr HKLM "Software\Classes\${EXTENSION}" "" "${FILETYPE}"
    ${RefreshShellIcons}
SectionEnd

Section "-Size"
    ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
    WriteRegDWORD HKLM "${UNINSTALLKEY}" "EstimatedSize" $0
SectionEnd

;---------------------------------------------------------------------------
; Callbacks
;---------------------------------------------------------------------------

; Takes out everything that isn't there, or that is the same as before
Function SelectForUpdate
    !insertmacro UnselectSection ${SEC_DESKTOP}
    !insertmacro UnselectSection ${SEC_FILETYPE}
    ${IfNot} ${FileExists} "$INSTDIR\Skins\Ares\skin.ini"
        !insertmacro UnselectSection ${SEC_ARES}
    ${EndIf}

    ; Replacing Windhawk unloads all of the mods for a moment
    ReadRegDWORD $0 HKLM "${APPKEY}" "Windhawk"
    ReadRegStr $1 HKLM "${APPKEY}" "WindhawkVersion"
    ${If} $0 <> 1
    ${OrIf} $1 == "${WH_VERSION}"
        !insertmacro UnselectSection ${SEC_WINDHAWK}
    ${EndIf}

    ; n.b. some of its files come with Windhawk
    ReadRegStr $1 HKLM "${APPKEY}" "Compiler"
    ${If} $0 <> 1
    ${OrIf} $1 == ""
        !insertmacro UnselectSection ${SEC_COMPILER}
    ${ElseIf} $1 == "${COMPILER_HASH}"
    ${AndIfNot} ${SectionIsSelected} ${SEC_WINDHAWK}
        !insertmacro UnselectSection ${SEC_COMPILER}
    ${EndIf}
FunctionEnd

Function .onInit
    !insertmacro _INIT ""
    ${IfNot} ${AtLeastWin7}
        StrCpy $Error "${APPNAME} needs Windows 7 or later."
        Call Fail
    ${EndIf}

    ; n.b. it isn't empty if there is a /D
    ${If} $INSTDIR == ""
        ReadRegStr $INSTDIR HKLM "${APPKEY}" "InstallDir"
    ${EndIf}
    ${If} $INSTDIR == ""
        ${If} ${RunningX64}
            StrCpy $INSTDIR "$PROGRAMFILES64\${APPNAME}"
        ${Else}
            StrCpy $INSTDIR "$PROGRAMFILES\${APPNAME}"
        ${EndIf}
    ${EndIf}

    StrCpy $WindhawkOnly 0
    ${GetParameters} $0
    ClearErrors
    ${GetOptions} $0 "/WINDHAWK" $1
    ${IfNot} ${Errors}
        StrCpy $WindhawkOnly 1
        SetAutoClose true
        !insertmacro UnselectSection ${SEC_ARES}
        !insertmacro UnselectSection ${SEC_DESKTOP}
        !insertmacro UnselectSection ${SEC_FILETYPE}
    ${EndIf}

    StrCpy $Update 0
    ClearErrors
    ${GetOptions} $0 "/UPDATE" $1
    ${IfNot} ${Errors}
        StrCpy $Update 1
        SetAutoClose true
        Call SelectForUpdate
    ${EndIf}

    ; Ours can be in another folder than the one of this setup, that is not ours then
    StrCpy $HasWindhawk 0
    TwSetup::GetService "${WH_SERVICE}"
    Pop $0
    ${If} $0 != ""
    ${AndIf} $0 != "${WH_PROGRAM}"
        StrCpy $HasWindhawk 1
        !insertmacro UnselectSection ${SEC_WINDHAWK}
        !insertmacro SetSectionFlag ${SEC_WINDHAWK} ${SF_RO}
        SectionSetText ${SEC_WINDHAWK} "Windhawk (already installed)"
        !insertmacro UnselectSection ${SEC_COMPILER}
        SectionSetText ${SEC_COMPILER} ""
    ${EndIf}
FunctionEnd

; The compiler goes into the folder of Windhawk
Function .onSelChange
    ${IfNot} ${SectionIsSelected} ${SEC_WINDHAWK}
        !insertmacro UnselectSection ${SEC_COMPILER}
    ${EndIf}
FunctionEnd

Function .onVerifyInstDir
    ; Uninstalling deletes folders in there, so nobody should pick a whole drive
    StrLen $0 $INSTDIR
    ${If} $0 < 4
        Abort
    ${EndIf}
FunctionEnd

Function .onInstSuccess
    ${IfNot} ${Silent}
        ${If} $WindhawkOnly = 0
        ${AndIf} $Update = 0
            MessageBox MB_YESNO|MB_ICONINFORMATION "${APPNAME} was installed successfully. Would you like to start it now?" IDYES lStart
            Return
        ${EndIf}
lStart:
!ifndef TEST
        ; n.b. not for the test, it would use the real mods
        Exec '"$INSTDIR\TweAzA.exe"'
!endif
    ${EndIf}
FunctionEnd

;---------------------------------------------------------------------------
; Uninstall
;---------------------------------------------------------------------------
Function un.onInit
    !insertmacro _INIT "un."

    ; The service says whose Windhawk it is.  Another one may have taken over, and has the
    ; mods now.
    TwSetup::GetService "${WH_SERVICE}"
    Pop $0
    StrCpy $HasWindhawk 0
    ${If} $0 != "${WH_PROGRAM}"
        StrCpy $HasWindhawk 1
    ${EndIf}
FunctionEnd

Section "un.${APPNAME}"
    SectionIn RO
    Call un.CloseApp

    ; Only the one that we have installed
    ReadRegDWORD $0 HKLM "${APPKEY}" "Windhawk"
    ${If} $0 = 1
        DetailPrint "Removing Windhawk..."
        TwSetup::RemoveService "${WH_SERVICE}" "${WH_PROGRAM}"
        Pop $Error
        ${If} $Error != ""
            StrCpy $Error "Windhawk could not be removed.$\r$\n$\r$\n$Error"
            Call un.Fail
        ${EndIf}

        ; The engine can stay in some of the processes for a while
        RMDir /r /REBOOTOK "$INSTDIR\Windhawk"
    ${EndIf}

    ; The user may have picked another program for it in the meantime
    ReadRegStr $0 HKLM "Software\Classes\${EXTENSION}" ""
    ${If} $0 == "${FILETYPE}"
        DeleteRegValue HKLM "Software\Classes\${EXTENSION}" ""
        DeleteRegKey /ifempty HKLM "Software\Classes\${EXTENSION}"
    ${EndIf}
    DeleteRegKey HKLM "Software\Classes\${FILETYPE}"
    ${RefreshShellIcons}

    TwSetup::RemoveTasks "${TASKFOLDER}" "$INSTDIR\TweAzA.exe"
    Delete "$DESKTOP\${LONGNAME}.lnk"
    Delete "$SMPROGRAMS\${LONGNAME}.lnk"
    ; Somebody may have put other ones there
    RMDir /r "$INSTDIR\Skins\Ares"
    RMDir /r "$INSTDIR\Skins\Default"
    RMDir "$INSTDIR\Skins"

    Delete "$INSTDIR\TweAzA.exe"
    Delete "$INSTDIR\License.txt"
    Delete "$INSTDIR\Setup.exe"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
    DeleteRegKey HKLM "${UNINSTALLKEY}"
    DeleteRegKey HKLM "${APPKEY}"
SectionEnd

Section /o "un.All mods, modpacks and settings"
    ${If} $HasWindhawk = 0
        RMDir /r /REBOOTOK "$APPDATA\${WH_FOLDER}"
        DeleteRegKey HKLM "${WH_KEY}"
    ${EndIf}
    SetShellVarContext current
    RMDir /r "$APPDATA\${USERFOLDER}"
    DeleteRegKey HKCU "${USERKEY}"
SectionEnd
