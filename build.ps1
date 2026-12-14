# Builds bin\version.dll (TSC2 No Reload) with MSVC x64.
# Usage: .\build.ps1 [-Install] [-Uninstall] [-Package] [-GameDir <folder of TheSinkingCity2.exe>]
#   -Install    copies version.dll + TSC2NoReload.ini next to the game's exe and removes the
#               old UE4SS-based 1.x files (dwmapi.dll, ue4ss folder) if they are present.
#   -Uninstall  removes version.dll, the ini and the log from the game folder.
#   -Package    writes bin\release\TSC2NoReload-<version>.zip.
param(
    [switch]$Install,
    [switch]$Uninstall,
    [switch]$Package,
    [string]$GameDir = "E:\SteamLibrary\steamapps\common\The Sinking City 2\PlayGround\Binaries\Win64"
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$exe = "TheSinkingCity2.exe"

function Assert-GameClosed {
    if (-not (Test-Path "$GameDir\$exe")) { throw "$exe not found in $GameDir (pass -GameDir)" }
    if (Get-Process ([IO.Path]::GetFileNameWithoutExtension($exe)) -ErrorAction SilentlyContinue) { throw "Close the game first." }
}

if ($Uninstall) {
    Assert-GameClosed
    foreach ($f in "version.dll", "TSC2NoReload.ini", "TSC2NoReload.log") {
        if (Test-Path "$GameDir\$f") { Remove-Item -Force "$GameDir\$f"; Write-Host "Removed $f" }
    }
    return
}

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
# vcvars64.bat runs vswhere by name, and its batch blocks break on some PATH entries
# (parentheses), so it gets a minimal PATH (this process only).
$env:PATH = "$(Split-Path $vswhere);$env:SystemRoot\system32;$env:SystemRoot;$env:SystemRoot\System32\WindowsPowerShell\v1.0"
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw "Visual Studio with the C++ x64 tools not found." }
$vcvars = Join-Path $vs "VC\Auxiliary\Build\vcvars64.bat"

$obj = "$root\bin\obj"
New-Item -ItemType Directory -Force $obj | Out-Null
$dll = "$root\bin\version.dll"

$cmd = @(
    "call `"$vcvars`" >nul",
    ("cl /nologo /std:c++17 /O2 /MT /W4 /GS /D_CRT_SECURE_NO_WARNINGS /DUNICODE /D_UNICODE " +
     "/Fo`"$obj\\`" `"$root\src\main.cpp`" kernel32.lib " +
     "/link /DLL /MACHINE:X64 /DEF:`"$root\src\version.def`" /OUT:`"$dll`" " +
     "/IMPLIB:`"$obj\version.lib`" /PDB:`"$obj\version.pdb`" /DEBUG")
) -join " && "
cmd /c $cmd
if ($LASTEXITCODE) { throw "build failed" }
Write-Host "Built $dll"

if ($Install) {
    Assert-GameClosed
    Copy-Item $dll $GameDir -Force
    if (-not (Test-Path "$GameDir\TSC2NoReload.ini")) { Copy-Item "$root\dist\TSC2NoReload.ini" $GameDir }
    # The 1.x bundle loaded UE4SS through dwmapi.dll; UE4SS is what crashes the updated game.
    if ((Test-Path "$GameDir\dwmapi.dll") -and (Test-Path "$GameDir\ue4ss")) {
        Write-Warning "UE4SS (dwmapi.dll + ue4ss) is still installed; it crashes the updated game. Remove it by hand."
    }
    Write-Host "Installed to $GameDir"
}

if ($Package) {
    $version = [regex]::Match((Get-Content "$root\src\version.h" -Raw), 'TNR_VERSION "([^"]+)"').Groups[1].Value
    $zip = "$root\bin\release\TSC2NoReload-$version.zip"
    New-Item -ItemType Directory -Force (Split-Path $zip) | Out-Null
    if (Test-Path $zip) { Remove-Item -Force $zip }
    # ZipFile with forward-slash entry names (Compress-Archive writes backslashes, which break on Linux).
    Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
    $z = [IO.Compression.ZipFile]::Open($zip, 'Create')
    try {
        $w = "PlayGround/Binaries/Win64"
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($z, $dll, "$w/version.dll")
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($z, "$root\dist\TSC2NoReload.ini", "$w/TSC2NoReload.ini")
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($z, "$root\README.md", "README.md")
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($z, "$root\LICENSE", "LICENSE")
    } finally { $z.Dispose() }
    Write-Host "Packaged $zip"
}
