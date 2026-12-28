#requires -Version 7.0
param([string] $OutputDirectory)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
if (-not $IsWindows) { throw 'The Windows integration test requires Windows x64.' }
$root = (Resolve-Path -LiteralPath "$PSScriptRoot/../..").Path
$exe = Join-Path $root 'dist/win/PetVerse.exe'
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Run the windows:build target first.' }
if (-not $OutputDirectory) {
    $OutputDirectory = Join-Path $root ('dist/windows-test/' + [guid]::NewGuid().ToString('N'))
}
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
$output = (Resolve-Path -LiteralPath $OutputDirectory).Path
Write-Host "PetVerse self-test evidence: $output"

# Windows GUI binaries need an explicit wait. A different working directory
# also proves that the DLL and artwork resolve relative to the executable.
$start = [Diagnostics.ProcessStartInfo]::new($exe)
$start.UseShellExecute = $false
$start.WorkingDirectory = $output
$start.ArgumentList.Add('--self-test')
$start.ArgumentList.Add($output)
$process = [Diagnostics.Process]::Start($start)
try {
    if (-not $process.WaitForExit(90000)) {
        $process.Kill()
        throw 'The hidden Windows self-test timed out.'
    }
    if ($process.ExitCode -ne 0) {
        $reason = if (Test-Path -LiteralPath "$output/failure.txt") {
            Get-Content -LiteralPath "$output/failure.txt" -Raw
        } else { 'The executable did not report a reason.' }
        throw "Self-test failed ($($process.ExitCode)): $reason"
    }
} finally {
    $process.Dispose()
}

$report = Get-Content -LiteralPath "$output/report.json" -Raw | ConvertFrom-Json
$previews = @('adoption', 'pet', 'pat', 'chat', 'glide', 'wall-catch', 'rename', 'help', 'pet-150',
              'look', 'starplay', 'rest', 'peek-left', 'peek-right', 'climb', 'hang',
              'front', 'loaf', 'hover', 'run', 'pounce', 'swat', 'chase', 'chase-landing',
              'highfive', 'wash', 'yawn', 'roll', 'flutter', 'sneeze',
              'window-landing', 'window-moved', 'window-occluded', 'transitions')
if (-not $report.passed -or -not $report.hidden -or $report.abi -ne 1 -or
    $report.actions -ne 26 -or $report.tiles -ne 223 -or $report.physical_tiles -ne 232 -or
    $report.transition_tiles -ne 16 -or ($report.transition_seen -join ',') -ne ((223..238) -join ',') -or
    $report.tease_far_dx_pt -lt 128 -or $report.tease_run_dx_pt -lt 48 -or
    $report.tease_miss_floor -lt 4 -or $report.tease_miss_ledge -lt 2 -or
    $report.transitionTouches -ne 4 -or $report.chaseTiles -ne 16 -or
    $report.swatTiles -ne 4 -or $report.playRounds -ne 8 -or $report.waveResponses -lt 28 -or
    $report.zoneTouches -ne 24 -or $report.performanceTiles -ne 72 -or $report.replies -lt 12 -or
    $report.throws.Count -ne 5 -or $report.spreadMs -le 0 -or $report.tossMs -le ($report.spreadMs + 500) -or
    [math]::Abs($report.glideSpeed - 176) -gt 1 -or
    $report.windowLosses -ne 3 -or $report.floorSamples -ne 0 -or $report.flightSamples -le 0 -or
    ($report.flightSamples * 3) -ge $report.flightTicks -or
    $report.panels -ne 4 -or $report.firstFloorActivityMs -le 0 -or $report.clockTestMs -ne 360000 -or
    $report.reopens -ne 3 -or $report.pngs -ne $previews.Count) { throw 'Incomplete self-test report.' }
$timeline = Import-Csv -LiteralPath "$output/transitions.csv"
foreach ($size in 96, 104) {
    $tiles = $timeline | Where-Object { [int]$_.size -eq $size -and [int]$_.tile -ge 223 } |
        ForEach-Object { [int]$_.tile } | Sort-Object -Unique
    if (($tiles -join ',') -ne ((223..238) -join ',')) { throw "过渡帧时序不完整（$size 点）。" }
}
foreach ($name in $previews) {
    $bytes = [IO.File]::ReadAllBytes((Join-Path $output "$name.png"))
    if ($bytes.Length -lt 512 -or [BitConverter]::ToString($bytes, 0, 8) -ne '89-50-4E-47-0D-0A-1A-0A') {
        throw "Missing or invalid image: $name.png"
    }
}
Write-Host 'PASS: PetVerse Windows native windows, input, local DLL, persistence and PNG checks.'
