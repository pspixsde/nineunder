# Build (incrementally) and start Nine Under from any PowerShell window.
#
#   .\scripts\run.ps1                    # build the dev preset, then play
#   .\scripts\run.ps1 --start play       # extra arguments go to NineUnder.exe
#   .\scripts\run.ps1 -NoBuild           # start the last build as-is
#   .\scripts\run.ps1 -BuildOnly         # build, don't start
#   .\scripts\run.ps1 -Preset release    # another CMake preset (debug / dev / release)
#
# It enters the Visual Studio x64 developer environment itself, so no special shell is needed.

[CmdletBinding(PositionalBinding = $false)] # so "--start play" never binds to -Preset
param(
    [switch]$NoBuild,
    [switch]$BuildOnly,
    [ValidateSet("debug", "dev", "release")]
    [string]$Preset = "dev",
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$GameArgs
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$Exe = Join-Path $Root "build\$Preset\game\NineUnder.exe"

function Enter-DevEnvironment {
    if (Get-Command cl.exe -ErrorAction SilentlyContinue) {
        return
    }
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) {
        throw "vswhere.exe not found: install Visual Studio 2022 (C++ tools). See README.md."
    }
    $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vsPath) {
        throw "No Visual Studio install with the C++ x64 tools was found."
    }
    $env:Path = "$(Split-Path $vswhere);$env:Path" # VsDevCmd calls vswhere by name
    Import-Module (Join-Path $vsPath "Common7\Tools\Microsoft.VisualStudio.DevShell.dll")
    Enter-VsDevShell -VsInstallPath $vsPath -SkipAutomaticLocation -DevCmdArguments "-arch=x64 -host_arch=x64" | Out-Null
}

function Initialize-Tools {
    if (-not $env:VCPKG_ROOT -and (Test-Path "C:\dev\vcpkg\scripts\buildsystems\vcpkg.cmake")) {
        $env:VCPKG_ROOT = "C:\dev\vcpkg"
    }
    if (-not (Get-Command ninja -ErrorAction SilentlyContinue)) {
        $ninja = "$env:LOCALAPPDATA\Programs\ninja\ninja.exe"
        if (Test-Path $ninja) {
            $env:Path = "$(Split-Path $ninja);$env:Path"
        }
    }
}

if (-not $NoBuild) {
    Enter-DevEnvironment
    Initialize-Tools
    Push-Location $Root
    try {
        if (-not (Test-Path (Join-Path $Root "build\$Preset\CMakeCache.txt"))) {
            cmake --preset $Preset
            if ($LASTEXITCODE -ne 0) { throw "CMake configure failed." }
        }
        cmake --build --preset $Preset
        if ($LASTEXITCODE -ne 0) { throw "Build failed." }
    } finally {
        Pop-Location
    }
}

if ($BuildOnly) {
    return
}
if (-not (Test-Path $Exe)) {
    throw "Not built yet: $Exe (run without -NoBuild)."
}
Write-Host "Starting $Exe $GameArgs" -ForegroundColor Cyan
if ($GameArgs) {
    & $Exe @GameArgs
} else {
    & $Exe
}
