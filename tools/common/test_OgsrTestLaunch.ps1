<#
.SYNOPSIS
  Offline tests for tools/common/OgsrTestLaunch.psm1 and the scripts that use it
  (immersion_test/run_replay.ps1).

.DESCRIPTION
  No game, no real install, no tracy, no ffmpeg: everything runs against temp fixtures (a fake checkout
  and fake installs). Where a script launches "the game", the fixture exe is a copy of whoami.exe, which
  exits at once; that exercises the failure/cleanup paths. Exit code 0 = all passed.

  pwsh -NoProfile -File tools\common\test_OgsrTestLaunch.ps1 [-Filter <substring>]
#>
[CmdletBinding()]
param([string]$Filter = '')
$ErrorActionPreference = 'Stop'
$toolsDir = Split-Path -Parent $PSScriptRoot
$realRepo = Split-Path -Parent $toolsDir
$replayScript = Join-Path $toolsDir 'immersion_test\run_replay.ps1'
Import-Module (Join-Path $PSScriptRoot 'OgsrTestLaunch.psm1') -Force

$root = Join-Path ([IO.Path]::GetTempPath()) ("ogsr_launch_test_" + [guid]::NewGuid().ToString('N').Substring(0, 8))
New-Item -ItemType Directory -Path $root | Out-Null
$stubExe = Join-Path $env:SystemRoot 'System32\whoami.exe'
$latin1 = [Text.Encoding]::GetEncoding(28591)

$script:passed = 0; $script:failed = @()
function Check([string]$Name, [bool]$Condition, [string]$Detail = '') {
    if ($Condition) { $script:passed++ } else { $script:failed += $Name; Write-Host "  FAIL: $Name $Detail" -ForegroundColor Red }
}
# Runs a script block; returns @{ Error = <message or $null>; Output = <all streams as text> }.
function Invoke-Captured([scriptblock]$Block) {
    $err = $null; $out = ''
    try { $out = (& $Block *>&1 | Out-String) } catch { $err = $_.Exception.Message; $out = "$out" }
    return @{ Error = $err; Output = $out }
}
function Test-Case([string]$Name, [scriptblock]$Body) {
    if ($Filter -and $Name -notlike "*$Filter*") { return }
    Write-Host "== $Name"
    try { & $Body } catch { $script:failed += $Name; Write-Host "  FAIL: $Name threw: $($_.Exception.Message)" -ForegroundColor Red }
}
function Get-Tree([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) { return '<absent>' }
    return ((Get-ChildItem -LiteralPath $Path -Recurse -File | Sort-Object FullName |
        ForEach-Object { "$($_.FullName)|$($_.Length)|$((Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash)" }) -join "`n")
}

# --- fixtures ------------------------------------------------------------------------------------------------------
$fixtureCounter = 0
function New-FixtureRepo([string]$Tag = 'repo') {
    $script:fixtureCounter++
    $r = Join-Path $root "$Tag$($script:fixtureCounter)"
    $gd = Join-Path $r 'Game\Resources_SoC_1.0006\gamedata'
    New-Item -ItemType Directory -Force (Join-Path $gd 'shaders\r3') | Out-Null
    Set-Content -LiteralPath (Join-Path $gd 'shaders/r3/3dss_a.h') 'a'
    Set-Content -LiteralPath (Join-Path $gd 'shaders/r3/3dss_b.h') 'b'
    Set-Content -LiteralPath (Join-Path $gd 'shaders/r3/unrelated.h') 'u'
    return $r
}
function New-FixtureInstall([string]$Repo, [string]$Tag = 'install', [switch]$Matching) {
    $script:fixtureCounter++
    $i = Join-Path $root "$Tag$($script:fixtureCounter)"
    New-Item -ItemType Directory -Force (Join-Path $i 'bin_x64'), (Join-Path $i '_appdata_\savedgames'), (Join-Path $i '_appdata_\logs'), (Join-Path $i 'gamedata') | Out-Null
    Set-Content -LiteralPath (Join-Path $i '_appdata_\savedgames\test.sav') 'sav'
    if ($Matching) { Copy-Item -Recurse -Force (Join-Path $Repo 'Game\Resources_SoC_1.0006\gamedata\*') (Join-Path $i 'gamedata') }
    return $i
}

# ===== module ==================================================================================================

Test-Case 'module: Resolve-OgsrRepoRoot' {
    $r = New-FixtureRepo
    Check 'explicit root resolves' ((Resolve-OgsrRepoRoot -RepoRoot $r -Default $realRepo) -eq (Resolve-Path $r).Path)
    Check 'default used when empty' ((Resolve-OgsrRepoRoot -RepoRoot '' -Default $r) -eq (Resolve-Path $r).Path)
    Check 'missing folder throws' ((Invoke-Captured { Resolve-OgsrRepoRoot -RepoRoot (Join-Path $root 'nope') -Default $r }).Error -match 'not found')
    Check 'not a checkout throws' ((Invoke-Captured { Resolve-OgsrRepoRoot -RepoRoot $root -Default $r }).Error -match 'Not an OGSR checkout')
}

Test-Case 'module: Test-OgsrInstallFiles match / mismatch / strict' {
    $r = New-FixtureRepo; $i = New-FixtureInstall $r -Matching
    $ok = Test-OgsrInstallFiles -Install $i -RepoRoot $r
    Check 'match' $ok.Match
    Check 'unrelated shader is not checked' (-not (Test-Path (Join-Path $i 'gamedata\shaders\r3\unrelated.h')) -or $ok.Match)
    Set-Content (Join-Path $i 'gamedata\shaders\r3\3dss_a.h') 'changed'
    Remove-Item (Join-Path $i 'gamedata\shaders\r3\3dss_b.h')
    $warn = @(); $bad = Test-OgsrInstallFiles -Install $i -RepoRoot $r -WarningVariable warn 3>$null
    Check 'mismatch reported' ((-not $bad.Match) -and $bad.Different -contains 'shaders\r3\3dss_a.h' -and $bad.Missing -contains 'shaders\r3\3dss_b.h')
    Check 'mismatch only warns' ($warn.Count -ge 1)
    $strict = Invoke-Captured { Test-OgsrInstallFiles -Install $i -RepoRoot $r -StrictInstall }
    Check 'strict throws' ($strict.Error -match 'Install differs from checkout')
}

Test-Case 'module: Unknown command detection' {
    $log = Join-Path $root 'unknown.log'
    Set-Content -LiteralPath $log @(
        '! Unknown command: immersion_route_capture', '! Unknown command: immersion_replay_stop',
        'Unknown command: immersion_replay', 'Unknown command: r_something_else', 'immersion_replay registered fine', 'unrelated')
    $hits = Find-OgsrUnknownCommandLines -LogPath $log
    Check 'three replay lines found' ($hits.Count -eq 3) "got $($hits.Count)"
    Check 'unrelated unknown ignored' (-not ($hits -match 'r_something_else'))
    $dest = New-Item -ItemType Directory (Join-Path $root 'warn_dest')
    $w = @(); $h = Write-OgsrInstallLogWarnings -LogPath $log -DestDir $dest.FullName -WarningVariable w 3>$null
    Check 'warning file written' (Test-Path (Join-Path $dest 'install_warnings.txt'))
    Check 'warning emitted' ($w.Count -eq 1 -and $w[0].Message -match 'belong to another build')
    Check 'hits returned' ($h.Count -eq 3)
    $clean = Join-Path $root 'clean.log'; Set-Content $clean 'all fine'
    $d2 = New-Item -ItemType Directory (Join-Path $root 'warn_dest2')
    Check 'clean log: no hits, no file' ((@(Write-OgsrInstallLogWarnings -LogPath $clean -DestDir $d2.FullName).Count -eq 0) -and -not (Test-Path (Join-Path $d2 'install_warnings.txt')))
}

Test-Case 'module: Copy-OgsrExe / New-OgsrLaunchLine' {
    $bin = New-Item -ItemType Directory (Join-Path $root 'bin1')
    $exe = Join-Path $root 'src_a.exe'; Copy-Item $stubExe $exe; Set-Content ([IO.Path]::ChangeExtension($exe, '.pdb')) 'pdb'
    $d = Copy-OgsrExe -Exe $exe -BinDir $bin.FullName -Name 'xrEngine_x'
    Check 'exe copied' ((Test-Path $d) -and $d -eq (Join-Path $bin 'xrEngine_x.exe'))
    Check 'pdb copied' (Test-Path (Join-Path $bin 'xrEngine_x.pdb'))
    $exe2 = Join-Path $root 'src_b.exe'; Copy-Item $stubExe $exe2
    [void](Copy-OgsrExe -Exe $exe2 -BinDir $bin.FullName -Name 'xrEngine_y')
    Check 'no pdb is fine' ((Test-Path (Join-Path $bin 'xrEngine_y.exe')) -and -not (Test-Path (Join-Path $bin 'xrEngine_y.pdb')))
    Check 'launch line, -start last' ((New-OgsrLaunchLine -Prefix @('-immersion_sim', '', ' -immersion_replay x ') -Save 'test') -ceq '-immersion_sim -immersion_replay x -start server(test/single/alife/load) client(localhost)')
    Check 'launch line, no prefix' ((New-OgsrLaunchLine -Save 's') -ceq '-start server(s/single/alife/load) client(localhost)')
}

Test-Case 'module: Get-OgsrLatestLog' {
    $d = New-Item -ItemType Directory (Join-Path $root 'logs1')
    $now = Get-Date
    foreach ($spec in @(@('xray_old.log', -600), @('xray_mid.log', -300), @('other.txt', -10))) {
        $p = Join-Path $d $spec[0]; Set-Content $p 'x'; (Get-Item $p).LastWriteTime = $now.AddSeconds($spec[1])
    }
    Check 'no fresh log -> null' ($null -eq (Get-OgsrLatestLog -LogsDir $d -Since $now.AddSeconds(-100) -Filter 'xray_*.log'))
    Check 'fallback -> newest' ((Get-OgsrLatestLog -LogsDir $d -Since $now.AddSeconds(-100) -Filter 'xray_*.log' -FallbackToNewest).Name -eq 'xray_mid.log')
    $p = Join-Path $d 'xray_new.log'; Set-Content $p 'x'; (Get-Item $p).LastWriteTime = $now.AddSeconds(-50)
    Check 'fresh newest wins' ((Get-OgsrLatestLog -LogsDir $d -Since $now.AddSeconds(-100) -Filter 'xray_*.log').Name -eq 'xray_new.log')
    Check 'missing dir -> null' ($null -eq (Get-OgsrLatestLog -LogsDir (Join-Path $root 'nodir')))
}

Test-Case 'module: config backup / restore' {
    $d = New-Item -ItemType Directory (Join-Path $root 'cfg1')
    $cfg = Join-Path $d 'user.ltx'; $bytes = [byte[]](0x61, 0xE9, 0x0D, 0x0A, 0xFF)
    [IO.File]::WriteAllBytes($cfg, $bytes)
    $s = New-OgsrConfigBackup -Path $cfg
    [IO.File]::WriteAllText($cfg, 'game rewrote it')
    Restore-OgsrConfigBackup -State $s; Restore-OgsrConfigBackup -State $s
    Check 'in-memory restore is byte-exact and idempotent' (([IO.File]::ReadAllBytes($cfg) -join ',') -eq ($bytes -join ','))
    $bak = Join-Path $d 'user.ltx.backup'
    $s2 = New-OgsrConfigBackup -Path $cfg -BackupPath $bak
    Check 'backup file written' (Test-Path $bak)
    Remove-Item $cfg
    Restore-OgsrConfigBackup -State $s2
    Check 'restored from backup file and backup removed' ((([IO.File]::ReadAllBytes($cfg) -join ',') -eq ($bytes -join ',')) -and -not (Test-Path $bak))
    $none = Join-Path $d 'absent.ltx'
    $s3 = New-OgsrConfigBackup -Path $none
    Set-Content $none 'created by game'
    Restore-OgsrConfigBackup -State $s3
    Check 'config that did not exist is removed' (-not (Test-Path $none))
    Restore-OgsrConfigBackup -State $s3
    Check 'second restore of absent config is harmless' (-not (Test-Path $none))
}

Test-Case 'module: Stop-OgsrProcess' {
    $p = Start-Process -FilePath (Get-Process -Id $PID).Path -ArgumentList '-NoProfile', '-Command', 'Start-Sleep 60' -PassThru -WindowStyle Hidden
    Check 'running before' (-not $p.HasExited)
    Stop-OgsrProcess -Process $p
    $p.Refresh(); Check 'killed' $p.HasExited
    Stop-OgsrProcess -Process $p; Stop-OgsrProcess -Process $null
    Check 'stopping a dead/null process is harmless' $true
}

Test-Case 'module: Wait-OgsrStableWindow' {
    $p = Start-Process -FilePath (Get-Process -Id $PID).Path -ArgumentList '-NoProfile', '-Command', 'Start-Sleep 60' -PassThru -WindowStyle Hidden
    try {
        $script:n = 0
        $probe = { param($proc) $script:n++; if ($script:n -lt 3) { [pscustomobject]@{ Handle = 1; X = 0; Y = 0; Width = 800; Height = 600 } } else { [pscustomobject]@{ Handle = 1; X = 5; Y = 6; Width = 1280; Height = 720 } } }
        $r = Wait-OgsrStableWindow -Process $p -DeadlineUtc ([DateTime]::UtcNow.AddSeconds(10)) -StableSec 0.3 -PollMs 50 -Probe $probe
        Check 'returns the stable rect' ($r.Width -eq 1280 -and $r.X -eq 5)
        $moving = { param($proc) $script:n++; [pscustomobject]@{ Handle = 1; X = $script:n; Y = 0; Width = 1280; Height = 720 } }
        $t = Invoke-Captured { Wait-OgsrStableWindow -Process $p -DeadlineUtc ([DateTime]::UtcNow.AddSeconds(1)) -StableSec 0.5 -PollMs 50 -Probe $moving }
        Check 'a moving window times out' ($t.Error -match 'Timed out waiting for a stable game window')
        $small = { param($proc) [pscustomobject]@{ Handle = 1; X = 0; Y = 0; Width = 640; Height = 480 } }
        Check 'a small window never counts' ((Invoke-Captured { Wait-OgsrStableWindow -Process $p -DeadlineUtc ([DateTime]::UtcNow.AddSeconds(1)) -StableSec 0.2 -PollMs 50 -Probe $small }).Error -match 'Timed out')
    } finally { Stop-OgsrProcess -Process $p }
    $dead = Start-Process $stubExe -PassThru -WindowStyle Hidden -RedirectStandardOutput (Join-Path $root 'whoami.out'); $dead.WaitForExit()
    $e = Invoke-Captured { Wait-OgsrStableWindow -Process $dead -DeadlineUtc ([DateTime]::UtcNow.AddSeconds(5)) -PollMs 50 -Probe { $null } }
    Check 'exited process throws' ($e.Error -match 'Game exited before opening a stable window')
}

# ===== run_replay.ps1 ==========================================================================================

function New-ReplayFixture([switch]$Matching, [string[]]$ScenarioLines = @('fixed_dt 0.016', 'cmd r_fps_lock fpslock60', 'quit')) {
    $r = New-FixtureRepo; $i = New-FixtureInstall $r -Matching:$Matching
    $exe = Join-Path $root "replay_exe_$fixtureCounter.exe"; Copy-Item $stubExe $exe
    $scn = Join-Path $root "scn_$fixtureCounter.imr"; Set-Content $scn $ScenarioLines
    return @{ Repo = $r; Install = $i; Exe = $exe; Scenario = $scn; Out = (Join-Path $root "out_$fixtureCounter") }
}

Test-Case 'replay: -WhatIf prints the plan and writes nothing' {
    $f = New-ReplayFixture -Matching
    $before = Get-Tree $f.Install
    $res = Invoke-Captured { & $replayScript -Install $f.Install -Exe $f.Exe -Scenario $f.Scenario -Label A -OutDir $f.Out -RepoRoot $f.Repo -StrictInstall -WhatIf }
    Check 'no error' (-not $res.Error) $res.Error
    Check 'install untouched' ((Get-Tree $f.Install) -eq $before)
    Check 'no output folder' (-not (Test-Path $f.Out))
    Check 'launch line, -start last' ($res.Output -match [regex]::Escape('-immersion_replay immersion_replay\') -and $res.Output -match 'client\(localhost\)')
    Check 'install check ran' ($res.Output -match 'Install files match the checkout')
}

Test-Case 'replay: install mismatch warns, -StrictInstall throws even under -WhatIf, -RepoRoot picks the checkout' {
    $f = New-ReplayFixture   # install differs
    $warn = @()
    $res = Invoke-Captured { & $replayScript -Install $f.Install -Exe $f.Exe -Scenario $f.Scenario -Label A -OutDir $f.Out -RepoRoot $f.Repo -WhatIf }
    Check 'warns, no throw' ((-not $res.Error) -and $res.Output -match 'Install differs from checkout' -and $res.Output -match 'missing: shaders')
    $strict = Invoke-Captured { & $replayScript -Install $f.Install -Exe $f.Exe -Scenario $f.Scenario -Label A -OutDir $f.Out -RepoRoot $f.Repo -StrictInstall -WhatIf }
    Check 'strict throws' ($strict.Error -match 'Install differs from checkout')
    $m = New-ReplayFixture -Matching
    $other = New-FixtureRepo 'other'; Set-Content (Join-Path $other 'Game\Resources_SoC_1.0006\gamedata\shaders\r3\3dss_b.h') 'different branch'
    $vs = Invoke-Captured { & $replayScript -Install $m.Install -Exe $m.Exe -Scenario $m.Scenario -Label A -OutDir $m.Out -RepoRoot $other -StrictInstall -WhatIf }
    Check 'same install vs another checkout differs' ($vs.Error -match 'different: shaders\\r3\\3dss_b\.h') $vs.Error
}

Test-Case 'replay: failed launch cleans up (config restored, exe copied, meta written, backup removed)' {
    $f = New-ReplayFixture -Matching
    $cfg = Join-Path $f.Install '_appdata_\user_ogsr.ltx'
    [IO.File]::WriteAllBytes($cfg, [byte[]](0x72, 0xE9, 0x0D, 0x0A))
    $res = Invoke-Captured { & $replayScript -Install $f.Install -Exe $f.Exe -Scenario $f.Scenario -Label A -OutDir $f.Out -RepoRoot $f.Repo }
    Check 'throws, game exited' ($res.Error -match 'Game exited before opening a stable window') $res.Error
    Check 'config unchanged' (([IO.File]::ReadAllBytes($cfg) -join ',') -eq '114,233,13,10')
    $dest = Join-Path $f.Out 'A'
    Check 'backup file gone' (-not (Test-Path (Join-Path $dest 'user_ogsr.ltx.backup')))
    Check 'meta.json written with exit reason' ((Get-Content (Join-Path $dest 'meta.json') -Raw | ConvertFrom-Json).exit_reason -eq 'timeout')
    Check 'exe + scenario copied' ((Test-Path (Join-Path $f.Install 'bin_x64\xrEngine_immersion.exe')) -and (Test-Path (Join-Path $f.Install ('_appdata_\immersion_replay\' + (Split-Path $f.Scenario -Leaf)))))
    $again = Invoke-Captured { & $replayScript -Install $f.Install -Exe $f.Exe -Scenario $f.Scenario -Label A -OutDir $f.Out -RepoRoot $f.Repo }
    Check 'existing output refused' ($again.Error -match 'Output already exists')
}

Test-Case 'replay: a config that did not exist is not left behind' {
    $f = New-ReplayFixture -Matching
    $cfg = Join-Path $f.Install '_appdata_\user_ogsr.ltx'
    $null = Invoke-Captured { & $replayScript -Install $f.Install -Exe $f.Exe -Scenario $f.Scenario -Label B -OutDir $f.Out -RepoRoot $f.Repo }
    Check 'still absent' (-not (Test-Path $cfg))
}

# ===== summary ===================================================================================================
Remove-Item -Recurse -Force $root -ErrorAction SilentlyContinue
Write-Host "`n$($script:passed) checks passed, $($script:failed.Count) failed"
if ($script:failed.Count) { Write-Host ($script:failed -join "`n") -ForegroundColor Red; exit 1 }
exit 0
