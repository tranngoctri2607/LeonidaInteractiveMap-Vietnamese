#requires -Version 5.1
# Actual release package + inert synthetic launcher. No ASI or DLL loaded.
[CmdletBinding()]param([Parameter(Mandatory=$true)][string]$ReleaseZip,[string]$NewerDll,[string]$OlderDll)
$ErrorActionPreference='Stop'
$zip=(Get-Item -LiteralPath $ReleaseZip).FullName
$temp=Join-Path ([IO.Path]::GetTempPath()) ('Leonida96-'+[guid]::NewGuid().ToString('N'))
$null=[IO.Directory]::CreateDirectory($temp)
$oldLocal=$env:LOCALAPPDATA;$oldApp=$env:APPDATA;$oldMods=$env:LARP_MODS_DIR
$env:LOCALAPPDATA=Join-Path $temp 'local';$env:APPDATA=Join-Path $temp 'app';$env:LARP_MODS_DIR=$null
$script:passed=0;$script:skipped=0
$pwsh=(Get-Process -Id $PID).Path
function Assert($ok,$why){if(!$ok){throw $why}}
function Pass($name){$script:passed++;Write-Host "PASS $name"}
function Put($p,$text){$null=[IO.Directory]::CreateDirectory((Split-Path -Parent $p));[IO.File]::WriteAllText($p,$text)}
function Game($name,[string]$launcher='vodka.exe',[switch]$NoMods){
    $p=Join-Path $temp $name
    Put (Join-Path $p $launcher) 'synthetic launcher - never executed'
    if(!$NoMods){$null=[IO.Directory]::CreateDirectory((Join-Path $p 'mods'))}
    $p
}
function Snapshot($p){(@(Get-ChildItem -LiteralPath $p -Recurse -Force|Sort-Object FullName|ForEach-Object {if($_.PSIsContainer){$_.FullName+'|DIR'}else{$_.FullName+'|'+(Get-FileHash -LiteralPath $_.FullName).Hash}})) -join "`n"}
function Get-Digest($p){(Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash.ToLowerInvariant()}
function Status($r,$expected){Assert ($r.Status -ceq $expected) "Expected $expected got $($r.Status) | $($r.Reason)"}
function Reject($label,[scriptblock]$test,$pattern){
    $err=$null;try{& $test|Out-Null}catch{$err=$_.Exception.Message}
    Assert ($err -and $err -match $pattern) "$label not rejected: $err"
    Pass $label
}
function Preview($v){
    $out=& $pwsh -NoProfile -ExecutionPolicy Bypass -File $menu -Mode Preview -LauncherPath $v -Json
    $code=$LASTEXITCODE
    $p=($out -join "`n")|ConvertFrom-Json
    Assert (($p.CanApply -and $code -eq 0) -or (!$p.CanApply -and $code -eq 2)) 'Preview exit status mismatch'
    $p
}
function Send-Menu([string[]]$Answers,[string[]]$ArgsForMenu,[int]$ExpectedCode){
    $out=$Answers|& $pwsh -NoProfile -ExecutionPolicy Bypass -File $menu @ArgsForMenu
    $code=$LASTEXITCODE
    if($code -ne $ExpectedCode){throw "Unexpected CLI exit ${code}: $($out -join ' | ')"}
    ($out -join "`n")
}
function Hook($v,$source){Copy-Item -LiteralPath $source -Destination (Join-Path $v 'mods/ViceHook.dll')}
try{
    $extract=Join-Path $temp 'release'
    Expand-Archive -LiteralPath $zip -DestinationPath $extract
    $package=Join-Path $extract 'LeonidaNativeMap-v1.0.2-VI-All-in-One'
    $menu=Join-Path $package 'installer/Release-Menu.ps1'
    $payload=Join-Path $package 'payload'
    $hook=Join-Path $package 'third_party/vicehook/ViceHook.dll'
    Assert (!(Test-Path (Join-Path $package 'native-overlay')) -and !(Test-Path (Join-Path $package 'standalone-map')) -and !(Test-Path (Join-Path $package 'CMakeLists.txt'))) 'release contains source/Standalone'
    $manifest=@(Get-Content -LiteralPath (Join-Path $package 'SHA256SUMS.txt'))
    $covered=@()
    foreach($line in $manifest){
        Assert ($line -cmatch '^([0-9a-f]{64})  ([A-Za-z0-9/_.-]+)$') 'invalid checksum list'
        $digest=$Matches[1];$name=$Matches[2]
        Assert ($name -notmatch '(^/|(^|/)\.\.(/|$))' -and $name -cnotin $covered) 'unsafe checksum relative path'
        Assert ((Get-Digest (Join-Path $package $name)) -ceq $digest) "ZIP checksum mismatch $name"
        $covered+=$name
    }
    $actual=@(Get-ChildItem -LiteralPath $package -File -Recurse|ForEach-Object {$_.FullName.Substring($package.Length+1).Replace('\','/')})
    Assert ($actual.Count -eq 31 -and $covered.Count -eq 30 -and @($actual|Where-Object {$_ -cne 'SHA256SUMS.txt' -and $_ -cnotin $covered}).Count -eq 0) 'wrong release file set'
    Pass 'ZIP exact file count, checksum inventory, no source or Standalone'
    Import-Module (Join-Path $package 'installer/PayloadBuilder.psm1') -Force
    $e=Get-LeonidaVerifiedPayload $payload
    Assert ($e.Sha256 -ceq 'ec4a5704d7f0078e6920aae049ac95b4842c51420ef46e910cd4fece210f517e') 'wrong approved ASI'
    Pass 'source-less release accepts real approved Native ASI and receipt'
    foreach($name in @('LeonidaNativeMap.asi','native-ctest.xml','build-receipt.json')){
        $f=Join-Path $payload $name;$bytes=[IO.File]::ReadAllBytes($f)
        [IO.File]::WriteAllBytes($f,([byte[]]($bytes+[byte]32)))
        Reject ("tampered "+$name) {Get-LeonidaVerifiedPayload $payload} 'Pinned release payload mismatch'
        [IO.File]::WriteAllBytes($f,$bytes)
    }
    $f=Join-Path $package 'release-manifest.json';$bytes=[IO.File]::ReadAllBytes($f)
    [IO.File]::WriteAllBytes($f,([byte[]]($bytes+[byte]32)))
    Reject 'tampered pinned release manifest' {Get-LeonidaVerifiedPayload $payload} 'release manifest'
    [IO.File]::WriteAllBytes($f,$bytes)
    Move-Item -LiteralPath $f -Destination ($f+'.saved')
    Reject 'missing release manifest cannot fall back to source build' {Get-LeonidaVerifiedPayload $payload} 'native-overlay|CMakeLists|Native source unavailable|Cannot find path'
    Move-Item -LiteralPath ($f+'.saved') -Destination $f
    $external=Join-Path $temp 'external-payload';Copy-Item -LiteralPath $payload -Destination $external -Recurse
    Reject 'external payload rejected even if byte-identical' {Get-LeonidaVerifiedPayload $external} 'bundled payload folder'
    Import-Module (Join-Path $package 'installer/InstallerTransaction.psm1') -Force
    $v=Game 'fresh' -NoMods;$before=Snapshot $v
    $p=Preview $v;Status $p 'ReadyForConfirmation'
    Assert ($p.Base.Dependency.Decision -ceq 'PlanInstallBundled' -and (Snapshot $v) -ceq $before -and !(Test-Path $env:LOCALAPPDATA)) 'preview changed game or storage'
    Pass 'CLI source-less preview: no game writes, no journal'
    $out=Send-Menu @('') @('-Mode','Install','-LauncherPath',$v) 2
    Assert ((Snapshot $v) -ceq $before -and !(Test-Path $env:LOCALAPPDATA)) 'cancel changed fixture'
    Pass 'interactive cancel before any write'
    $out=Send-Menu @('CAI DAT') @('-Mode','Install','-LauncherPath',$v) 0
    Assert ($out -match 'InstalledVerifiedByHash') "fresh install result: $out"
    $m=Join-Path $v 'mods'
    Assert ((Get-Digest (Join-Path $m 'LeonidaNativeMap.asi')) -ceq $e.Sha256 -and (Get-Digest (Join-Path $m 'ViceHook.dll')) -ceq (Get-Digest $hook)) 'fresh actual binary differs'
    Assert (Test-Path (Join-Path $m 'LeonidaMap/licenses/ViceHook-0.29.2/LICENSE')) 'missing installed license'
    Assert (Test-Path (Join-Path $m 'LeonidaMap/licenses/ViceHook-0.29.2/NOTICE.md')) 'missing installed notice'
    Assert (!(Test-Path (Join-Path $m 'ViceMenu.asi')) -and !(Test-Path (Join-Path $m 'LeonidaMap.asi'))) 'unexpected plugin'
    $tx=@(Get-LeonidaTransactionSummaries|Where-Object {$_.Mods -eq $m -and $_.State -eq 'Committed'})
    Assert ($tx.Count -eq 1) 'missing actual fresh journal';$id=$tx[0].Id
    Pass 'actual release CLI installs approved ASI, pinned hook, data, license; no other ASI'
    $installed=Snapshot $v
    $out=Send-Menu @('CAI DAT') @('-Mode','Install','-LauncherPath',$v) 0
    Assert ($out -match 'AlreadyCurrent' -and (Snapshot $v) -ceq $installed) 'repeat changed game'
    Pass 'actual release CLI idempotence'
    $list=& $pwsh -NoProfile -ExecutionPolicy Bypass -File $menu -Mode Rollback -Json
    $records=@(($list -join "`n")|ConvertFrom-Json)
    Assert (@($records|Where-Object {$_.Id -eq $id -and $_.State -eq 'Committed'}).Count -eq 1 -and (Snapshot $v) -ceq $installed) 'transaction list not read-only'
    Pass 'read-only rollback inventory'
    $out=Send-Menu @('Khoi phuc') @('-Mode','Rollback','-TransactionId',$id) 2
    Assert ((Snapshot $v) -ceq $installed) 'wrong case rollback changed files'
    $out=Send-Menu @('1','KHOI PHUC') @('-Mode','Rollback') 0
    Assert ($out -match 'RolledBack' -and (Snapshot $v) -ceq $before) 'fresh menu rollback failed'
    Pass 'release CLI exact confirmation, interactive choice and clean rollback restores tree'
    $v=Game 'upgrade';Hook $v $hook;$m=Join-Path $v 'mods'
    Put (Join-Path $m 'LeonidaNativeMap.asi') 'existing old ASI placeholder'
    Put (Join-Path $m 'LeonidaMap/progress.json') '{"played":123}'
    Put (Join-Path $m 'LeonidaNativeMap.ini') 'custom ini'
    Put (Join-Path $m 'LeonidaMap/data/calibration.json') 'custom calibration'
    Put (Join-Path $m 'LeonidaMap/data/native_vi.json') 'custom localization'
    Put (Join-Path $m 'ViceHook.ini') 'hook config'
    Put (Join-Path $m 'other.asi') 'unrelated plugin'
    $before=Snapshot $v
    $p=Preview $v
    Assert ($p.Base.Dependency.Decision -eq 'KeepOfficialSame' -and $p.RequiresAssetApproval) 'asset approval missing'
    $out=Send-Menu @('CAI DAT') @('-Mode','Install','-LauncherPath',$v) 2
    Assert ((Snapshot $v) -ceq $before) 'asset approval guard failed'
    Pass 'release separate data-update confirmation'
    $out=Send-Menu @('CAP NHAT DU LIEU','CAI DAT') @('-Mode','Install','-LauncherPath',$v) 0
    Assert ($out -match 'InstalledVerifiedByHash') 'upgrade did not install'
    Assert ((Get-Digest (Join-Path $m 'LeonidaNativeMap.asi')) -ceq $e.Sha256 -and (Get-Digest (Join-Path $m 'ViceHook.dll')) -ceq (Get-Digest $hook)) 'ASI/hook mismatch'
    Assert ([IO.File]::ReadAllText((Join-Path $m 'LeonidaMap/progress.json')) -ceq '{"played":123}' -and [IO.File]::ReadAllText((Join-Path $m 'LeonidaNativeMap.ini')) -ceq 'custom ini' -and [IO.File]::ReadAllText((Join-Path $m 'LeonidaMap/data/calibration.json')) -ceq 'custom calibration' -and [IO.File]::ReadAllText((Join-Path $m 'ViceHook.ini')) -ceq 'hook config' -and [IO.File]::ReadAllText((Join-Path $m 'other.asi')) -ceq 'unrelated plugin') 'protected file changed'
    Pass 'release preserves hook, progress, INI, calibration, other plugins'
    $tx=@(Get-LeonidaTransactionSummaries|Where-Object {$_.Mods -eq $m -and $_.State -eq 'Committed'})
    $out=Send-Menu @('KHOI PHUC') @('-Mode','Rollback','-TransactionId',$tx[0].Id) 0
    Assert ((Snapshot $v) -ceq $before) 'upgrade rollback differs'
    Pass 'release upgrade rollback restores exact original tree'
    # Reproduce the user's 9.5 preview: exact five assets, custom calibration,
    # known 0.29.2, only ASI differs. One journal entry, no extra approval.
    $v=Game 'same-as-user';Hook $v $hook;$m=Join-Path $v 'mods'
    Put (Join-Path $m 'LeonidaNativeMap.asi') 'old ASI'
    $null=[IO.Directory]::CreateDirectory((Join-Path $m 'LeonidaMap/data'))
    $null=[IO.Directory]::CreateDirectory((Join-Path $m 'LeonidaMap/icons'))
    foreach($n in @('gamersky.json','mapgenie.json','native_vi.json')){Copy-Item -LiteralPath (Join-Path $package "assets/data/$n") -Destination (Join-Path $m "LeonidaMap/data/$n")}
    foreach($n in @('gamersky_atlas.png','mapgenie_atlas.png')){Copy-Item -LiteralPath (Join-Path $package "assets/icons/$n") -Destination (Join-Path $m "LeonidaMap/icons/$n")}
    Put (Join-Path $m 'LeonidaMap/data/calibration.json') 'custom calibration'
    Put (Join-Path $m 'LeonidaMap/progress.json') 'user progress'
    Put (Join-Path $m 'LeonidaNativeMap.ini') 'user INI'
    $before=Snapshot $v;$p=Preview $v
    Assert (!$p.RequiresAssetApproval -and $p.Base.Dependency.Decision -eq 'KeepOfficialSame' -and @($p.Entries|Where-Object {$_.Action -eq 'KeepSame'}).Count -eq 5 -and @($p.Entries|Where-Object {$_.Action -eq 'BackupThenReplace'}).Count -eq 1) 'same-as-user plan differs'
    $out=Send-Menu @('CAI DAT') @('-Mode','Install','-LauncherPath',$v) 0
    $tx=@(Get-LeonidaTransactionSummaries|Where-Object {$_.Mods -eq $m -and $_.State -eq 'Committed'})
    $j=Get-Content -LiteralPath (Join-Path $tx[0].Storage 'plan.json') -Raw|ConvertFrom-Json
    Assert (@($j.entries).Count -eq 1 -and $j.entries[0].target -eq 'LeonidaNativeMap.asi' -and (Get-Digest (Join-Path $m 'LeonidaNativeMap.asi')) -eq $e.Sha256) 'same-as-user wrote more than ASI'
    $out=Send-Menu @('KHOI PHUC') @('-Mode','Rollback','-TransactionId',$tx[0].Id) 0
    Assert ((Snapshot $v) -ceq $before) 'same-as-user rollback mismatch'
    Pass 'exact user-like upgrade journals only ASI; five assets and hook untouched'
    $v=Game 'larp' 'larp.exe';$before=Snapshot $v;$p=Preview $v
    Assert ($p.Base.Launcher.Type -eq 'LARP' -and $p.CanApply) 'LARP preview failed'
    $out=Send-Menu @('CAI DAT') @('-Mode','Install','-LauncherPath',$v) 2
    Assert ((Snapshot $v) -ceq $before) 'LARP explicit acknowledgement skipped'
    Pass 'LARP discovery requires separate unverified-runtime acknowledgement'
    $v=Game 'double/VODKA';$v2=Game 'double/LARP' 'larp.exe'
    $search=Join-Path $temp 'double'
    $out=& $pwsh -NoProfile -ExecutionPolicy Bypass -File $menu -Mode Preview -SearchRoot $search -Json
    Assert ($LASTEXITCODE -eq 2 -and ((($out -join "`n")|ConvertFrom-Json).Status -eq 'NeedsLauncherSelection')) 'multiple launcher guard failed'
    $out=Send-Menu @('1') @('-Mode','Preview','-SearchRoot',$search) 0
    Assert ($out -match 'ReadyForConfirmation' -and !(Test-Path (Join-Path $v 'mods/LeonidaNativeMap.asi')) -and !(Test-Path (Join-Path $v2 'mods/LeonidaNativeMap.asi'))) 'selection preview wrote'
    Pass 'interactive multiple launcher selection, preview only'
    # A real child process exits after publishing a file from the actual release.
    $v=Game 'release-crash' -NoMods;$before=Snapshot $v
    $crashScript=Join-Path $temp 'release-crash-child.ps1'
    @'
param($Package,$Launcher,$Mods)
$ErrorActionPreference='Stop'
$m=Import-Module (Join-Path $Package 'installer/InstallerTransaction.psm1') -Force -PassThru
& $m {function script:Checkpoint($Name,$Index){if($Name -eq 'AfterFile' -and $Index -eq 1){[Environment]::Exit(77)}}}
$payload=Join-Path $Package 'payload'
$p=Get-LeonidaTransactionPreview -LauncherPath $Launcher -ModsFolder $Mods -PayloadFolder $payload
Invoke-LeonidaInstallTransaction -LauncherPath $Launcher -ModsFolder $Mods -PayloadFolder $payload -PlanKey $p.PlanKey -Confirmed
exit 91
'@ | Set-Content -LiteralPath $crashScript -Encoding UTF8
    & $pwsh -NoProfile -ExecutionPolicy Bypass -File $crashScript $package (Join-Path $v 'vodka.exe') (Join-Path $v 'mods')
    Assert ($LASTEXITCODE -eq 77 -and (Snapshot $v) -cne $before) 'controlled process termination did not publish'
    $pending=@(Get-LeonidaTransactionSummaries|Where-Object {$_.State -eq 'RecoveryRequiredOrActive' -and $_.Mods -eq (Join-Path $v 'mods')})
    Assert ($pending.Count -eq 1) 'pending release transaction missing'
    $out=Send-Menu @('KHOI PHUC') @('-Mode','Rollback','-TransactionId',$pending[0].Id) 0
    Assert ($out -match 'Recover' -and $out -match 'RolledBack' -and (Snapshot $v) -ceq $before) 'release recovery failed to restore tree'
    Pass 'release recovery selects Recover for real interrupted transaction and restores original tree'
    if($NewerDll){
        $v=Game 'newer';Hook $v $NewerDll;$p=Preview $v
        Assert ($p.Base.Dependency.Decision -eq 'KeepOfficialNewer') 'newer was not preserved in plan'
        $before=Snapshot $v;$out=Send-Menu @('CAI DAT') @('-Mode','Install','-LauncherPath',$v) 0
        Assert ((Get-Digest (Join-Path $v 'mods/ViceHook.dll')) -ceq (Get-Digest $NewerDll)) 'newer hook modified'
        $tx=@(Get-LeonidaTransactionSummaries|Where-Object {$_.Mods -eq (Join-Path $v 'mods') -and $_.State -eq 'Committed'})
        $out=Send-Menu @('KHOI PHUC') @('-Mode','Rollback','-TransactionId',$tx[0].Id) 0
        Assert ((Snapshot $v) -ceq $before) 'newer rollback differed';Pass 'real newer official hook preserved with release install/rollback'
    }else{$script:skipped++;Write-Host 'SKIP optional genuine newer DLL fixture'}
    if($OlderDll){
        $v=Game 'older';Hook $v $OlderDll;$before=Snapshot $v;$p=Preview $v
        Status $p 'ReadyForConfirmation';Assert ($p.RequiresCompatibilityApproval -and (Snapshot $v) -ceq $before) 'older hook replacement approval missing';$out=Send-Menu @('DONG Y TUONG THICH','CAI DAT') @('-Mode','Install','-LauncherPath',$v) 0;Assert ((Get-Digest (Join-Path $v 'mods/ViceHook.dll')) -ceq (Get-Digest $hook)) 'hook upgrade failed';$tx=@(Get-LeonidaTransactionSummaries|Where-Object {$_.Mods -eq (Join-Path $v 'mods') -and $_.State -eq 'Committed'});$out=Send-Menu @('KHOI PHUC') @('-Mode','Rollback','-TransactionId',$tx[0].Id) 0;Assert ((Snapshot $v) -ceq $before) 'older hook rollback failed';Pass 'real older official hook approved upgrade and rollback'
    }else{$script:skipped++;Write-Host 'SKIP optional genuine older DLL fixture'}
    Write-Host "RESULT: $script:passed PASS; $script:skipped SKIP; zero failures."
}finally{
    $env:LOCALAPPDATA=$oldLocal;$env:APPDATA=$oldApp;$env:LARP_MODS_DIR=$oldMods
    Remove-Item -LiteralPath $temp -Recurse -Force
}
