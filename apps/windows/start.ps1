#requires -Version 7.0
$ErrorActionPreference = 'Stop'
if (-not $IsWindows) { throw 'PetVerse.exe requires Windows x64.' }
$directory = (Resolve-Path -LiteralPath "$PSScriptRoot/../../dist/win").Path
Start-Process -FilePath "$directory/PetVerse.exe" -WorkingDirectory $directory
