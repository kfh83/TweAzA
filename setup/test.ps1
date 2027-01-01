<#
    Installs and uninstalls the real thing, and checks that Windhawk works in between.

    WARNING!  This installs a service that loads itself into every process, and deletes all
    mods at the end.  It is only for computers that get thrown away afterwards, and it
    refuses to run on any other one.
#>
$ErrorActionPreference = "Stop"

if ($env:GITHUB_ACTIONS -ne "true" -or $env:RUNNER_ENVIRONMENT -ne "github-hosted")
{
    throw "This is only for the computers of GitHub"
}
if (Get-Service Windhawk -ErrorAction SilentlyContinue)
{
    throw "There is a Windhawk already"
}

$setup = Join-Path $PSScriptRoot "out\TweAzA_Setup.exe"
$folder = "$env:ProgramFiles\TweAzA"
$data = "$env:ProgramData\Windhawk"
$failed = 0

function Test-That([string]$what, [bool]$ok)
{
    Write-Host $(if ($ok) { "ok      $what" } else { "FAILED  $what" })
    if (-not $ok)
    {
        $script:failed++
    }
}

function Invoke-Silent([string]$program, [string]$arguments)
{
    $process = Start-Process $program -ArgumentList $arguments -Wait -PassThru
    Test-That "$(Split-Path $program -Leaf) $arguments returns 0, got $($process.ExitCode)" ($process.ExitCode -eq 0)
}

Write-Host "Installing"
Invoke-Silent $setup "/S"
$service = Get-Service Windhawk -ErrorAction SilentlyContinue
Test-That "the service is running" ($service -and $service.Status -eq "Running")
Test-That "TweAzA is there" (Test-Path "$folder\TweAzA.exe")
Test-That "the compiler is there" (Test-Path "$folder\Windhawk\Compiler\bin\clang++.exe")
Test-That "the winrt headers are there" (Test-Path "$folder\Windhawk\Compiler\include\winrt\base.h")
Test-That "the skin and its license are there" ((Test-Path "$folder\Skins\Ares\skin.ini") -and (Test-Path "$folder\Skins\Ares\GPL-2.0.txt"))
Test-That "the default skin and its license are there" ((Test-Path "$folder\Skins\Default\skin.ini") -and (Test-Path "$folder\Skins\Default\news.ico") -and (Test-Path "$folder\Skins\Default\LGPL-2.1.txt"))
Test-That "modpacks open with TweAzA" ((Get-ItemProperty "HKLM:\Software\Classes\.twp")."(default)" -eq "TweAzA.Modpack")

# A permission that is missing shows up here, the engine reads its keys in every process
Start-Sleep -Seconds 5
$ping = Start-Process "$env:SystemRoot\System32\ping.exe" "-n 30 127.0.0.1" -PassThru -WindowStyle Hidden
Start-Sleep -Seconds 5
$modules = (Get-Process -Id $ping.Id).Modules | ForEach-Object { $_.ModuleName }
Test-That "the engine gets loaded into a new process" ($modules -contains "windhawk.dll")
New-Item "HKLM:\SOFTWARE\Windhawk\Engine\Mods\test" -Force | Out-Null
Test-That "an administrator can add a mod" (Test-Path "HKLM:\SOFTWARE\Windhawk\Engine\Mods\test")
Remove-Item "HKLM:\SOFTWARE\Windhawk\Engine\Mods\test"

Write-Host "Installing over it"
Set-ItemProperty "HKLM:\SOFTWARE\Windhawk\Settings" HideTrayIcon 0
Invoke-Silent $setup "/S"
Test-That "the service is running again" ((Get-Service Windhawk).Status -eq "Running")
Test-That "the option is still the same" ((Get-ItemProperty "HKLM:\SOFTWARE\Windhawk\Settings").HideTrayIcon -eq 0)

Write-Host "Updating"
$shortcut = "$env:PUBLIC\Desktop\TweAzA Mod Manager.lnk"
Test-That "the shortcut was on the desktop" (Test-Path $shortcut)
Remove-Item $shortcut
Remove-Item "$folder\Skins" -Recurse
Remove-Item "$folder\License.txt"
$id = (Get-CimInstance Win32_Service -Filter "Name='Windhawk'").ProcessId
$update = Get-Content (Join-Path $PSScriptRoot "out\update.json") -Raw | ConvertFrom-Json
Test-That "update.json is about this setup" ((Get-FileHash $setup -Algorithm SHA256).Hash -eq $update.sha256)
Invoke-Silent "$folder\Setup.exe" "/UPDATE /S"
Test-That "the files are new" (Test-Path "$folder\License.txt")
Test-That "the shortcut doesn't come back" (-not (Test-Path $shortcut))
Test-That "the skin doesn't come back" (-not (Test-Path "$folder\Skins\Ares"))
Test-That "the default skin comes back" (Test-Path "$folder\Skins\Default\skin.ini")
Test-That "Windhawk was running all the time" ((Get-CimInstance Win32_Service -Filter "Name='Windhawk'").ProcessId -eq $id)

Write-Host "Uninstalling"
$action = New-ScheduledTaskAction -Execute "$folder\TweAzA.exe" -Argument "/background"
Register-ScheduledTask -TaskName "test" -TaskPath "\TweAzA\" -Action $action | Out-Null
Invoke-Silent "$folder\Uninstall.exe" "/S _?=$folder"
Test-That "the service is gone" (-not (Get-Service Windhawk -ErrorAction SilentlyContinue))
Test-That "Windhawk isn't running" (-not (Get-Process windhawk -ErrorAction SilentlyContinue))
Test-That "TweAzA is gone" (-not (Test-Path "$folder\TweAzA.exe"))
Test-That "nothing starts it anymore" (-not (Get-ScheduledTask -TaskPath "\TweAzA\" -ErrorAction SilentlyContinue))
Test-That "the skins are gone" (-not (Test-Path "$folder\Skins"))
Test-That "the mods are still there" (Test-Path $data)
Test-That "modpacks don't open with TweAzA anymore" (-not (Test-Path "HKLM:\Software\Classes\TweAzA.Modpack"))

if ($failed -gt 0)
{
    throw "$failed checks have failed"
}
Write-Host "Everything works"
