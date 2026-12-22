#requires -Version 5.1
# Actual candidate package, synthetic launcher and inert plugin fixtures. Never runs game or plugins.
[CmdletBinding()]param([Parameter(Mandatory=$true)][string]$ReleaseZip)
$ErrorActionPreference='Stop'
$zip=(Get-Item -LiteralPath $ReleaseZip).FullName
$temp=Join-Path ([IO.Path]::GetTempPath()) ('Leonida98-'+[guid]::NewGuid().ToString('N'))
$null=[IO.Directory]::CreateDirectory($temp)
$oldLocal=$env:LOCALAPPDATA;$oldApp=$env:APPDATA;$oldMods=$env:LARP_MODS_DIR
$env:LOCALAPPDATA=Join-Path $temp 'local';$env:APPDATA=Join-Path $temp 'app';$env:LARP_MODS_DIR=$null
$script:passed=0
function Assert($ok,$why){if(!$ok){throw $why}}
function Pass($name){$script:passed++;Write-Host "PASS $name"}
function Put($p,$text){$null=[IO.Directory]::CreateDirectory((Split-Path -Parent $p));[IO.File]::WriteAllText($p,$text)}
function Game($name){$v=Join-Path $temp $name;Put (Join-Path $v 'vodka.exe') 'inert launcher';$null=[IO.Directory]::CreateDirectory((Join-Path $v 'mods'));$v}
function Snapshot($v){(@(Get-ChildItem -LiteralPath $v -Recurse -Force|Sort-Object FullName|ForEach-Object {if($_.PSIsContainer){$_.FullName+'|DIR'}else{$_.FullName+'|'+(Get-FileHash -LiteralPath $_.FullName).Hash}})) -join "`n"}
function Digest($p){(Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash.ToLowerInvariant()}
function Status($r,$expected){Assert ($r.Status -ceq $expected) "Expected $expected got $($r.Status) | $($r.Reason)"}
function Preview($v){Get-LeonidaTransactionPreview -LauncherPath (Join-Path $v 'vodka.exe') -ModsFolder (Join-Path $v 'mods') -PayloadFolder $payload}
function Apply($v,$p,[switch]$Compatibility){Invoke-LeonidaInstallTransaction -LauncherPath (Join-Path $v 'vodka.exe') -ModsFolder (Join-Path $v 'mods') -PayloadFolder $payload -PlanKey $p.PlanKey -Confirmed -ApproveCompatibility:$Compatibility}
function Undo($v,$id,$mode='Rollback'){Invoke-LeonidaTransactionRecovery -LauncherPath (Join-Path $v 'vodka.exe') -ModsFolder (Join-Path $v 'mods') -TransactionId $id -Confirmed -Mode $mode}
function Menu($v,$answers,$code){
    $exe=(Get-Process -Id $PID).Path
    $out=$answers|& $exe -NoProfile -ExecutionPolicy Bypass -File $entry -Mode Install -LauncherPath $v
    Assert ($LASTEXITCODE -eq $code) "CLI expected exit $code : $($out -join ' | ')"
    $out -join "`n"
}
try{
    Expand-Archive -LiteralPath $zip -DestinationPath (Join-Path $temp 'package')
    $root=Join-Path $temp 'package/LeonidaNativeMap-v1.0.2-VI-All-in-One'
    $module=Import-Module (Join-Path $root 'installer/InstallerTransaction.psm1') -Force -PassThru
    $payload=Join-Path $root 'payload';$bundle=Join-Path $root 'third_party/vicehook/ViceHook.dll'
    $entry=Join-Path $root 'installer/Release-Menu.ps1'
    $v=Game 'cnf';$m=Join-Path $v 'mods'
    Put (Join-Path $m 'cnf_viethoa.asi') 'original vietnamese plugin'
    Put (Join-Path $m 'other.dll') 'original unrelated mod'
    Put (Join-Path $m 'MenuTranslation.asi') 'original localization plugin'
    Put (Join-Path $m 'LeonidaMap/progress.json') '{"progress":42}'
    Put (Join-Path $m 'LeonidaNativeMap.ini') 'custom settings'
    Put (Join-Path $m 'LeonidaMap/data/calibration.json') 'custom calibration'
    $before=Snapshot $v;$p=Preview $v;Status $p 'ReadyForConfirmation'
    Assert ($p.Base.Dependency.Decision -eq 'PlanInstallBundled' -and $p.RequiresCompatibilityApproval -and $p.Base.Dependency.MenuDisable.Count -eq 0 -and (Snapshot $v) -ceq $before) 'incorrect cnf preview'
    $r=Apply $v $p;Status $r 'BlockedNoGameWrites';Assert ((Snapshot $v) -ceq $before) 'approval guard wrote'
    $out=Menu $v @('CAI DAT') 2;Assert ((Snapshot $v) -ceq $before) 'CLI compatibility cancel wrote'
    $out=Menu $v @('DONG Y TUONG THICH','CAI DAT') 0
    Assert ($out -match 'InstalledVerifiedByHash' -and (Digest (Join-Path $m 'ViceHook.dll')) -ceq (Digest $bundle)) 'hook install failed'
    foreach($rel in @('cnf_viethoa.asi','other.dll','MenuTranslation.asi','LeonidaMap/progress.json','LeonidaNativeMap.ini','LeonidaMap/data/calibration.json')){
        $file=Get-Item -LiteralPath (Join-Path $m $rel)
        $line=$file.FullName+'|'+(Get-FileHash -LiteralPath $file.FullName).Hash
        Assert ($before.Contains($line)) "protected file changed: $rel"
    }
    $tx=@(Get-LeonidaTransactionSummaries|Where-Object {$_.Mods -eq $m -and $_.State -eq 'Committed'})
    Assert ($tx.Count -eq 1) 'journal missing'
    $installed=Snapshot $v;$p=Preview $v;$r=Apply $v $p;Status $r 'AlreadyCurrent';Assert ((Snapshot $v) -ceq $installed) 'reinstall wrote'
    $r=Undo $v $tx[0].Id;Status $r 'RolledBack';Assert ((Snapshot $v) -ceq $before) 'cnf rollback changed original mods'
    Pass 'cnf + unrelated mods + existing settings, separate approval, CLI install, idempotence and exact rollback'

    $v=Game 'menu';$m=Join-Path $v 'mods'
    Put (Join-Path $m 'cnf_viethoa.asi') 'translation'
    Put (Join-Path $m 'ExampleMenu.asi') 'existing menu'
    Put (Join-Path $m 'ViceMenu.asi') 'unverified old menu'
    Put (Join-Path $m 'ViceHook.dll') 'old unknown hook'
    Put (Join-Path $m 'ViceMenu.ini') 'keep menu config'
    $before=Snapshot $v;$p=Preview $v;Status $p 'ReadyForConfirmation'
    Assert ($p.Base.Dependency.Decision -eq 'PlanReplaceBundled' -and $p.RequiresCompatibilityApproval -and @($p.Entries|Where-Object {$_.Action -eq 'DisableMenu'}).Count -eq 2) 'replacement/disable plan wrong'
    $r=Apply $v $p;Status $r 'BlockedNoGameWrites';Assert ((Snapshot $v) -ceq $before) 'unapproved menu/hook changed'
    $r=Apply $v $p -Compatibility;Status $r 'InstalledVerifiedByHash';$id=$r.TransactionId
    Assert (!(Test-Path -LiteralPath (Join-Path $m 'ExampleMenu.asi')) -and [IO.File]::ReadAllText((Join-Path $m 'ExampleMenu.asi.disabled')) -ceq 'existing menu') 'menu disable failed'
    Assert (!(Test-Path -LiteralPath (Join-Path $m 'ViceMenu.asi')) -and [IO.File]::ReadAllText((Join-Path $m 'ViceMenu.asi.disabled')) -ceq 'unverified old menu') 'ViceMenu disable failed'
    Assert ((Digest (Join-Path $m 'ViceHook.dll')) -ceq (Digest $bundle)) 'replacement hook does not match'
    Assert ([IO.File]::ReadAllText((Join-Path $m 'cnf_viethoa.asi')) -ceq 'translation' -and [IO.File]::ReadAllText((Join-Path $m 'ViceMenu.ini')) -ceq 'keep menu config') 'unrelated files changed'
    $r=Undo $v $id;Status $r 'RolledBack';Assert ((Snapshot $v) -ceq $before) 'disabled menu / old hook not restored'
    Pass 'replace unknown exact-name hook, disable two menu candidates, exact rollback'

    $v=Game 'same-hook-menu';$m=Join-Path $v 'mods'
    Copy-Item -LiteralPath $bundle -Destination (Join-Path $m 'ViceHook.dll')
    Put (Join-Path $m 'Trainer.asi') 'alternative trainer'
    $before=Snapshot $v;$p=Preview $v;Status $p 'ReadyForConfirmation';Assert ($p.Base.Dependency.Decision -eq 'KeepOfficialSame') 'same hook not preserved'
    $r=Apply $v $p -Compatibility;Status $r 'InstalledVerifiedByHash';Assert ((Digest (Join-Path $m 'ViceHook.dll')) -ceq (Digest $bundle)) 'same official hook replaced'
    $r=Undo $v $r.TransactionId;Status $r 'RolledBack';Assert ((Snapshot $v) -ceq $before) 'same hook menu rollback failed'
    Pass 'same official hook retained and menu reversible'

    $v=Game 'collision';$m=Join-Path $v 'mods'
    Put (Join-Path $m 'ExampleMenu.asi') 'active';Put (Join-Path $m 'ExampleMenu.asi.disabled') 'existing backup'
    $before=Snapshot $v;$p=Preview $v;Status $p 'BlockDependencyReview';Assert ($p.Base.Dependency.Decision -eq 'ReviewDisabledMenuCollision' -and (Snapshot $v) -ceq $before) 'disabled backup overwritten'
    Pass 'disabled destination collision blocks before writes'

    $v=Game 'outside';Put (Join-Path $v 'OtherMenu.asi') 'outside mods'
    $before=Snapshot $v;$p=Preview $v;Status $p 'BlockDependencyReview';Assert ($p.Base.Dependency.Decision -eq 'ReviewMenuOutsideTarget' -and (Snapshot $v) -ceq $before) 'outside candidate not blocked'
    Pass 'menu outside selected target untouched'

    $v=Game 'stale';$m=Join-Path $v 'mods';Put (Join-Path $m 'ExampleMenu.asi') 'before'
    $p=Preview $v;Put (Join-Path $m 'ExampleMenu.asi') 'changed';$before=Snapshot $v
    $r=Apply $v $p -Compatibility;Status $r 'BlockedNoGameWrites';Assert ((Snapshot $v) -ceq $before) 'stale menu consent accepted'
    Pass 'menu hash changes invalidate consent'

    foreach($checkpoint in @('AfterIntent','AfterFile')){
        $v=Game ('fault-'+$checkpoint);$m=Join-Path $v 'mods';Put (Join-Path $m 'ExampleMenu.asi') 'menu';Put (Join-Path $m 'cnf_viethoa.asi') 'cnf'
        $before=Snapshot $v;$p=Preview $v
        & $module {param($n)$script:Fault=$n;function script:Checkpoint($Name,$Index){if($Name -ceq $script:Fault -and $Index -eq 0){throw "simulated menu fault $Name"}}} $checkpoint
        try{$r=Apply $v $p -Compatibility}finally{& $module {function script:Checkpoint($Name,$Index){}}}
        Status $r 'RolledBack';Assert ((Snapshot $v) -ceq $before) 'menu recovery not exact'
        Pass "automatic rollback at $checkpoint"
    }
    $v=Game 'hard-exit-after-menu';$m=Join-Path $v 'mods';Put (Join-Path $m 'ExampleMenu.asi') 'menu';Put (Join-Path $m 'cnf_viethoa.asi') 'cnf';$before=Snapshot $v
    $child=Join-Path $temp 'menu-crash.ps1'
    @'
param($Package,$Launcher,$Mods)
$ErrorActionPreference='Stop'
$module=Import-Module (Join-Path $Package 'installer/InstallerTransaction.psm1') -Force -PassThru
& $module {function script:Checkpoint($Name,$Index){if($Name -eq 'AfterFile' -and $Index -eq 0){[Environment]::Exit(77)}}}
$payload=Join-Path $Package 'payload'
$p=Get-LeonidaTransactionPreview -LauncherPath $Launcher -ModsFolder $Mods -PayloadFolder $payload
Invoke-LeonidaInstallTransaction -LauncherPath $Launcher -ModsFolder $Mods -PayloadFolder $payload -PlanKey $p.PlanKey -Confirmed -ApproveCompatibility
exit 91
'@ | Set-Content -LiteralPath $child -Encoding UTF8
    $exe=(Get-Process -Id $PID).Path
    & $exe -NoProfile -ExecutionPolicy Bypass -File $child $root (Join-Path $v 'vodka.exe') $m
    Assert ($LASTEXITCODE -eq 77 -and (Test-Path -LiteralPath (Join-Path $m 'ExampleMenu.asi.disabled'))) 'child not stopped after rename'
    $pending=@(Get-LeonidaTransactionSummaries|Where-Object {$_.Mods -eq $m -and $_.State -eq 'RecoveryRequiredOrActive'})
    Assert ($pending.Count -eq 1) 'interrupted menu journal missing'
    $r=Undo $v $pending[0].Id 'Recover';Status $r 'RolledBack';Assert ((Snapshot $v) -ceq $before) 'interrupted rename not restored'
    Pass 'hard process exit after rename, persisted recovery restores exact tree'

    $v=Game 'new-plugin';$m=Join-Path $v 'mods';Put (Join-Path $m 'cnf_viethoa.asi') 'cnf';$p=Preview $v;$r=Apply $v $p -Compatibility;Status $r 'InstalledVerifiedByHash';$id=$r.TransactionId
    Put (Join-Path $m 'new.asi') 'new plugin';$before=Snapshot $v;$r=Undo $v $id;Status $r 'RecoveryBlockedOrIncomplete';Assert ((Snapshot $v) -ceq $before) 'rollback ignored new plugin'
    Remove-Item -LiteralPath (Join-Path $m 'new.asi');$r=Undo $v $id;Status $r 'RolledBack'
    Pass 'new plugin blocks rollback of added hook, original cnf allowed'

    $v=Game 'tamper-disabled';$m=Join-Path $v 'mods';Put (Join-Path $m 'ExampleMenu.asi') 'menu'
    $p=Preview $v;$r=Apply $v $p -Compatibility;Status $r 'InstalledVerifiedByHash';$id=$r.TransactionId
    Put (Join-Path $m 'ExampleMenu.asi.disabled') 'user-changed';$before=Snapshot $v;$r=Undo $v $id;Status $r 'RecoveryBlockedOrIncomplete';Assert ((Snapshot $v) -ceq $before) 'rollback overwrote changed disabled menu'
    Pass 'changed disabled menu blocks rollback before writes'

    Write-Host "RESULT: $script:passed PASS; zero failures."
}finally{
    $env:LOCALAPPDATA=$oldLocal;$env:APPDATA=$oldApp;$env:LARP_MODS_DIR=$oldMods
    Remove-Item -LiteralPath $temp -Recurse -Force
}
