#Requires -Version 7.4
# R4 vs R5 serial timing series. Adapted from the proven pressure.ps1 and
# run_overhead.ps1 pattern: dry run by default, one disposable install,
# shared T3 lock with one game process per lease, restore in finally.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Game,
    [Parameter(Mandatory)][string]$Exe,
    [Parameter(Mandatory)][ValidatePattern('^[0-9a-fA-F]{40}$')][string]$Revision,
    [Parameter(Mandatory)][string]$Output,
    [string]$AExe,
    [string]$ARevision,
    [string]$BExe,
    [string]$BRevision,
    [string[]]$Order = ('0a 0r 1a 1b 1r 2r 2b 2a 3b 3a 3r 4r 4a 4b 5a 5r 5b'.Split(' ')),
    [string]$Lock = "$HOME/agent-mutex/Invoke-AgentMutex.ps1",
    [switch]$SampleMemory,
    [switch]$Timeline,
    [switch]$DebugLayer,
    [switch]$Execute,
    [switch]$MatchedTaa,
    [switch]$Movement
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Full([string]$path) { [IO.Path]::GetFullPath($path).TrimEnd('\') }
function Inside([string]$path, [string]$parent) {
    $path.Equals($parent, [StringComparison]::OrdinalIgnoreCase) -or $path.StartsWith($parent + '\', [StringComparison]::OrdinalIgnoreCase)
}
function NoLinks([string]$path) {
    $item = Get-Item -LiteralPath $path -Force
    while ($null -ne $item) {
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Reparse point is not allowed: $($item.FullName)" }
        $parentPath = [IO.Path]::GetDirectoryName($item.FullName.TrimEnd('\')); if ([string]::IsNullOrEmpty($parentPath)) { break }; $item = Get-Item -LiteralPath $parentPath -Force
    }
}
function Hash([string]$path) { (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant() }
function ContentHash {
    $files = [Collections.Generic.List[string]]::new()
    foreach ($dir in @('gamedata', 'mods')) {
        $root = Join-Path $gamePath $dir
        if (Test-Path -LiteralPath $root) {
            NoLinks $root
            foreach ($item in Get-ChildItem -LiteralPath $root -Force -Recurse) {
                if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Reparse point in content: $($item.FullName)" }
                if (-not $item.PSIsContainer) { $files.Add($item.FullName) }
            }
        }
    }
    foreach ($item in Get-ChildItem -LiteralPath (Join-Path $gamePath 'bin_x64') -File -Force -Filter '*.dll') { NoLinks $item.FullName; $files.Add($item.FullName) }
    foreach ($item in Get-ChildItem -LiteralPath $gamePath -File -Force) {
        if ($item.Name -ieq 'fsgame.ltx' -or $item.Name -match '(?i)\.(sq_[^.]+|db\d*|xdb\d*|pack)$') { NoLinks $item.FullName; $files.Add($item.FullName) }
    }
    $lines = [Collections.Generic.List[string]]::new()
    foreach ($file in $files) { $lines.Add(([IO.Path]::GetRelativePath($gamePath, $file).Replace('\','/').ToLowerInvariant()) + "`t" + (Hash $file)) }
    $array = $lines.ToArray(); [Array]::Sort($array, [StringComparer]::Ordinal)
    $bytes = [Text.Encoding]::UTF8.GetBytes(($array -join "`n") + "`n")
    [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($bytes)).ToLowerInvariant()
}
function AssertInputs {
    foreach ($entry in $inputs.GetEnumerator()) {
        if ((Hash $entry.Key) -ne $entry.Value) { throw "Input changed: $($entry.Key)" }
    }
}
function Names([string]$dir, [string]$filter) {
    @(Get-ChildItem -LiteralPath $dir -File -Filter $filter | ForEach-Object { $_.Name })
}
if ($Timeline -and ($Movement -or -not $MatchedTaa)) { throw 'Timeline requires stationary matched TAA.' }
if ($Movement -and -not $MatchedTaa) { throw 'Movement requires matched TAA.' }
$replayName = if ($Movement) { 'r5_motion.imr' } elseif ($MatchedTaa) { 'r5_static.imr' } else { 'r4_static.imr' }
function Arguments([string]$id) {
    $extra = if ($id.EndsWith('r')) { ' -r5' } else { '' }
    if ($Timeline) { $extra += ' -r4_stationary -r5_timeline' }
    if ($DebugLayer) { $extra += ' -dxdbg' }
    $line = ($extra + ' -bg_window -immersion_replay immersion_replay\' + $replayName + ' -start server(test/single/alife/load) client(localhost)').TrimStart()
    # The timeline switches need -r5_diag, on every arm because it also adds frame logging.
    if ($Timeline) { "-r5_diag $line" } else { $line }
}
if (($AExe -and -not $ARevision) -or ((-not $AExe) -and $ARevision)) { throw 'A exe and revision must be given together.' }
if (($BExe -and -not $BRevision) -or ((-not $BExe) -and $BRevision)) { throw 'B exe and revision must be given together.' }
if ($ARevision -and $ARevision -notmatch '^[0-9a-fA-F]{40}$') { throw 'Invalid A revision.' }
if ($BRevision -and $BRevision -notmatch '^[0-9a-fA-F]{40}$') { throw 'Invalid B revision.' }
$matchedTaa = $MatchedTaa.IsPresent
if ($Order.Count -eq 0) { throw 'Order must not be empty.' }
foreach ($id in $Order) {
    if ($id -notmatch '^[0-9][abr]$') { throw "Invalid run id: $id." }
}
$gamePath = Full $Game; $exePath = Full $Exe; $outputPath = Full $Output
$aExePath = if ($AExe) { Full $AExe } else { '' }
$bExePath = if ($BExe) { Full $BExe } else { '' }
if ((Inside $outputPath $gamePath) -or (Inside $gamePath $outputPath)) { throw 'Output and game paths must not overlap.' }
if (Test-Path -LiteralPath $outputPath) { throw 'Output must not already exist.' }
$parent = Split-Path -Parent $outputPath
if (-not (Test-Path -LiteralPath $parent -PathType Container)) { throw 'Output parent must exist.' }
NoLinks $parent
foreach ($p in @($gamePath, $exePath) + @($aExePath, $bExePath | Where-Object { $_ })) { NoLinks $p }
# SHA-256 of the upstream OGSR 034e05a reticle sources, with LF line endings.
$upstreamReticle = [ordered]@{
    vs='f40f414ce0f14f83440500e5b7aa8dccfd63acaacc15323b7be48e7dcf6b7335'
    ps='005bb5c07ae216a01b0149e0cffffe519aa9812e8df6dbd2d7b8444285230fb2'
}
$reticlePaths = [ordered]@{}
$reticleHashes = [ordered]@{}
if ($matchedTaa) {
    $shaderDir = Join-Path $gamePath 'gamedata/shaders/r3'
    if (Get-ChildItem -LiteralPath $shaderDir -Force -Filter '3dss_reticle.gs') {
        throw 'MatchedTaa requires the upstream VS/PS reticle.'
    }
    foreach ($slot in $upstreamReticle.Keys) {
        $path = Join-Path $shaderDir "3dss_reticle.$slot"
        NoLinks $path
        $bytes = [IO.File]::ReadAllBytes($path)
        $latin = [Text.Encoding]::Latin1
        $normalized = $latin.GetBytes($latin.GetString($bytes).Replace([string][char]13 + [char]10, [string][char]10))
        if ([Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($normalized)) -ne $upstreamReticle[$slot]) {
            throw "MatchedTaa requires the upstream 034e05a reticle: $path"
        }
        $reticlePaths[$slot] = $path
        $reticleHashes[$slot] = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($bytes)).ToLowerInvariant()
    }
}
$engine = Join-Path $gamePath 'bin_x64/xrEngine.exe'
$profile = Join-Path $gamePath 'profile-before.ltx'
$userProfile = Join-Path $gamePath '_appdata_/user_ogsr.ltx'
$save = Join-Path $gamePath '_appdata_/savedgames/test.sav'
$installedImr = Join-Path $gamePath "_appdata_/immersion_replay/$replayName"
$imr = if ($matchedTaa) { Join-Path $PSScriptRoot $replayName } else { $installedImr }
if ($matchedTaa -and (Test-Path -LiteralPath $installedImr)) { throw 'MatchedTaa replay already exists in the install.' }
$logs = Join-Path $gamePath '_appdata_/logs'
$replays = Join-Path $gamePath '_appdata_/immersion_replay'
foreach ($p in @($engine, $profile, $userProfile, $save, $imr, $logs, $replays)) { NoLinks $p }
if ($matchedTaa -and (Select-String -LiteralPath $imr -Pattern '^\s*cmd\s+pip_bench\b' -Quiet)) {
    throw 'MatchedTaa requires a measured replay without the retired pip_bench command.'
}
if ((Inside $exePath $gamePath) -or (Inside $exePath $outputPath)) { throw 'Default executable must be outside game and output.' }
if ($aExePath -and ((Inside $aExePath $gamePath) -or (Inside $aExePath $outputPath))) { throw 'A executable must be outside game and output.' }
if ($bExePath -and ((Inside $bExePath $gamePath) -or (Inside $bExePath $outputPath))) { throw 'B executable must be outside game and output.' }
if ($Execute -and ($foreign = @(Get-Process xrEngine -ErrorAction SilentlyContinue))) { throw ('A renderer this script did not start is running (not stopped): ' + (($foreign | ForEach-Object { "pid=$($_.Id) path=$($_.Path) start=$(if ($_.StartTime) { $_.StartTime.ToString('o') })" }) -join '; ')) }
$inputs = [ordered]@{}
foreach ($p in @($exePath) + @($aExePath, $bExePath | Where-Object { $_ }) + @($profile, $save, $imr)) { $inputs[$p] = Hash $p }
foreach ($slot in $reticlePaths.Keys) { $inputs[$reticlePaths[$slot]] = $reticleHashes[$slot] }
AssertInputs
$exeHash = $inputs[$exePath]; $profileHash = $inputs[$profile]; $saveHash = $inputs[$save]; $imrHash = $inputs[$imr]
$aExeHash = if ($aExePath) { $inputs[$aExePath] } else { $exeHash }
$bExeHash = if ($bExePath) { $inputs[$bExePath] } else { $exeHash }
$aRev = if ($ARevision) { $ARevision.ToLowerInvariant() } else { $Revision.ToLowerInvariant() }
$bRev = if ($BRevision) { $BRevision.ToLowerInvariant() } else { $Revision.ToLowerInvariant() }
$rRev = $Revision.ToLowerInvariant()
$contentHash = ContentHash
$taaBytes = $null
$taaProfileHash = ''
if ($matchedTaa) {
    # Latin-1 maps every byte to one character, preserving all non-ASCII bytes and line endings.
    $latin = [Text.Encoding]::Latin1
    $profileText = $latin.GetString([IO.File]::ReadAllBytes($profile))
    $taaPattern = '(?im)^([ \t]*r_aa_mode[ \t]+)st_opt_dlss(?=[ \t]*(?:;[^\r\n]*)?\r?$)'
    if ([regex]::Matches($profileText, '(?im)^[ \t]*r_aa_mode\b[^\r\n]*').Count -ne 1 -or [regex]::Matches($profileText, $taaPattern).Count -ne 1) { throw 'Expected exactly one r_aa_mode st_opt_dlss line.' }
    $taaBytes = $latin.GetBytes([regex]::Replace($profileText, $taaPattern, '${1}st_opt_taa'))
    $taaProfileHash = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($taaBytes)).ToLowerInvariant()
}
if (-not $Execute) {
    if ($matchedTaa) { Write-Host "Dry run (matched TAA): output $outputPath; content SHA256 $contentHash; taa profile SHA256 $taaProfileHash" }
    else { Write-Host "Dry run: output $outputPath; content SHA256 $contentHash" }
    foreach ($id in $Order) {
        $arm = $id.Substring($id.Length - 1)
        $kind = if ($arm -eq 'r') { 'r5' } else { 'r4' }
        $src = if ($arm -eq 'a' -and $aExePath) { 'A' } elseif ($arm -eq 'b' -and $bExePath) { 'B' } else { 'default' }
        Write-Host ("$id $kind $src $(Arguments $id)".TrimEnd())
    }
    return
}
$samplerPath = (Resolve-Path "$PSScriptRoot/sample_memory.ps1").Path
$marker = Join-Path $gamePath '.r4-disposable'
if (-not (Test-Path -LiteralPath $marker -PathType Leaf)) { throw 'Live execution requires game/.r4-disposable.' }
NoLinks $marker
[IO.Directory]::CreateDirectory($outputPath) | Out-Null
$originalEngine = [IO.File]::ReadAllBytes($engine)
$originalProfile = [IO.File]::ReadAllBytes($userProfile)
[IO.File]::WriteAllBytes((Join-Path $outputPath 'original-xrEngine.exe'), $originalEngine)
[IO.File]::WriteAllBytes((Join-Path $outputPath 'original-user_ogsr.ltx'), $originalProfile)
$taaProfilePath = ''
if ($matchedTaa) {
    $reticleDir = Join-Path $outputPath 'upstream-reticle'
    [IO.Directory]::CreateDirectory($reticleDir) | Out-Null
    foreach ($slot in $reticlePaths.Keys) {
        $archived = Join-Path $reticleDir "3dss_reticle.$slot"
        Copy-Item -LiteralPath $reticlePaths[$slot] -Destination $archived
        if ((Hash $archived) -ne $reticleHashes[$slot]) { throw "Archived reticle mismatch: $slot" }
    }
    $taaProfilePath = Join-Path $outputPath 'profile-taa.ltx'
    [IO.File]::WriteAllBytes($taaProfilePath, $taaBytes)
    if ($taaProfileHash -ne (Hash $taaProfilePath)) { throw 'Staged TAA profile mismatch.' }
    $archivedImr = Join-Path $outputPath $replayName
    Copy-Item -LiteralPath $imr -Destination $archivedImr
    if ((Hash $archivedImr) -ne $imrHash) { throw 'Archived replay input mismatch.' }
}

try {
    foreach ($id in $Order) {
        AssertInputs
        $arm = $id.Substring($id.Length - 1)
        $source = if ($arm -eq 'a' -and $aExePath) { $aExePath } elseif ($arm -eq 'b' -and $bExePath) { $bExePath } else { $exePath }
        $expectedExe = if ($arm -eq 'a') { $aExeHash } elseif ($arm -eq 'b') { $bExeHash } else { $exeHash }
        $rev = if ($arm -eq 'a') { $aRev } elseif ($arm -eq 'b') { $bRev } else { $rRev }
        $stageProfile = if ($matchedTaa) { $taaProfilePath } else { $profile }
        $stageProfileHash = if ($matchedTaa) { $taaProfileHash } else { $profileHash }
        $runDir = Join-Path $outputPath $id
        if (Test-Path -LiteralPath $runDir) { throw "Duplicate run $id" }
        [IO.Directory]::CreateDirectory($runDir) | Out-Null
        $times = & $Lock -Owner "OGSR R5 / $id" -WaitSeconds 600 -Run {
            if ($foreign = @(Get-Process xrEngine,frozen11,frozen12,visibility11,visibility12 -ErrorAction SilentlyContinue)) { throw ('A renderer this script did not start is running (not stopped): ' + (($foreign | ForEach-Object { "pid=$($_.Id) path=$($_.Path) start=$(if ($_.StartTime) { $_.StartTime.ToString('o') })" }) -join '; ')) }
            $process = $null
            $createdReplay = $false
            try {
                if ($matchedTaa) {
                    [IO.File]::Copy($imr, $installedImr, $false)
                    $createdReplay = $true
                    if ((Hash $installedImr) -ne $imrHash) { throw 'Installed matched-TAA replay changed.' }
                }
                Copy-Item -LiteralPath $source -Destination $engine -Force
                Copy-Item -LiteralPath $stageProfile -Destination $userProfile -Force
                AssertInputs
                if ((Hash $engine) -ne $expectedExe -or (Hash $userProfile) -ne $stageProfileHash) { throw 'Installed executable or profile mismatch.' }
                $beforeLogs = Names $logs 'xray*.log'; $beforeCsv = Names $replays '*.csv'
                $started = [DateTimeOffset]::Now
                $process = Start-Process -FilePath $engine -ArgumentList (Arguments $id) -WorkingDirectory (Join-Path $gamePath 'bin_x64') -WindowStyle Hidden -Environment @{ RTSSHooksCompatibility = '0' } -PassThru
                if ($SampleMemory) {
                    & $samplerPath -GameProcess $process -OutputFile (Join-Path $runDir 'memory.csv')
                } elseif (-not $process.WaitForExit(90000)) {
                    $process.Kill()
                    $process.WaitForExit()
                    throw "$id timed out after 90 seconds."
                }
                $ended = [DateTimeOffset]::Now
                if ($process.ExitCode -ne 0) { throw "$id exited with code $($process.ExitCode)." }
                if ((Hash $engine) -ne $expectedExe) { throw "$id executable changed." }
                [pscustomobject]@{start=$started;end=$ended;logs=$beforeLogs;csv=$beforeCsv}
            } finally {
                if ($process -and -not $process.HasExited) { $process.Kill(); $process.WaitForExit() }
                try {
                    try { if ($createdReplay) { Remove-Item -LiteralPath $installedImr } }
                    finally { [IO.File]::WriteAllBytes($engine, $originalEngine) }
                } finally {
                    [IO.File]::WriteAllBytes($userProfile, $originalProfile)
                }
            }
        }
        $started = $times.start; $ended = $times.end; $beforeLogs = $times.logs; $beforeCsv = $times.csv
        $newLogs = @(Get-ChildItem -LiteralPath $logs -File -Filter 'xray*.log' | Where-Object { $_.Name -notin $beforeLogs })
        $newFiles = @(Get-ChildItem -LiteralPath $replays -File -Filter '*.csv' | Where-Object { $_.Name -notin $beforeCsv })
        $newTiming = @($newFiles | Where-Object { $_.Name -like '*.timing.csv' })
        $newReplay = @($newFiles | Where-Object { $_.Name -like '*.csv' -and $_.Name -notlike '*.timing.csv' -and $_.Name -notlike '*.route.csv' })
        if ($newLogs.Count -ne 1 -or $newTiming.Count -ne 1 -or $newReplay.Count -ne 1) { throw "$id did not produce exactly one new log, normal replay CSV and timing CSV." }
        NoLinks $newLogs[0].FullName; NoLinks $newTiming[0].FullName; NoLinks $newReplay[0].FullName
        $timingMatches = @(Select-String -LiteralPath $newLogs[0].FullName -Pattern 'immersion_timing: done frames=([0-9]+) csv=(.+)$')
        $replayMatches = @(Select-String -LiteralPath $newLogs[0].FullName -Pattern 'immersion_replay: done frames=([0-9]+) csv=(.+)$')
        $timingLines = @(Select-String -LiteralPath $newLogs[0].FullName -Pattern 'immersion_timing:')
        $badLines = @(Select-String -LiteralPath $newLogs[0].FullName -Pattern 'immersion_replay: error')
        if ($timingMatches.Count -ne 1 -or $replayMatches.Count -ne 1 -or $timingLines.Count -ne 1 -or $badLines.Count -ne 0) { throw "$id has missing, duplicate or failed replay/timing lifecycle lines." }
        $paths = @($timingMatches[0].Matches[0].Groups[2].Value.Trim())
        $replayPaths = @($replayMatches[0].Matches[0].Groups[2].Value.Trim())
        $timingFrames = [int]$timingMatches[0].Matches[0].Groups[1].Value
        $replayFrames = [int]$replayMatches[0].Matches[0].Groups[1].Value
        if ($timingFrames -le 0 -or $timingFrames -ne $replayFrames -or $timingMatches[0].LineNumber -ge $replayMatches[0].LineNumber) { throw "$id has invalid replay/timing completion counts or ordering." }
        if (-not (Full $paths[0]).Equals((Full $newTiming[0].FullName), [StringComparison]::OrdinalIgnoreCase) -or -not (Full $replayPaths[0]).Equals((Full $newReplay[0].FullName), [StringComparison]::OrdinalIgnoreCase)) { throw "$id logged CSV path mismatch." }
        AssertInputs
        Copy-Item -LiteralPath $newLogs[0].FullName -Destination (Join-Path $runDir 'game.log')
        Copy-Item -LiteralPath $newTiming[0].FullName -Destination (Join-Path $runDir $newTiming[0].Name)
        Copy-Item -LiteralPath $newReplay[0].FullName -Destination (Join-Path $runDir $newReplay[0].Name)
        $meta = [ordered]@{ sampled_memory=[bool]$SampleMemory; id=$id; pressure=$null; revision=$rev; exe_sha256=$expectedExe; profile_sha256=$stageProfileHash; save_sha256=$saveHash; imr_sha256=$imrHash; content_sha256=$contentHash; args=(Arguments $id); started=$started.ToString('o'); ended=$ended.ToString('o'); exit=0; csv=$newTiming[0].Name; csv_sha256=(Hash (Join-Path $runDir $newTiming[0].Name)); replay_csv=$newReplay[0].Name; replay_csv_sha256=(Hash (Join-Path $runDir $newReplay[0].Name)); log_sha256=(Hash (Join-Path $runDir 'game.log')) }
        if ($matchedTaa) { $meta['shaders'] = $reticleHashes }
        if ($Movement) {
            $meta['motion_sha256'] = Hash (Join-Path $runDir $newReplay[0].Name)
        }
        $meta | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $runDir 'run.json') -Encoding utf8NoBOM
    }
} finally {
    if ((ContentHash) -ne $contentHash) { throw 'Game content changed during the series.' }
}
