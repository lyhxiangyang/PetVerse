#requires -Version 7.0
param([string] $OutputDirectory)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
if (-not $IsWindows) { throw 'The Windows integration test requires Windows x64.' }
$root = (Resolve-Path -LiteralPath "$PSScriptRoot/../..").Path
$exe = Join-Path $root 'dist/win/PetVerse.exe'
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Run the windows:build target first.' }
$version = [Diagnostics.FileVersionInfo]::GetVersionInfo($exe)
if ($version.FileVersion -ne '0.8.0' -or $version.ProductVersion -ne '0.8.0' -or
    $version.FilePrivatePart -ne 10 -or $version.ProductPrivatePart -ne 10) {
    throw 'Unexpected PetVerse version resource.'
}
if (-not $OutputDirectory) {
    $OutputDirectory = Join-Path $root ('dist/windows-test/' + [guid]::NewGuid().ToString('N'))
}
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
$output = (Resolve-Path -LiteralPath $OutputDirectory).Path
Write-Host "PetVerse self-test evidence: $output"

# Windows GUI binaries need an explicit wait. A different working directory
# also proves that the DLL and artwork resolve relative to the executable.
function Invoke-HiddenPetTest {
    param([string[]] $Arguments, [string] $Evidence, [int] $Expected = 0)
    [IO.Directory]::CreateDirectory($Evidence) | Out-Null
    $start = [Diagnostics.ProcessStartInfo]::new($exe)
    $start.UseShellExecute = $false
    $start.WorkingDirectory = $Evidence
    foreach ($part in $Arguments) { $start.ArgumentList.Add($part) }
    $process = [Diagnostics.Process]::Start($start)
    try {
        if (-not $process.WaitForExit(90000)) {
            $process.Kill()
            throw 'The hidden Windows self-test timed out.'
        }
        if ($process.ExitCode -ne $Expected) {
            $reason = if (Test-Path -LiteralPath "$Evidence/failure.txt") {
                Get-Content -LiteralPath "$Evidence/failure.txt" -Raw
            } else { 'The executable did not report a reason.' }
            throw "Unexpected exit code $($process.ExitCode) in $Evidence. $reason"
        }
        if ($Expected -eq 1 -and ((Test-Path -LiteralPath "$Evidence/report.json") -or
            -not (Test-Path -LiteralPath "$Evidence/failure.txt" -PathType Leaf))) {
            throw "Invalid pack did not fail cleanly in $Evidence"
        }
    } finally {
        $process.Dispose()
    }
}

$dll = Join-Path $root 'dist/win/pet_core.dll'
function Get-PetBuildHashes {
    (Get-FileHash -LiteralPath $exe, $dll -Algorithm SHA256).Hash -join ' '
}
$before = Get-PetBuildHashes
Invoke-HiddenPetTest -Arguments @('--self-test', $output) -Evidence $output
$report = Get-Content -LiteralPath "$output/report.json" -Raw | ConvertFrom-Json
$previews = @('adoption', 'pet', 'pat', 'chat', 'glide', 'wall-catch', 'rename', 'help', 'pet-150',
              'look', 'starplay', 'rest', 'peek-left', 'peek-right', 'climb', 'hang',
              'front', 'loaf', 'hover', 'run', 'pounce', 'swat',
              'highfive', 'wash', 'yawn', 'roll', 'flutter', 'sneeze',
              'window-landing', 'window-moved', 'window-occluded', 'transitions', 'life')
if (-not $report.passed -or -not $report.hidden -or $report.abi -ne 1 -or
    $report.actions -ne 25 -or $report.tiles -ne 207 -or $report.physical_tiles -ne 209 -or
    $report.transition_tiles -ne 8 -or ($report.transition_seen -join ',') -ne ((207..214) -join ',') -or
    $report.pointer_delay_ms -ne 0 -or $report.hover_gate_ms -ne 200 -or
    $report.glide_tail_pt.Count -ne 4 -or $report.glide_last_quarter.Count -ne 4 -or
    $report.transitionTouches -ne 4 -or $report.swatTiles -ne 4 -or
    $report.zoneTouches -ne 24 -or $report.performanceTiles -ne 72 -or $report.replies -lt 12 -or
    $report.throws.Count -ne 5 -or $report.spreadMs -le 0 -or $report.tossMs -le ($report.spreadMs + 500) -or
    [math]::Abs($report.glideSpeed - 176) -gt 1 -or
    $report.windowLosses -ne 3 -or $report.floorSamples -ne 0 -or $report.flightSamples -le 0 -or
    ($report.flightSamples * 3) -ge $report.flightTicks -or
    $report.panels -ne 5 -or $report.autonomousShows -lt 15 -or $report.autonomy_replay_samples -ne 9600 -or
    $report.firstFloorActivityMs -le 0 -or $report.clockTestMs -ne 360000 -or
    -not $report.upgraded -or $report.reopens -ne 3 -or $report.pngs -ne $previews.Count) { throw 'Incomplete self-test report.' }
$life = $report.life
if ($life.api -ne 1 -or $life.bytes -ne 48 -or ($life.days -join ',') -ne '1,90,91,365,366,366' -or
    ($life.phases -join ',') -ne '1,1,2,2,3,3' -or $life.reunion_count -ne 1 -or
    [math]::Abs($life.reunion_dx) -gt 1e-6 -or $life.silent_next_ms -ne 0 -or
    $life.hidden_reunion_count -ne 0 -or -not $life.other_screen_visible -or -not $life.maximized_visible -or
    -not $life.current_fullscreen_hidden -or -not $life.resumed -or -not $life.foreground_resumed -or
    $life.locked_reunion_count -ne 1 -or -not $life.sweep_kept_reunion -or -not $life.hover_interrupted -or
    -not $life.long_name_fits) {
    throw 'Incomplete Life API, calendar, visibility or reunion evidence.'
}
$bubbles = $report.bubbles
if ($bubbles.welcome -ne 1 -or $bubbles.replies.Count -ne 3 -or
    ($bubbles.replies[0] -join ',') -cne '1,6,5,3' -or
    ($bubbles.replies[1] -join ',') -cne '2,6,4,2' -or
    ($bubbles.replies[2] -join ',') -cne '5,4,5,3' -or
    -not $bubbles.buttons_stable -or -not $bubbles.long_text_fits -or
    $bubbles.outlines -ne 6 -or $bubbles.theme_fonts.Count -ne 6 -or
    -not $bubbles.keyboard_reply -or $bubbles.composition_checks -ne 6 -or
    $bubbles.form_scales -ne 9 -or -not $bubbles.long_help_scroll) {
    throw 'Incomplete dialogue, native keyboard or form evidence.'
}
foreach ($font in $bubbles.theme_fonts) {
    if ([string]::IsNullOrWhiteSpace($font)) { throw 'Missing dialogue typeface.' }
}
$speech = $report.proactive
foreach ($field in 'default_off', 'preview_clean', 'focus_kept', 'manual_untouched', 'paused_reading',
                   'interrupted', 'cooldown_reopened', 'reply_once', 'signals_revoked', 'hidden_clean') {
    if ($speech.$field -isnot [bool] -or -not $speech.$field) { throw "Missing proactive check $field." }
}
if ($speech.variants -ne 6 -or $speech.lines -ne 36 -or $speech.invitations -ne 16 -or
    $speech.disabled_idle_reads -ne 0 -or $speech.idle_reads -lt 2 -or
    ($speech.durations_ms -join ',') -ne '6000,15000' -or
    ($speech.unanswered -join ',') -ne '1,1,2,0' -or
    ($speech.intervals_ms -join ',') -ne '3600000,10800000,3600000') {
    throw 'Incomplete speech delivery, consent or timing evidence.'
}
function Assert-PanelImage {
    param([string] $Name, [int] $Width, [int] $Height, [switch] $Bounded)
    $bytes = [IO.File]::ReadAllBytes((Join-Path $output "$Name.png"))
    if ($bytes.Length -lt 512 -or [BitConverter]::ToString($bytes, 0, 8) -ne '89-50-4E-47-0D-0A-1A-0A' -or
        $bytes[24] -ne 8 -or $bytes[25] -ne 6) { throw "Invalid RGBA image $Name.png" }
    $w = [System.Net.IPAddress]::NetworkToHostOrder([BitConverter]::ToInt32($bytes, 16))
    $h = [System.Net.IPAddress]::NetworkToHostOrder([BitConverter]::ToInt32($bytes, 20))
    if ($w -le 0 -or $h -le 0 -or $w -gt $Width -or $h -gt $Height -or
        (-not $Bounded -and ($w -ne $Width -or $h -ne $Height))) {
        throw "Unexpected dimensions for $Name.png"
    }
}
foreach ($style in 'cloud', 'ears', 'night', 'note', 'burst', 'mist') {
    Assert-PanelImage "bubbles/$style" 744 494
    Assert-PanelImage "bubbles/dark/$style" 808 558
    Assert-PanelImage "bubbles/compact/$style" 330 344 -Bounded
    Assert-PanelImage "bubbles/right/$style" 330 344 -Bounded
    $height = if ($style -in 'ears', 'note', 'burst') { 180 } else { 136 }
    Assert-PanelImage "proactive/$style" 640 (2 * $height)
    Assert-PanelImage "proactive/dark/$style" 704 (2 * $height + 64)
    foreach ($dpi in 96, 144, 192) {
        Assert-PanelImage "proactive/compact/$style-$dpi" (320 * $dpi / 96) ($height * $dpi / 96)
        Assert-PanelImage "proactive/scales/$style-$dpi" (320 * $dpi / 96) ($height * $dpi / 96)
    }
}
Assert-PanelImage 'proactive/accept' 320 136
Assert-PanelImage 'proactive/preview' 320 206
$bundled = Get-Content -LiteralPath "$root/dist/win/starmoon/manifest.json" -Raw -Encoding utf8 | ConvertFrom-Json
$lines = $bundled.proactive.lines
$invitations = @($lines | Where-Object { $_.PSObject.Properties['invite'] })
if ($lines.Count -ne $speech.lines -or $invitations.Count -ne $speech.invitations -or
    @(Get-ChildItem -LiteralPath "$output/proactive/lines" -Filter '*.png' -File).Count -ne
        ($lines.Count + $invitations.Count)) { throw 'Incorrect speech PNG count.' }
foreach ($line in $lines) {
    if ($line.PSObject.Properties['invite']) {
        Assert-PanelImage "proactive/lines/$($line.id)" 640 360
        Assert-PanelImage "proactive/lines/$($line.id)-yes" 640 272
    } else {
        Assert-PanelImage "proactive/lines/$($line.id)" 640 272
    }
}
Assert-PanelImage 'bubbles/narrow' 360 376 -Bounded
Assert-PanelImage 'bubbles/lines/welcome' 744 494
foreach ($group in 'greet', 'affection', 'joke') {
    foreach ($n in 1..4) { Assert-PanelImage "bubbles/lines/$group-$n" 744 494 }
}
foreach ($dpi in 96, 144, 192) {
    Assert-PanelImage "forms/adoption-$dpi" (416 * $dpi / 96) ([math]::Floor(523 * $dpi / 96 + 0.5))
    Assert-PanelImage "forms/rename-$dpi" (416 * $dpi / 96) (280 * $dpi / 96)
    Assert-PanelImage "forms/help-$dpi" (524 * $dpi / 96) (426 * $dpi / 96)
}
foreach ($name in 'scales/short-96', 'scales/short-144', 'scales/short-192', 'scales/long-96',
                  'scales/long-144', 'life', 'scales/small') {
    $bytes = [IO.File]::ReadAllBytes((Join-Path $output "$name.png"))
    $width = [System.Net.IPAddress]::NetworkToHostOrder([BitConverter]::ToInt32($bytes, 16))
    $height = [System.Net.IPAddress]::NetworkToHostOrder([BitConverter]::ToInt32($bytes, 20))
    if ($name -eq 'scales/small') {
        if ($width -gt 360 -or $height -gt 376) { throw 'Small screen bubble overflow.' }
    } else {
        $dpi = if ($name -eq 'life') { 192 } else { [int]($name.Split('-')[-1]) }
        if ($width -ne 372 * $dpi / 96 -or $height -ne [math]::Floor(247 * $dpi / 96 + 0.5)) {
            throw "Incorrect DPI for $name.png"
        }
    }
}
$tails = 35.72233, 35.72233, 38.62977, 38.62977
for ($i = 0; $i -lt 4; ++$i) {
    if ([math]::Abs($report.glide_tail_pt[$i] - $tails[$i]) -gt 0.001 -or
        $report.glide_last_quarter[$i] -lt 0.12 -or $report.glide_last_quarter[$i] -gt 0.26) {
        throw "Incorrect end-of-glide displacement at index $i."
    }
}
$timeline = Import-Csv -LiteralPath "$output/transitions.csv"
foreach ($size in 96, 104) {
    $tiles = $timeline | Where-Object { [int]$_.size -eq $size -and [int]$_.tile -ge 207 } |
        ForEach-Object { [int]$_.tile } | Sort-Object -Unique
    if (($tiles -join ',') -ne ((207..214) -join ',')) { throw "过渡帧时序不完整（$size 点）。" }
}
foreach ($name in $previews) {
    $bytes = [IO.File]::ReadAllBytes((Join-Path $output "$name.png"))
    if ($bytes.Length -lt 512 -or [BitConverter]::ToString($bytes, 0, 8) -ne '89-50-4E-47-0D-0A-1A-0A') {
        throw "Missing or invalid image: $name.png"
    }
}

& node.exe "$root/tools/test-star-extension.mjs" $exe
if ($LASTEXITCODE) { throw 'Starmoon manifest extension replay failed.' }

$packTests = Join-Path $root 'dist/pack-test'
$scratch = Join-Path $packTests ('网格 & 验证 ' + [guid]::NewGuid().ToString('N'))
$grids = Join-Path $scratch 'grids'
[IO.Directory]::CreateDirectory($scratch) | Out-Null
try {
    & node.exe "$root/assets/tests/grid.mjs" $grids
    if ($LASTEXITCODE) { throw 'Cannot generate the temporary geometry grids.' }
    $times = '0,59,60,69,70,179,180,199,200,289,290,319,320,399,400'
    $blink = '4,4,1,1,1,1,5,5,5,5,5,5,0,0,0'
    $flash = '6,6,6,6,1,1,1,1,8,8,6,6,6,6,0'
    $tap = '3,3,3,3,3,2,2,2,2,3,3,3,3,0,0'
    foreach ($stage in 'a', 'b') {
        $expanded = $stage -eq 'b'
        $dir = Join-Path $grids $stage
        $target = Join-Path $packTests $stage
        Invoke-HiddenPetTest -Arguments @('--self-test-pack', $dir, $target) -Evidence $target
        $result = Get-Content -LiteralPath "$target/report.json" -Encoding utf8 -Raw | ConvertFrom-Json
        $labels = if ($expanded) { '闪烁,变色' } else { '闪烁' }
        $hold = if ($expanded) { 7 } else { 0 }
        $rows = if ($expanded) { 3 } else { 2 }
        $clip = if ($expanded) { 'flash' } else { 'blink' }
        $zone = if ($expanded) { 'flash' } else { 'tap' }
        $tiles = if ($expanded) { $flash } else { $blink }
        $zoneTiles = if ($expanded) { $flash } else { $tap }
        $still = if ($expanded) { 8 } else { 5 }
        $reduced = (@($still) * 14 + @(0)) -join ','
        if (-not $result.passed -or $result.id -cne 'test.grid' -or $result.default_name -cne '校验' -or
            $result.welcome_bubble -ne 1 -or $result.greet_bubble -ne 1 -or
            $result.proactive_available -ne $false -or $result.speech_queries -ne 0 -or
            $result.hold_tile -ne $hold -or $result.cell -ne 128 -or $result.columns -ne 3 -or $result.rows -ne $rows -or $result.baseline -ne 112 -or
            ($result.menu -join ',') -cne $labels -or ($result.samples_ms -join ',') -cne $times -or
            $result.menu_clip -cne $clip -or $result.face_clip -cne $clip -or $result.zone_clip -cne $zone -or
            $result.end_clip -cne 'sit' -or ($result.menu_tiles -join ',') -cne $tiles -or
            ($result.face_tiles -join ',') -cne $tiles -or ($result.zone_tiles -join ',') -cne $zoneTiles -or
            ($result.reduced_tiles -join ',') -cne $reduced -or -not $result.alpha_hit -or
            -not $result.corner_passthrough -or [math]::Abs($result.ledge_error_pt) -gt 1e-6) {
            throw "Unexpected menu, click or timing evidence in pack $stage."
        }
        foreach ($image in 'face', 'menu') {
            $bytes = [IO.File]::ReadAllBytes("$target/$image.png")
            if ($bytes.Length -lt 128 -or [BitConverter]::ToString($bytes, 0, 8) -ne '89-50-4E-47-0D-0A-1A-0A' -or
                [BitConverter]::ToString($bytes, 16, 10) -ne '00-00-00-60-00-00-00-60-08-06') {
                throw "Missing 96px RGBA evidence for $image in pack $stage."
            }
        }
        if ((Get-PetBuildHashes) -ne $before) { throw 'EXE or DLL changed between pack tests.' }
    }

    # Exercise path and label quoting only on copies of the generated grid.
    $fixture = Join-Path $scratch '离线包'
    [IO.Directory]::CreateDirectory($fixture) | Out-Null
    foreach ($file in 'manifest.json', 'atlas.png', 'portrait.png') {
        Copy-Item -LiteralPath "$grids/a/$file" -Destination $fixture
    }
    $manifest = Join-Path $fixture 'manifest.json'
    $data = Get-Content -LiteralPath $manifest -Raw -Encoding utf8 | ConvertFrom-Json
    $data.manual[0].label = '闪 & 烁'
    [IO.File]::WriteAllText($manifest, ($data | ConvertTo-Json -Depth 100))
    $target = Join-Path $scratch '标题 & 路径'
    Invoke-HiddenPetTest -Arguments @('--self-test-pack', $fixture, $target) -Evidence $target
    $escaped = Get-Content -LiteralPath "$target/report.json" -Raw | ConvertFrom-Json
    if ($escaped.menu[0] -cne $data.manual[0].label) { throw 'Menu accelerator escaped incorrectly.' }
    Add-Member -InputObject $data -MemberType NoteProperty -Name welcomeBubble -Value 'night' -Force
    Add-Member -InputObject ($data.replies.greet[0]) -MemberType NoteProperty -Name bubble -Value 'mist' -Force
    [IO.File]::WriteAllText($manifest, ($data | ConvertTo-Json -Depth 100))
    $target = Join-Path $scratch '仅改样式'
    Invoke-HiddenPetTest -Arguments @('--self-test-pack', $fixture, $target) -Evidence $target
    $restyled = Get-Content -LiteralPath "$target/report.json" -Raw | ConvertFrom-Json
    if ($escaped.welcome_bubble -ne 1 -or $escaped.greet_bubble -ne 1 -or
        $restyled.welcome_bubble -ne 3 -or $restyled.greet_bubble -ne 6) {
        throw 'Changing only the dialogue styles did not reach the native panels.'
    }
    $data.manual = @()
    [IO.File]::WriteAllText($manifest, ($data | ConvertTo-Json -Depth 100))
    $target = Join-Path $scratch 'empty'
    Invoke-HiddenPetTest -Arguments @('--self-test-pack', $fixture, $target) -Evidence $target
    $empty = Get-Content -LiteralPath "$target/report.json" -Raw | ConvertFrom-Json
    if ($empty.menu.Count -or $empty.menu_tiles.Count -or $empty.menu_clip -or $empty.face_clip -cne 'blink') {
        throw 'Empty menu blocked an independent face tap.'
    }

    $junction = Join-Path $scratch 'junction'
    New-Item -ItemType Junction -Path $junction -Target $fixture | Out-Null
    try {
        $target = Join-Path $scratch 'reparse'
        Invoke-HiddenPetTest -Arguments @('--self-test-pack', $junction, $target) -Evidence $target -Expected 1
    } finally {
        [IO.Directory]::Delete($junction)
    }

    $atlas = Join-Path $fixture 'atlas.png'
    $data.sha256.'atlas.png' = '0' * 64
    [IO.File]::WriteAllText($manifest, ($data | ConvertTo-Json -Depth 100))
    $target = Join-Path $scratch 'mismatch'
    Invoke-HiddenPetTest -Arguments @('--self-test-pack', $fixture, $target) -Evidence $target -Expected 1
    $bytes = [IO.File]::ReadAllBytes($atlas)
    $bytes[45] = $bytes[45] -bxor 1
    [IO.File]::WriteAllBytes($atlas, $bytes)
    $data.sha256.'atlas.png' = (Get-FileHash -LiteralPath $atlas -Algorithm SHA256).Hash.ToLowerInvariant()
    [IO.File]::WriteAllText($manifest, ($data | ConvertTo-Json -Depth 100))
    $target = Join-Path $scratch 'corrupt'
    Invoke-HiddenPetTest -Arguments @('--self-test-pack', $fixture, $target) -Evidence $target -Expected 1
    [IO.File]::WriteAllText($manifest, '{"schema":3,"schema":3}')
    $target = Join-Path $scratch 'bad-json'
    Invoke-HiddenPetTest -Arguments @('--self-test-pack', $fixture, $target) -Evidence $target -Expected 1
    Invoke-HiddenPetTest -Arguments @('--self-test-pack', $fixture) -Evidence $scratch -Expected 2
    Invoke-HiddenPetTest -Arguments @('--self-test', '--character-pack') -Evidence $scratch -Expected 2
} finally {
    Remove-Item -LiteralPath $scratch -Recurse -Force
}
if ((Get-PetBuildHashes) -ne $before) { throw 'EXE or DLL changed during negative tests.' }
Write-Host "Verified unchanged SHA-256 for PetVerse.exe and pet_core.dll  $before"
Write-Host 'PASS  Windows hidden windows, persistence, gestures and dynamic pack replay.'
