<#
    Builds setup\out\TweAzA_Setup.exe, and the update.json that goes into a release with it.
    The running copies of TweAzA look for that one, see src\update.cpp.

    Everything that isn't ours is downloaded to setup\cache, and is only used if its
    SHA-256 is the one below.  Windhawk's own setup program is never started, it is only
    taken apart.  Nothing gets installed on this computer.

    -Test       Other names for the service, the keys and the folders, and the service is
                never started.  For trying it out next to a real Windhawk.
    -SkipApp    Don't build TweAzA itself again
#>
param([switch]$Test, [switch]$SkipApp)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"        # o.w. downloads take forever
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$root  = Split-Path $PSScriptRoot
$cache = Join-Path $PSScriptRoot "cache"
$out   = Join-Path $PSScriptRoot "out"
$windhawk = "1.7.3"

$deps = "https://github.com/ramensoftware/windhawk-dependencies/releases/download/v1.6"
$files = @{
    nsis     = @("https://downloads.sourceforge.net/project/nsis/NSIS%203/3.11/nsis-3.11.zip",
                 "c7d27f780ddb6cffb4730138cd1591e841f4b7edb155856901cdf5f214394fa1")
    sevenzr  = @("https://github.com/ip7z/7zip/releases/download/26.07/7zr.exe",
                 "62eaefc9b69b9e9946438f552ba465521988c10611ed5e703e6bbb15747f2beb")
    sevenzip = @("https://github.com/ip7z/7zip/releases/download/26.07/7z2607-x64.exe",
                 "8e060d5a418d7f546bfe731676c8eccf7955f529f17b15a33bf4059200c37e49")
    windhawk = @("https://github.com/ramensoftware/windhawk/releases/download/v$windhawk/windhawk_setup.exe",
                 "5116cc1703384aac88b8d7a3b57f172aea5da32b6df7355fb2f8247d23813c8f")
    license  = @("https://raw.githubusercontent.com/ramensoftware/windhawk/v$windhawk/LICENSE",
                 "ca24ebc0d4fa9c155c6f9459dd1db7d762c09c0200b3793d00b5d09e60abf431")
    winrt    = @("$deps/winrt_winui2_2.8.7_winui3_1.7.250401001.7z",
                 "43870ab78640c7c62d1825a3d39532f3bf78a4fe3895173a1615f521c82f55b3")
}

# This one is large, so it is downloaded while installing
$compiler = @("$deps/windhawk-compiler-1.6.7z", 55975130,
              "16352e7dfa65d092af7b7113ddf6cae695e3678da500e611828c1bf2a7d9a2d0")

function Get-Cached([string]$name)
{
    $url, $hash = $files[$name]
    $path = Join-Path $cache ("$name-" + $hash.Substring(0, 8) + [IO.Path]::GetExtension(([uri]$url).AbsolutePath))
    if (-not (Test-Path $path))
    {
        Write-Host "Downloading $url"
        Invoke-WebRequest $url -OutFile "$path.part" -UseBasicParsing -UserAgent "curl"
        Move-Item "$path.part" $path
    }
    if ((Get-FileHash $path -Algorithm SHA256).Hash -ne $hash)
    {
        throw "$path is not the file that we expect, delete it and try again"
    }
    return $path
}

function Invoke-Tool([string]$program, [string[]]$arguments)
{
    & $program @arguments | Out-Host
    if ($LASTEXITCODE -ne 0)
    {
        throw "$program has failed with $LASTEXITCODE"
    }
}

New-Item $cache, $out -ItemType Directory -Force | Out-Null

# Tools
$nsis = Join-Path $cache "nsis-3.11"
if (-not (Test-Path "$nsis\makensis.exe"))
{
    Expand-Archive (Get-Cached nsis) $cache -Force
}
$sevenzr = Get-Cached sevenzr
$sevenzip = Join-Path $cache "7zip"
if (-not (Test-Path "$sevenzip\7z.exe"))
{
    Invoke-Tool $sevenzr @("x", "-y", "-bso0", "-o$sevenzip", (Get-Cached sevenzip))
}

# What we need from Windhawk.  This puts the files where they go on the computer of the
# user, $R1 is the version in its setup program.
$payload = Join-Path $out "windhawk"
$temp = Join-Path $out "temp"
foreach ($folder in $payload, $temp)
{
    if (Test-Path $folder)
    {
        Remove-Item $folder -Recurse -Force
    }
}
Invoke-Tool "$sevenzip\7z.exe" @("x", "-y", "-bso0", "-o$temp", (Get-Cached windhawk), "-x!UI")
New-Item "$payload\Engine" -ItemType Directory -Force | Out-Null
foreach ($name in "windhawk.exe", "windhawk-x64-helper.exe", "command-line.txt")
{
    Move-Item -LiteralPath "$temp\$name" $payload
}
Move-Item -LiteralPath "$temp\Engine\`$R1" "$payload\Engine\$windhawk"
Move-Item -LiteralPath "$temp\Compiler" "$payload\Compiler"
Invoke-Tool $sevenzr @("x", "-y", "-bso0", "-o$payload\Compiler\include\winrt", (Get-Cached winrt))
Copy-Item (Get-Cached license) "$payload\LICENSE.txt"
Remove-Item $temp -Recurse -Force

# Mods load these from a folder of their own
foreach ($pair in @("32", "i686"), @("64", "x86_64"), @("arm64", "aarch64"))
{
    $from = "$payload\Compiler\$($pair[1])-w64-mingw32\bin"
    $to = New-Item "$out\modlibs\$($pair[0])" -ItemType Directory -Force
    Copy-Item "$from\libc++.dll" "$to\libc++.whl"
    Copy-Item "$from\libunwind.dll" "$to\libunwind.whl"
    Copy-Item "$from\windhawk-mod-shim.dll" $to
}

# Our own programs.  Not in the bin folder, somebody may be using the one in there.
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$msbuild = & $vswhere -latest -requires Microsoft.Component.MSBuild -find "MSBuild\**\Bin\MSBuild.exe" | Select-Object -First 1
if (-not $SkipApp)
{
    foreach ($platform in "x64", "x86")
    {
        Invoke-Tool $msbuild @("$root\TweAzA.sln", "-nologo", "-v:minimal", "-m", "-p:Configuration=Release", "-p:Platform=$platform",
                               "-p:OutDir=$out/app/$platform/", "-p:IntDir=$out/obj/$platform/")
    }
}
Invoke-Tool $msbuild @("$PSScriptRoot\plugin\twsetup.vcxproj", "-nologo", "-v:minimal", "-p:Configuration=Release", "-p:Platform=Win32")

# The version is the one of TweAzA
$header = Get-Content "$root\src\version.h" -Raw -Encoding UTF8
$version = [regex]::Match($header, '#define VERSION_TEXT\s+"([\w.-]+)"').Groups[1].Value
$numbers = [regex]::Match($header, '#define VERSION_NUMBERS\s+(\d+,\d+,\d+,\d+)\s').Groups[1].Value.Replace(",", ".")
if (-not $version -or -not $numbers)
{
    throw "There is something wrong with the version in src\version.h"
}

# Both licenses on one page, the whole one of Windhawk gets installed with it
$text = (Get-Content "$root\LICENSE" -Raw -Encoding UTF8).Trim() + @"


--------------------------------------------------------------------------

Setup can also install Windhawk $windhawk by Ramen Software, which TweAzA needs to run
your mods. Windhawk is licensed under the GNU General Public License, version 3.
The license is in the Windhawk folder after the installation. The source code is
available here:

    https://github.com/ramensoftware/windhawk/tree/v$windhawk

The icons in the default skin are from the Crystal Project by Everaldo Coelho, with
changes. They are licensed under the GNU Lesser General Public License, version 2.1. The
license and a list of the changes are in the folder of the skin after the installation.

The Ares skin is by the Ares Dev Team, with changes. It is licensed under the GNU General
Public License, version 2. The license and a list of the changes are in the folder of the
skin after the installation.

Setup uses 7-Zip by Igor Pavlov, which is licensed under the GNU Lesser General Public
License. Its source code is available on www.7-zip.org.
"@
[IO.File]::WriteAllText("$out\license.txt", $text.Replace("`r", "").Replace("`n", "`r`n"), [Text.Encoding]::Unicode)

$name = if ($Test) { "TweAzA_Setup_Test.exe" } else { "TweAzA_Setup.exe" }
$arguments = @("-V3", "-WX", "-NOCD", "-DROOT=$root", "-DOUT=$out", "-DSEVENZR=$sevenzr", "-DOUTFILE=$out\$name",
               "-DVERSION=$version", "-DNUMBERS=$numbers", "-DWH_VERSION=$windhawk",
               "-DCOMPILER_URL=$($compiler[0])", "-DCOMPILER_SIZE=$($compiler[1])", "-DCOMPILER_HASH=$($compiler[2])")
if ($Test)
{
    $arguments += "-DTEST"
}
Invoke-Tool "$nsis\makensis.exe" ($arguments + "$PSScriptRoot\setup.nsi")

# TweAzA doesn't download anything larger, see CCH_MAXFILE in src\download.cpp
$setup = Get-Item "$out\$name"
if ($setup.Length -gt 32MB)
{
    throw "The setup program is too large for updates"
}
if (-not $Test)
{
    $update = [ordered]@{
        version = $version
        numbers = $numbers
        size    = $setup.Length
        sha256  = (Get-FileHash $setup.FullName -Algorithm SHA256).Hash.ToLower()
    }
    [IO.File]::WriteAllText("$out\update.json", ($update | ConvertTo-Json))
}
$setup | Select-Object FullName, Length
