#requires -Version 7.0
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
if (-not $IsWindows) { throw 'Windows x64 is required. For cross-compilation use cross-build.sh.' }

$root = (Resolve-Path -LiteralPath "$PSScriptRoot/../..").Path
$include = Join-Path $root 'libs/contracts'
$assets = Join-Path $root 'assets/starmoon'
$target = if ($env:CARGO_TARGET_DIR) { $env:CARGO_TARGET_DIR } else { Join-Path $root 'target' }
$dll = Join-Path $target 'release/pet_core.dll'
if ($env:PV_EXCHANGE) {
    $include = (Resolve-Path -LiteralPath $env:PV_EXCHANGE).Path
    $assets = Join-Path $include 'starmoon'
    if (Test-Path -LiteralPath "$include/pet_core.dll") { $dll = Join-Path $include 'pet_core.dll' }
}
foreach ($file in @("$include/pet_core.h", $dll, "$assets/manifest.json", "$assets/portrait.png", "$assets/atlas.png")) {
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing build input: $file" }
}
$manifest = Get-Content -LiteralPath "$assets/manifest.json" -Raw -Encoding utf8 | ConvertFrom-Json
if ($manifest.schema -ne 1 -or $manifest.id -cne 'H.starmoon' -or $manifest.version -cne '0.3.0' -or
    $manifest.cell -ne 256 -or $manifest.columns -ne 8 -or $manifest.rows -ne 28 -or $manifest.baseline -ne 250 -or
    $manifest.facing -cne 'right' -or $manifest.hit -cne 'alpha' -or $manifest.actions.Count -ne 26 -or
    ($manifest.actions | Measure-Object -Property count -Sum).Sum -ne 223) {
    throw 'Unexpected starmoon manifest. Run the assets:verify target.'
}
$shows = @('touch.highfive', 'idle.wash', 'idle.yawn', 'play.roll', 'h.flutter', 'h.sneeze')
for ($i = 0; $i -lt $shows.Count; ++$i) {
    $action = $manifest.actions[20 + $i]
    $fps = if ($i -in 1..3) { 8 } else { 12 }
    if ($action.id -cne $shows[$i] -or $action.code -ne (21 + $i) -or $action.count -ne 12 -or
        $action.start -ne (151 + 12 * $i) -or $action.fps -ne $fps -or $action.loop -ne $false) {
        throw "Unexpected performance in the starmoon manifest at index $i."
    }
}

# Also work from a regular PowerShell prompt on a Windows build agent. Import
# the VS developer environment into this process only.
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue) -or
    -not (Get-Command rc.exe -ErrorAction SilentlyContinue) -or
    ($env:VSCMD_ARG_TGT_ARCH -and $env:VSCMD_ARG_TGT_ARCH -ne 'x64')) {
    $finder = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio/Installer/vswhere.exe'
    if (-not (Test-Path -LiteralPath $finder)) { throw 'Install Visual Studio C++ x64 Build Tools and a Windows SDK.' }
    $vs = & $finder -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) { throw 'The Visual Studio C++ x64 development workload is required.' }
    $batch = Join-Path $vs 'VC/Auxiliary/Build/vcvars64.bat'
    $environment = & $env:ComSpec /d /c ('call "{0}" >nul && set' -f $batch)
    if ($LASTEXITCODE) { throw 'Could not initialize the Visual Studio x64 developer environment.' }
    foreach ($entry in $environment) {
        if ($entry -match '^([^=]+)=(.*)$') {
            [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], 'Process')
        }
    }
}

$obj = Join-Path $root 'dist/obj/windows'
$out = Join-Path $root 'dist/win'
$resource = Join-Path $obj 'PetVerse.res'
$exe = Join-Path $out 'PetVerse.exe'
New-Item -ItemType Directory -Force -Path $obj, $out, "$out/starmoon" | Out-Null
$sources = (Get-ChildItem -LiteralPath "$PSScriptRoot/src", "$PSScriptRoot/tests" -Filter '*.cpp' -File).FullName
Push-Location -LiteralPath $PSScriptRoot
try {
    & node.exe "$PSScriptRoot/icon.mjs" "$assets/portrait.png" "$obj/PetVerse.ico"
    if ($LASTEXITCODE) { throw 'Could not pack the starmoon application icon.' }
    & rc.exe /nologo /d PV_HAS_ICON /i $obj "/fo$resource" PetVerse.rc
    if ($LASTEXITCODE) { throw "rc.exe failed with code $LASTEXITCODE" }
    Set-Location -LiteralPath $obj
    $options = @('/nologo', '/std:c++17', '/permissive-', '/EHsc', '/utf-8', '/W4', '/WX', '/O2', '/MT',
                 '/DUNICODE', '/D_UNICODE', '/D_WIN32_WINNT=0x0A00', "/I$include", "/Fe$exe")
    $link = @('/link', '/SUBSYSTEM:WINDOWS', '/MACHINE:X64', '/MANIFEST:NO', '/INCREMENTAL:NO',
              'gdiplus.lib', 'comctl32.lib', 'shcore.lib', 'shell32.lib', 'ole32.lib', 'uuid.lib',
              'gdi32.lib', 'user32.lib', 'dwmapi.lib')
    & cl.exe @options @sources $resource @link
    if ($LASTEXITCODE) { throw "cl.exe failed with code $LASTEXITCODE" }
} finally {
    Pop-Location
}
Copy-Item -LiteralPath $dll -Destination "$out/pet_core.dll" -Force
Get-ChildItem -LiteralPath $assets -Force | Copy-Item -Destination "$out/starmoon" -Recurse -Force
Write-Host "Built $exe"
