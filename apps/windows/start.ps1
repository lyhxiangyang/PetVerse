#requires -Version 7.0
param([string] $CharacterPack)
$ErrorActionPreference = 'Stop'
if (-not $IsWindows) { throw 'PetVerse.exe requires Windows x64.' }
$directory = (Resolve-Path -LiteralPath "$PSScriptRoot/../../dist/win").Path
$start = [Diagnostics.ProcessStartInfo]::new("$directory/PetVerse.exe")
$start.WorkingDirectory = $directory
$start.UseShellExecute = $false
if ($PSBoundParameters.ContainsKey('CharacterPack')) {
    if (-not $CharacterPack) { throw 'A preview requires a local character pack.' }
    $start.ArgumentList.Add('--character-pack')
    $start.ArgumentList.Add((Resolve-Path -LiteralPath $CharacterPack).Path)
}
[Diagnostics.Process]::Start($start) | Out-Null
