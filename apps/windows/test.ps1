#requires -Version 7.0
param([string] $OutputDirectory)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
if (-not $IsWindows) { throw 'The Windows integration test requires Windows x64.' }
$root = (Resolve-Path -LiteralPath "$PSScriptRoot/../..").Path
$exe = Join-Path $root 'dist/win/PetVerse.exe'
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Run the windows:build target first.' }
$version = [Diagnostics.FileVersionInfo]::GetVersionInfo($exe)
if ($version.FileVersion -ne '0.18.0' -or $version.ProductVersion -ne '0.18.0' -or
    $version.FilePrivatePart -ne 20 -or $version.ProductPrivatePart -ne 20) {
    throw 'Unexpected PetVerse version resource.'
}
if (-not $OutputDirectory) {
    $OutputDirectory = Join-Path $root ('dist/windows-test/' + [guid]::NewGuid().ToString('N'))
}
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
$output = (Resolve-Path -LiteralPath $OutputDirectory).Path
Write-Host 'Running the isolated PetVerse self-test.'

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
            throw "Unexpected exit code $($process.ExitCode). $reason"
        }
        if ($Expected -eq 1 -and ((Test-Path -LiteralPath "$Evidence/report.json") -or
            -not (Test-Path -LiteralPath "$Evidence/failure.txt" -PathType Leaf))) {
            throw "Invalid pack did not fail cleanly."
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
if ($report.desktop.runtime -cne 'windows' -or $report.desktop.input -cne 'synthetic' -or
    $report.desktop.precision -cne 'unavailable' -or $report.desktop.exact_frames -ne 0) {
    throw 'Windows integration requires a native runtime and simulated desktop inputs.'
}
$previews = @('adoption', 'pet', 'pat', 'chat', 'glide', 'wall-catch', 'rename', 'help', 'pet-150',
              'look', 'starplay', 'rest', 'peek-left', 'peek-right', 'climb', 'hang',
              'front', 'loaf', 'hover', 'run', 'pounce', 'swat',
              'highfive', 'wash', 'yawn', 'roll', 'flutter', 'sneeze',
              'window-landing', 'window-moved', 'window-occluded', 'transitions', 'life')
if (@(Get-ChildItem -LiteralPath $output -File -Filter '*.png').Count -ne $previews.Count) {
    throw 'Unexpected root PNG count.'
}
if (-not $report.passed -or -not $report.hidden -or $report.abi -ne 2 -or
    $report.actions -ne 86 -or $report.tiles -ne 258 -or $report.physical_tiles -ne 256 -or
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
    $report.PSObject.Properties['upgraded'] -or $report.reopens -ne 3 -or $report.pngs -ne $previews.Count) { throw 'Incomplete self-test report.' }
& node.exe "$PSScriptRoot/tests/play-report.mjs" $output "$root/dist/win"
if ($LASTEXITCODE) { throw 'Invalid Windows management, play, roam, ledge, chain, bubble or companion report or native previews.' }
& node.exe "$PSScriptRoot/tests/blow-report.mjs" $output
if ($LASTEXITCODE) { throw 'Bubble evidence accepted a malformed report or image.' }
$adoption = $report.adoption
$checks = 'initial_empty', 'cancel_clean', 'can_repick', 'keyboard', 'default_names', 'custom_names',
          'reopened', 'preferences', 'single_only', 'wrong_pack_rejected', 'preview_isolated', 'silent_start'
if ($adoption -isnot [pscustomobject] -or $adoption.mode -isnot [long] -or $adoption.mode -ne 3 -or
    $adoption.packs -isnot [array] -or $adoption.packs.Count -ne 2 -or
    $adoption.packs[0] -isnot [string] -or $adoption.packs[1] -isnot [string] -or
    $adoption.packs[0] -cne 'fb6c7cf4-b606-4283-8bf0-b0661dcdba05' -or
    $adoption.packs[1] -cne '75e07656-3743-44e9-9d76-f0a1153be1d3' -or
    @($adoption.PSObject.Properties).Count -ne ($checks.Count + 2)) {
    throw 'Unexpected SINGLE mode, adoption fields or pack order.'
}
foreach ($field in $checks) {
    if ($adoption.$field -isnot [bool] -or -not $adoption.$field) { throw "Missing adoption check $field." }
}
# Legacy LOCAL regression only. The product menu is checked above by single_only.
$partners = $report.companions
if ($partners.schema -isnot [long] -or $partners.schema -ne 7 -or
    $partners.store_version -isnot [long] -or $partners.store_version -ne 5) {
    throw 'Unexpected companion schema or storage version.'
}
foreach ($field in 'distinct_instances', 'same_pack', 'reopened_active', 'state_isolated',
                   'stale_input_rejected', 'preview_isolated', 'menu_switch', 'framework_speech') {
    if ($partners.$field -isnot [bool] -or -not $partners.$field) { throw "Missing companion check $field." }
}
if (@(Get-ChildItem -LiteralPath $output -Filter '*.png' -File).Count -ne $previews.Count) {
    throw 'Unexpected root preview count.'
}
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
if (@(Get-ChildItem -LiteralPath "$output/adoption" -Filter '*.png' -File).Count -ne 4) {
    throw 'Unexpected adoption preview count.'
}
$cards = foreach ($state in 'welcome', 'starmoon', 'qingya') {
    Assert-PanelImage "adoption/$state" 1000 960
    (Get-FileHash -LiteralPath "$output/adoption/$state.png" -Algorithm SHA256).Hash
}
if (@($cards | Sort-Object -Unique).Count -ne 3) { throw 'Repeated adoption view.' }
Assert-PanelImage 'adoption/compact' 636 812
Assert-PanelImage 'proactive/accept' 320 136
Assert-PanelImage 'proactive/preview' 320 206
Assert-PanelImage 'companions/identity' 860 920
Assert-PanelImage 'companions/new' 832 1046
foreach ($backdrop in 'dark', 'light') {
    Assert-PanelImage "companions/$backdrop/identity" 924 984
    Assert-PanelImage "companions/$backdrop/new" 896 1110
}
$effects = foreach ($effect in 'heart', 'spark') {
    $path = Join-Path $output "companions/effects/$effect.png"
    $bytes = [IO.File]::ReadAllBytes($path)
    if ($bytes.Length -lt 128 -or [BitConverter]::ToString($bytes, 0, 8) -ne '89-50-4E-47-0D-0A-1A-0A' -or
        [BitConverter]::ToString($bytes, 16, 10) -ne '00-00-00-60-00-00-00-30-08-06') {
        throw 'Missing 96 by 48 RGBA contact effect.'
    }
    (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
}
if ($effects[0] -eq $effects[1]) { throw 'The two click effects are identical.' }
$words = Get-Content -LiteralPath "$root/libs/pet-core/src/speech/zh-CN.json" -Raw -Encoding utf8 | ConvertFrom-Json
$lines = $words.proactive.lines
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
    $tiles = $timeline | Where-Object { [int]$_.size -eq $size -and ([int]$_.flags -band 0x800) -ne 0 } |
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
    & node.exe "$PSScriptRoot/tests/sheets.mjs" "$root/dist/win" "$scratch/sheets"
    if ($LASTEXITCODE) { throw 'Invalid bundled action sheet or action cell coverage.' }
    & node.exe "$root/assets/tests/grid.mjs" $grids
    if ($LASTEXITCODE) { throw 'Cannot generate the temporary geometry grids.' }
    $times = '0,59,60,69,70,179,180,199,200,289,290,319,320,399,400'
    $blink = '4,4,1,1,1,1,5,5,5,5,5,5,0,0,0'
    $flash = '6,6,6,6,1,1,1,1,8,8,6,6,6,6,0'
    $tap = '3,3,3,3,3,2,2,2,2,3,3,3,3,0,0'
    $seenIds = @{}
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
        $grid = Get-Content -LiteralPath "$dir/manifest.json" -Raw -Encoding utf8 | ConvertFrom-Json
        if ($grid.schema -ne 6 -or $grid.packId -cnotmatch '^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$' -or
            $seenIds.ContainsKey($grid.packId)) { throw 'Invalid or duplicate grid identity.' }
        $seenIds[$grid.packId] = $true
        if (-not $result.passed -or $result.id -cne $grid.packId -or $result.default_name -cne '校验' -or
            $result.welcome_bubble -ne 1 -or $result.greet_bubble -ne 1 -or
            $result.welcome_text -cne $words.welcome -or $result.greet_reply -cne $words.replies.greet[0].text -or
            $result.examples_drawn -isnot [long] -or $result.examples_drawn -ne 6 -or
            $result.proactive_options -isnot [long] -or $result.proactive_options -ne 0 -or
            $result.proactive_wake -isnot [long] -or $result.proactive_wake -ne 0 -or
            $result.proactive_available -isnot [bool] -or $result.proactive_available -or $result.speech_queries -ne 0 -or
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

    # Full and optional capabilities use independent previews. The last
    # two failures have valid distinct physical indices and updated hashes.
    $variants = Join-Path $scratch 'ledge-packs'
    & node.exe "$PSScriptRoot/tests/ledge-packs.mjs" "$grids/a" $variants
    if ($LASTEXITCODE) { throw 'Cannot prepare isolated ledge variants.' }
    foreach ($name in 'fish', 'jump', 'point', 'partial', 'orphan', 'hide', 'alias', 'wrong', 'duplicate', 'mirror') {
        $target = Join-Path $scratch "ledge-$name"
        $expected = if ($name -in 'fish', 'jump', 'point') { 0 } else { 1 }
        Invoke-HiddenPetTest -Arguments @('--self-test-pack', "$variants/$name", $target) -Evidence $target -Expected $expected
        if ($name -in 'duplicate', 'mirror') {
            $reason = Get-Content -LiteralPath "$target/failure.txt" -Raw
            if ($reason -notmatch 'atlas.png.*duplicate or mirrored ledge beat') {
                throw "Incorrect rejection boundary for $name ledge artwork."
            }
        }
        if ((Get-PetBuildHashes) -ne $before) { throw 'EXE or DLL changed between ledge variants.' }
    }

    # Only geometry and direct bindings can be checked before PNG decode.
    # Rehashed holes on a single base tile, alpha below 8 on the independent
    # reduced tile and visually identical endings must fail in the atlas path.
    $variants = Join-Path $scratch 'chain-packs'
    & node.exe "$PSScriptRoot/tests/chain-packs.mjs" "$grids/a" $variants
    if ($LASTEXITCODE) { throw 'Cannot prepare isolated chain variants.' }
    $chainValid = @('left', 'repeat', 'none')
    $chainInvalid = @('wrong', 'open', 'occluded', 'partial', 'old', 'fx-only')
    $chainPixels = @('ordinary', 'reduced', 'thin', 'off', 'edge', 'duplicate', 'mirror')
    foreach ($name in ($chainValid + $chainInvalid + $chainPixels)) {
        $target = Join-Path $scratch "chain-$name"
        $expected = if ($name -in $chainValid) { 0 } else { 1 }
        Invoke-HiddenPetTest -Arguments @('--self-test-pack', "$variants/$name", $target) -Evidence $target -Expected $expected
        if ($expected) {
            $reason = Get-Content -LiteralPath "$target/failure.txt" -Raw
            $pattern = if ($name -in $chainPixels) { 'atlas[.]png.*chain' } else { 'manifest[.]json' }
            if ($reason -notmatch $pattern) { throw "Incorrect rejection boundary for chain $name." }
        } else {
            $result = Get-Content -LiteralPath "$target/report.json" -Raw | ConvertFrom-Json
            $count = if ($name -eq 'left') { 2 } elseif ($name -eq 'repeat') { 1 } else { 0 }
            if ($result.chain_probes -ne $count -or $result.speech_queries -or $result.proactive_wake -or
                ($name -eq 'left' -and ($result.chain_clear -le 0 -or $result.chain_soft -ne 1))) {
                throw "Missing native transparent slot, soft anchor or capability evidence in $name."
            }
        }
        if ((Get-PetBuildHashes) -ne $before) { throw 'EXE or DLL changed between chain variants.' }
    }

    # Exercise FIXTURE on isolated PREVIEW bindings. None of these packs
    # supports travel. The ability shown on the book comes from the DLL.
    $variants = Join-Path $scratch 'companion-packs'
    & node.exe "$PSScriptRoot/tests/companion-packs.mjs" $variants
    if ($LASTEXITCODE) { throw 'Cannot prepare isolated companion packs.' }
    $masks = @{ onlyBubble = 2; onlyRhythm = 4; noPat = 0; noAnchor = 0; neither = 0; legacy = 0 }
    foreach ($name in $masks.Keys) {
        $target = Join-Path $scratch "companion-$name"
        Invoke-HiddenPetTest -Arguments @('--self-test-pack', "$variants/$name", $target) -Evidence $target
        $result = Get-Content -LiteralPath "$target/report.json" -Raw | ConvertFrom-Json
        if (-not $result.passed -or $result.speech_queries -or $result.proactive_wake -or $result.menu.Count) {
            throw "Unexpected signal or menu in isolated companion pack $name."
        }
        $mask = $masks[$name]
        foreach ($scale in '96', '144', '192', 'narrow') {
            $path = Join-Path $target "companion-extra/pack-help-$mask-$scale.png"
            if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
                throw "Wrong companion help capability or missing image for $name."
            }
        }
        if ((Get-PetBuildHashes) -ne $before) { throw 'EXE or DLL changed between companion variants.' }
    }

    # Dedicated optional schema 7 actions, including a legal shared opening.
    # Rehashed visual substitutions must reach the PNG gate before rejection.
    $variants = Join-Path $scratch 'bubble-packs'
    & node.exe "$PSScriptRoot/tests/blow-packs.mjs" $variants
    if ($LASTEXITCODE) { throw 'Cannot prepare isolated bubble variants.' }
    $bubbleValid = @('bubbleOnly', 'noBubble', 'lateSplit')
    $bubbleInvalid = @('oldBubble', 'partialBubble', 'defaultBubble', 'sharedBubble', 'loopBubble',
        'fastBubble', 'aliasBubble', 'shortBubble', 'longBubble', 'menuBubble', 'zoneBubble',
        'reactBubble', 'poseBubble', 'eventBubble')
    $bubblePixels = @('sameBubble', 'mirrorBubble', 'nearBubble', 'emptyBubble', 'stillBubble',
        'sameOutcome', 'sameStill')
    foreach ($name in ($bubbleValid + $bubbleInvalid + $bubblePixels)) {
        $target = Join-Path $scratch "bubble-$name"
        $expected = if ($name -in $bubbleValid) { 0 } else { 1 }
        Invoke-HiddenPetTest -Arguments @('--self-test-pack', "$variants/$name", $target) -Evidence $target -Expected $expected
        if ($expected) {
            $reason = Get-Content -LiteralPath "$target/failure.txt" -Raw
            $pattern = if ($name -in $bubblePixels) { 'atlas[.]png.*(bubble|invisible referenced atlas tile)' } else { 'manifest[.]json' }
            if ($reason -notmatch $pattern) { throw "Incorrect rejection boundary for bubble $name." }
        } else {
            $result = Get-Content -LiteralPath "$target/report.json" -Raw | ConvertFrom-Json
            if (-not $result.passed -or $result.speech_queries -or $result.proactive_wake -or $result.menu.Count) {
                throw "Unexpected capability in isolated bubble fixture $name."
            }
        }
        if ((Get-PetBuildHashes) -ne $before) { throw 'EXE or DLL changed between bubble variants.' }
    }

    # Exercise path and label quoting only on copies of the generated grid.
    $fixture = Join-Path $scratch '离线包'
    [IO.Directory]::CreateDirectory($fixture) | Out-Null
    foreach ($file in 'manifest.json', 'atlas.png', 'portrait.png') {
        Copy-Item -LiteralPath "$grids/a/$file" -Destination $fixture
    }
    $manifest = Join-Path $fixture 'manifest.json'
    $data = Get-Content -LiteralPath $manifest -Raw -Encoding utf8 | ConvertFrom-Json
    $old = $data | ConvertTo-Json -Depth 100 | ConvertFrom-Json
    foreach ($schema in 4, 5) {
        $old.schema = $schema
        [IO.File]::WriteAllText($manifest, ($old | ConvertTo-Json -Depth 100))
        $target = Join-Path $scratch "old-schema-$schema"
        Invoke-HiddenPetTest -Arguments @('--self-test-pack', $fixture, $target) -Evidence $target -Expected 1
    }
    $partial = $data | ConvertTo-Json -Depth 100 | ConvertFrom-Json
    $partial.actions += [pscustomobject]@{ id = 'beat'; frames = @(1, 3); ms = @(85, 75) }
    Add-Member -InputObject $partial.events -MemberType NoteProperty -Name 'echo.first' -Value 'beat'
    [IO.File]::WriteAllText($manifest, ($partial | ConvertTo-Json -Depth 100))
    $target = Join-Path $scratch 'partial-echo'
    Invoke-HiddenPetTest -Arguments @('--self-test-pack', $fixture, $target) -Evidence $target -Expected 1
    foreach ($beat in 'echo.second', 'echo.third') {
        Add-Member -InputObject $partial.events -MemberType NoteProperty -Name $beat -Value 'beat'
    }
    [IO.File]::WriteAllText($manifest, ($partial | ConvertTo-Json -Depth 100))
    $target = Join-Path $scratch 'complete-echo'
    Invoke-HiddenPetTest -Arguments @('--self-test-pack', $fixture, $target) -Evidence $target
    $data.manual[0].name = '闪A2'
    [IO.File]::WriteAllText($manifest, ($data | ConvertTo-Json -Depth 100))
    $target = Join-Path $scratch '标题 & 路径'
    Invoke-HiddenPetTest -Arguments @('--self-test-pack', $fixture, $target) -Evidence $target
    $renamed = Get-Content -LiteralPath "$target/report.json" -Raw | ConvertFrom-Json
    if ($renamed.menu[0] -cne $data.manual[0].name -or $renamed.welcome_bubble -ne 1 -or
        $renamed.greet_bubble -ne 1 -or $renamed.welcome_text -cne $words.welcome -or
        $renamed.greet_reply -cne $words.replies.greet[0].text) {
        throw 'Performance identifier or framework speech changed unexpectedly.'
    }
    # A free-form label and every old speech field must fail independently.
    foreach ($field in 'label', 'name', 'welcome', 'welcomeBubble', 'replies', 'proactive', 'help',
                        'offerHint', 'acceptLabel', 'patLabel', 'choices', 'id') {
        $bad = $data | ConvertTo-Json -Depth 100 | ConvertFrom-Json
        $owner = if ($field -in 'label', 'name') { $bad.manual[0] } else { $bad }
        $value = switch ($field) {
            'welcomeBubble' { 'night' }
            'replies' { $words.replies }
            'proactive' { $words.proactive }
            'choices' { $words.choices }
            default { '闪 & 烁' }
        }
        Add-Member -InputObject $owner -MemberType NoteProperty -Name $field -Value $value -Force
        [IO.File]::WriteAllText($manifest, ($bad | ConvertTo-Json -Depth 100))
        $target = Join-Path $scratch "forbidden-$field"
        Invoke-HiddenPetTest -Arguments @('--self-test-pack', $fixture, $target) -Evidence $target -Expected 1
    }
    $data.manual = @()
    [IO.File]::WriteAllText($manifest, ($data | ConvertTo-Json -Depth 100))
    $target = Join-Path $scratch 'empty'
    Invoke-HiddenPetTest -Arguments @('--self-test-pack', $fixture, $target) -Evidence $target
    $empty = Get-Content -LiteralPath "$target/report.json" -Raw | ConvertFrom-Json
    if ($empty.menu.Count -or $empty.menu_tiles.Count -or $empty.menu_clip -or $empty.face_clip -cne 'blink') {
        throw 'Empty menu blocked an independent face tap.'
    }

    $minimal = $data | ConvertTo-Json -Depth 100 | ConvertFrom-Json
    $minimal.actions = @([pscustomobject]@{ id = 'sit'; frames = @(0); fps = 1; loop = $true })
    $minimal.events = [pscustomobject]@{ 'pose.base' = 'sit' }
    $minimal.PSObject.Properties.Remove('zones')
    $minimal.PSObject.Properties.Remove('manual')
    [IO.File]::WriteAllText($manifest, ($minimal | ConvertTo-Json -Depth 100))
    $target = Join-Path $scratch 'only-pose'
    Invoke-HiddenPetTest -Arguments @('--self-test-pack', $fixture, $target) -Evidence $target
    $still = Get-Content -LiteralPath "$target/report.json" -Raw | ConvertFrom-Json
    if ($still.menu.Count -or $still.menu_clip -or $still.menu_tiles.Count -or $still.reduced_tiles.Count -or
        $still.hold_tile -ne 0 -or $still.examples_drawn -ne 6 -or $still.proactive_options -or
        $still.speech_queries -or $still.proactive_wake -or $still.welcome_text -cne $words.welcome -or
        $still.greet_reply -cne $words.replies.greet[0].text) {
        throw 'Minimal pack gained a capability or lost framework interaction.'
    }
    [IO.File]::WriteAllText($manifest, ($data | ConvertTo-Json -Depth 100))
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
    [IO.File]::WriteAllText($manifest, '{"schema":6,"schema":6}')
    $target = Join-Path $scratch 'bad-json'
    Invoke-HiddenPetTest -Arguments @('--self-test-pack', $fixture, $target) -Evidence $target -Expected 1
    Invoke-HiddenPetTest -Arguments @('--self-test-pack', $fixture) -Evidence $scratch -Expected 2
    Invoke-HiddenPetTest -Arguments @('--self-test', '--character-pack') -Evidence $scratch -Expected 2
} finally {
    Remove-Item -LiteralPath $scratch -Recurse -Force
}
if ((Get-PetBuildHashes) -ne $before) { throw 'EXE or DLL changed during negative tests.' }
Write-Host "Verified unchanged SHA-256 for PetVerse.exe and pet_core.dll  $before"
# Run every independent check even if a compatibility layer has no system SQLite.
if ($report.native_store -isnot [bool] -or -not $report.native_store) {
    throw 'native_store requires the full Windows SQLite v5 read, write, lock and recovery checks.'
}
Write-Host 'PASS  Windows hidden windows, persistence, gestures and dynamic pack replay.'
