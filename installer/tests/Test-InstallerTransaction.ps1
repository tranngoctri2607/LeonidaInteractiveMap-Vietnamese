#requires -Version 5.1
# Disposable sandbox only. Simulated ASI via private module mock. Never execute or install it in an actual game.
[CmdletBinding()]param([string]$NewerDll,[string]$OlderDll)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$module=Import-Module (Join-Path $root 'installer/InstallerTransaction.psm1') -Force -PassThru
$payloadMod=Import-Module (Join-Path $root 'installer/PayloadBuilder.psm1') -PassThru
$bundle=Join-Path $root 'third_party/vicehook/ViceHook.dll'
$temp=Join-Path ([IO.Path]::GetTempPath()) ('Leonida95-'+[guid]::NewGuid().ToString('N'))
$null=[IO.Directory]::CreateDirectory($temp)
$oldLocal=$env:LOCALAPPDATA;$oldApp=$env:APPDATA;$oldMods=$env:LARP_MODS_DIR
$env:LOCALAPPDATA=Join-Path $temp 'local';$env:APPDATA=Join-Path $temp 'app';$env:LARP_MODS_DIR=$null
$script:passed=0;$script:skipped=0
function New-Folder($p){$null=[IO.Directory]::CreateDirectory($p);$p}
function Put($p,$text){$null=[IO.Directory]::CreateDirectory((Split-Path -Parent $p));[IO.File]::WriteAllText($p,$text)}
function New-Game($name,[switch]$NoMods){$v=New-Folder (Join-Path $temp $name);Put (Join-Path $v 'vodka.exe') 'synthetic launcher';if(!$NoMods){$null=New-Folder (Join-Path $v 'mods')};$v}
function Snapshot($p){(@(Get-ChildItem -LiteralPath $p -Recurse -Force|Sort-Object FullName|ForEach-Object {if($_.PSIsContainer){$_.FullName+'|DIR'}else{$_.FullName+'|'+(Get-FileHash -LiteralPath $_.FullName).Hash}})) -join "`n"}
function Assert($ok,$why){if(!$ok){throw $why}}
function Pass($name){$script:passed++;Write-Host "PASS $name"}
function Status($r,$expected){Assert ($r.Status -ceq $expected) "Expected $expected but got $($r.Status) : $($r.Reason)"}
function Preview($v,$payload=$fixture){Get-LeonidaTransactionPreview -LauncherPath (Join-Path $v 'vodka.exe') -ModsFolder (Join-Path $v 'mods') -PayloadFolder $payload}
function Apply($v,$p,[switch]$Assets,[switch]$Unconfirmed,[switch]$Compatibility){Invoke-LeonidaInstallTransaction -LauncherPath (Join-Path $v 'vodka.exe') -ModsFolder (Join-Path $v 'mods') -PayloadFolder $fixture -PlanKey $p.PlanKey -Confirmed:(!$Unconfirmed) -ApproveAssetUpdates:$Assets -ApproveCompatibility:$Compatibility}
function Undo($v,$id,$mode='Rollback'){Invoke-LeonidaTransactionRecovery -LauncherPath (Join-Path $v 'vodka.exe') -ModsFolder (Join-Path $v 'mods') -TransactionId $id -Mode $mode -Confirmed}
function Hook($v,$path=$bundle){Copy-Item -LiteralPath $path -Destination (Join-Path $v 'mods/ViceHook.dll')}
function Fault($name,$index=-1){
    & $module {param($n,$i) $script:FaultName=$n;$script:FaultIndex=$i;function script:Checkpoint($Name,$Index){if($Name -ceq $script:FaultName -and ($script:FaultIndex -eq -1 -or $Index -eq $script:FaultIndex)){throw "Simulated fault $Name $Index"}}} $name $index
}
function Reset-Fault {& $module {function script:Checkpoint($Name,$Index){}}}
try {
    $fixture=New-Folder (Join-Path $temp 'fixture')
    Put (Join-Path $fixture 'simulated-not-loadable.blob') 'this is a synthetic ASI fixture, not executable'
    $v=New-Game 'a-preview'
    $before=Snapshot $v
    $p=Preview $v ''
    Status $p 'AwaitWindowsBuild';Assert (!$p.CanApply -and !(Test-Path $env:LOCALAPPDATA)) 'preview created storage'
    $p=Preview $v $fixture;Status $p 'BlockInvalidPayload';Assert ((Snapshot $v) -ceq $before) 'invalid payload wrote to game'
    Pass 'default preview / missing and invalid receipt -> no storage or game writes'
    # Verify PE gate itself without creating a valid receipt or executable.
    try{$null=Get-LeonidaAsiEvidence (Join-Path $fixture 'simulated-not-loadable.blob');throw 'invalid ASI accepted'}catch{Assert ($_.Exception.Message -match 'Invalid or absent ASI|not an MZ') 'unexpected ASI validation'}
    Pass 'non-PE ASI rejected'
    & $module {function script:Get-Payload([string]$Folder){
        $f=Join-Path $Folder 'simulated-not-loadable.blob'
        [pscustomobject]@{Path=$f;Size=(Get-Item -LiteralPath $f).Length;Sha256=(Get-FileHash -LiteralPath $f -Algorithm SHA256).Hash.ToLowerInvariant()}
    }}
    $p=Preview $v;Status $p 'ReadyForConfirmation';Assert ((Snapshot $v) -ceq $before) 'preview wrote to game'
    $r=Apply $v $p -Unconfirmed;Status $r 'BlockedNoGameWrites';Assert ((Snapshot $v) -ceq $before) 'unconfirmed wrote';Pass 'explicit confirmation guard'
    $r=Apply $v $p;Status $r 'InstalledVerifiedByHash';$id=$r.TransactionId
    Assert (Test-Path (Join-Path $v 'mods/ViceHook.dll')) 'hook missing'
    Assert ((Get-FileHash (Join-Path $v 'mods/ViceHook.dll')).Hash -eq (Get-FileHash $bundle).Hash) 'hook hash incorrect'
    Assert (Test-Path (Join-Path $v 'mods/LeonidaMap/licenses/ViceHook-0.29.2/LICENSE')) 'license missing'
    Pass 'clean install, pinned hook/license/Native assets'
    $installed=Snapshot $v;$p=Preview $v;Status $p 'ReadyForConfirmation';$r=Apply $v $p;Status $r 'AlreadyCurrent';Assert ((Snapshot $v) -ceq $installed) 'repeat changed game';Pass 'idempotent repeat'
    $r=Undo $v $id;Status $r 'RolledBack';Assert ((Snapshot $v) -ceq $before) 'clean rollback did not restore tree';Pass 'committed clean install rollback'
    $r=Undo $v $id;Status $r 'AlreadyRolledBack';Pass 'rollback idempotence'
    $v=New-Game 'b-upgrade';Hook $v
    Put (Join-Path $v 'mods/LeonidaNativeMap.asi') 'old native'
    Put (Join-Path $v 'mods/LeonidaMap/progress.json') '{"played":123}'
    Put (Join-Path $v 'mods/LeonidaMap/data/calibration.json') 'custom calibration'
    Put (Join-Path $v 'mods/LeonidaNativeMap.ini') 'custom ini'
    Put (Join-Path $v 'mods/ViceHook.ini') 'hook config'
    Put (Join-Path $v 'mods/other.asi') 'another mod'
    Put (Join-Path $v 'mods/LeonidaMap/data/native_vi.json') 'custom localization'
    $before=Snapshot $v;$p=Preview $v;Assert ($p.RequiresAssetApproval -and $p.Base.Dependency.Decision -eq 'KeepOfficialSame') 'expected same/asset approval'
    $r=Apply $v $p;Status $r 'BlockedNoGameWrites';Assert ((Snapshot $v) -ceq $before) 'asset guard wrote';Pass 'separate asset replacement approval'
    $r=Apply $v $p -Assets;Status $r 'InstalledVerifiedByHash';$id=$r.TransactionId
    Assert ([IO.File]::ReadAllText((Join-Path $v 'mods/LeonidaMap/progress.json')) -ceq '{"played":123}') 'progress changed'
    Assert ([IO.File]::ReadAllText((Join-Path $v 'mods/LeonidaMap/data/calibration.json')) -ceq 'custom calibration') 'calibration changed'
    Assert ([IO.File]::ReadAllText((Join-Path $v 'mods/LeonidaNativeMap.ini')) -ceq 'custom ini') 'ini changed'
    Assert ([IO.File]::ReadAllText((Join-Path $v 'mods/ViceHook.ini')) -ceq 'hook config') 'hook config changed'
    Assert ([IO.File]::ReadAllText((Join-Path $v 'mods/other.asi')) -ceq 'another mod') 'other mod changed'
    Assert ((Get-FileHash (Join-Path $v 'mods/ViceHook.dll')).Hash -ceq (Get-FileHash $bundle).Hash) 'hook changed'
    Pass 'same hook + upgrade, backup and preserve user files'
    $r=Undo $v $id;Status $r 'RolledBack';Assert ((Snapshot $v) -ceq $before) 'upgrade rollback not byte identical';Pass 'upgrade rollback restores all original file bytes and directory tree'
    if($NewerDll){$v=New-Game 'newer';Hook $v $NewerDll;$p=Preview $v;Assert ($p.Base.Dependency.Decision -eq 'KeepOfficialNewer') 'newer decision';$before=Snapshot $v;$r=Apply $v $p;Status $r 'InstalledVerifiedByHash';Assert ((Get-FileHash (Join-Path $v 'mods/ViceHook.dll')).Hash -ceq (Get-FileHash $NewerDll).Hash) 'newer degraded';$r=Undo $v $r.TransactionId;Status $r 'RolledBack';Assert ((Snapshot $v) -ceq $before) 'newer rollback';Pass 'genuine newer hook preserved'}else{$script:skipped++}
    if($OlderDll){$v=New-Game 'older';Hook $v $OlderDll;$before=Snapshot $v;$p=Preview $v;Status $p 'ReadyForConfirmation';Assert ($p.RequiresCompatibilityApproval) 'missing older hook approval';$r=Apply $v $p;Status $r 'BlockedNoGameWrites';$r=Apply $v $p -Compatibility;Status $r 'InstalledVerifiedByHash';$r=Undo $v $r.TransactionId;Status $r 'RolledBack';Assert ((Snapshot $v) -ceq $before) 'older not restored';Pass 'genuine older hook approved upgrade and rollback'}else{$script:skipped++}
    $v=New-Game 'missingmods' -NoMods;$before=Snapshot $v;$p=Preview $v;$r=Apply $v $p;Status $r 'InstalledVerifiedByHash';$r=Undo $v $r.TransactionId;Status $r 'RolledBack';Assert ((Snapshot $v) -ceq $before) 'missing mods not fully restored';Pass 'create mods then remove only empty created folders'
    $v=New-Game 'stale';Hook $v;$p=Preview $v;Put (Join-Path $v 'mods/LeonidaNativeMap.asi') 'changed after preview';$before=Snapshot $v;$r=Apply $v $p;Status $r 'BlockedNoGameWrites';Assert ((Snapshot $v) -ceq $before) 'stale plan wrote';Pass 'stale confirmation rejected'
    foreach($spec in @(@('Prepared',-1),@('AfterDirectory',0),@('AfterIntent',0),@('AfterFile',0),@('AfterFile',8))){
        $v=New-Game ("fault-"+$spec[0]+'-'+$spec[1]) -NoMods;$before=Snapshot $v;$p=Preview $v
        Fault $spec[0] $spec[1];$r=Apply $v $p;Reset-Fault
        Status $r 'RolledBack';Assert ((Snapshot $v) -ceq $before) "fault rollback tree differs: $($spec[0])"
        Pass ("fault injection auto-rollback "+($spec -join ' '))
    }
    # Simulate interrupted rollback: fail after first published file, then refuse rollback until user recovers.
    $v=New-Game 'interrupted';Hook $v;Put (Join-Path $v 'mods/LeonidaNativeMap.asi') 'old';$before=Snapshot $v;$p=Preview $v
    & $module {function script:Checkpoint($Name,$Index){if(($Name -eq 'AfterFile' -and $Index -eq 1) -or $Name -eq 'AfterUndoFile'){throw "Simulated interruption $Name"}}}
    $r=Apply $v $p;Reset-Fault;Status $r 'RecoveryRequired';$id=$r.TransactionId
    $v2=New-Game 'blocked-pending';$p2=Preview $v2;$before2=Snapshot $v2;$r2=Apply $v2 $p2;Status $r2 'BlockedNoGameWrites';Assert ((Snapshot $v2) -ceq $before2) 'pending guard wrote'
    $r=Undo $v $id 'Recover';Status $r 'RolledBack';Assert ((Snapshot $v) -ceq $before) 'recovery did not restore';Pass 'pending journal blocks new install; recover resumes interrupted rollback'
    # Real process exit after a journaled publish: no catch/finally in the child can undo.
    $v=New-Game 'hard-exit' -NoMods;$before=Snapshot $v
    $crashScript=Join-Path $temp 'crash-child.ps1'
    @'
param($TransactionModule,$Launcher,$Mods,$Fixture)
$ErrorActionPreference='Stop'
$m=Import-Module $TransactionModule -Force -PassThru
& $m {
    function script:Get-Payload([string]$Folder){
        $f=Join-Path $Folder 'simulated-not-loadable.blob'
        [pscustomobject]@{Path=$f;Size=(Get-Item -LiteralPath $f).Length;Sha256=(Get-FileHash -LiteralPath $f -Algorithm SHA256).Hash.ToLowerInvariant()}
    }
    function script:Checkpoint($Name,$Index){if($Name -eq 'AfterFile' -and $Index -eq 1){[Environment]::Exit(77)}}
}
$p=Get-LeonidaTransactionPreview -LauncherPath $Launcher -ModsFolder $Mods -PayloadFolder $Fixture
Invoke-LeonidaInstallTransaction -LauncherPath $Launcher -ModsFolder $Mods -PayloadFolder $Fixture -PlanKey $p.PlanKey -Confirmed
exit 91
'@ | Set-Content -LiteralPath $crashScript -Encoding UTF8
    $pwsh=(Get-Process -Id $PID).Path
    & $pwsh -NoProfile -ExecutionPolicy Bypass -File $crashScript (Join-Path $root 'installer/InstallerTransaction.psm1') (Join-Path $v 'vodka.exe') (Join-Path $v 'mods') $fixture
    Assert ($LASTEXITCODE -eq 77) "hard exit did not happen: $LASTEXITCODE"
    Assert ((Snapshot $v) -cne $before) 'hard exit occurred before any mutation'
    $treeBeforeList=Snapshot $v
    $pending=@(Get-LeonidaTransactionSummaries|Where-Object {$_.State -eq 'RecoveryRequiredOrActive'})
    Assert ($pending.Count -eq 1 -and $pending[0].Mods -eq (Join-Path $v 'mods') -and (Snapshot $v) -ceq $treeBeforeList) 'expected one persisted interrupted transaction from read-only list'
    $r=Undo $v $pending[0].Id 'Recover';Status $r 'RolledBack';Assert ((Snapshot $v) -ceq $before) 'hard-exit recovery not identical';Pass 'real process exit after publish; persisted recovery restores tree'
    # Later transaction blocks rollback of earlier active transaction for same mods.
    $v=New-Game 'ordered';Hook $v;Put (Join-Path $v 'mods/LeonidaNativeMap.asi') 'pre-transaction';$before=Snapshot $v
    $p=Preview $v;$r=Apply $v $p;Status $r 'InstalledVerifiedByHash';$first=$r.TransactionId
    $originalFixture=[IO.File]::ReadAllText((Join-Path $fixture 'simulated-not-loadable.blob'))
    Put (Join-Path $fixture 'simulated-not-loadable.blob') 'second approved test build';$p=Preview $v;$r=Apply $v $p;Status $r 'InstalledVerifiedByHash';$second=$r.TransactionId
    $beforeSecond=Snapshot $v;$r=Undo $v $first;Status $r 'RecoveryBlockedOrIncomplete';Assert ((Snapshot $v) -ceq $beforeSecond) 'older tx rollback wrote'
    $r=Undo $v $second;Status $r 'RolledBack';$r=Undo $v $first;Status $r 'RolledBack';Assert ((Snapshot $v) -ceq $before) 'ordered rollback incorrect'
    Put (Join-Path $fixture 'simulated-not-loadable.blob') $originalFixture;Pass 'rollback ordering protects newer committed transaction'
    $v=New-Game 'unrelated-root';$p=Preview $v;$r=Apply $v $p;Status $r 'InstalledVerifiedByHash';$id=$r.TransactionId
    Put (Join-Path $v 'root-plugin.asi') 'new root plugin';$before=Snapshot $v;$r=Undo $v $id;Status $r 'RecoveryBlockedOrIncomplete';Assert ((Snapshot $v) -ceq $before) 'root plugin dependency changed';Pass 'new root plugin blocks rollback of added hook'
    $v=New-Game 'conflict';Hook $v;$p=Preview $v;$r=Apply $v $p;Status $r 'InstalledVerifiedByHash';$id=$r.TransactionId
    Put (Join-Path $v 'mods/LeonidaNativeMap.asi') 'user changed after install';$before=Snapshot $v;$r=Undo $v $id;Status $r 'RecoveryBlockedOrIncomplete';Assert ((Snapshot $v) -ceq $before) 'conflict modified';Pass 'rollback refuses files changed after commit'
    $v=New-Game 'hook-dependent';$p=Preview $v;$r=Apply $v $p;Status $r 'InstalledVerifiedByHash';$id=$r.TransactionId;Put (Join-Path $v 'mods/new-plugin.asi') 'plugin installed later';$before=Snapshot $v
    $r=Undo $v $id;Status $r 'RecoveryBlockedOrIncomplete';Assert ((Snapshot $v) -ceq $before) 'new plugin or hook changed';Pass 'rollback protects newly added plugin dependency'
    $v=New-Game 'wrong-target';Hook $v;$p=Preview $v;$r=Apply $v $p;Status $r 'InstalledVerifiedByHash';$id=$r.TransactionId
    $v2=New-Game 'wrong-target2';$before=Snapshot $v2;$r=Undo $v2 $id;Status $r 'RecoveryBlockedOrIncomplete';Assert ((Snapshot $v2) -ceq $before) 'wrong target wrote';Pass 'rollback requires recorded launcher and target'
    $v=New-Game 'corrupt-backup';Hook $v;Put (Join-Path $v 'mods/LeonidaNativeMap.asi') 'original';$p=Preview $v;$r=Apply $v $p;Status $r 'InstalledVerifiedByHash';$id=$r.TransactionId;$backup=Get-ChildItem -LiteralPath $r.Storage -Filter '*.old.blob'|Select-Object -First 1
    Put $backup.FullName 'corrupt';$before=Snapshot $v;$r=Undo $v $id;Status $r 'RecoveryBlockedOrIncomplete';Assert ((Snapshot $v) -ceq $before) 'corrupt backup led to writes';Pass 'corrupt backup rejected before rollback'
    Write-Host "RESULT: $script:passed PASS; $script:skipped SKIP; zero failures."
}finally{
    $env:LOCALAPPDATA=$oldLocal;$env:APPDATA=$oldApp;$env:LARP_MODS_DIR=$oldMods
    Remove-Module $module -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $temp -Recurse -Force
}
