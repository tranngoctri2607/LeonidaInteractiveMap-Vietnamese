#requires -Version 5.1
# Actual candidate package, synthetic launcher and inert plugin fixtures. Never runs game or plugins.
[CmdletBinding()]param([Parameter(Mandatory=$true)][string]$ReleaseZip,[Parameter(Mandatory=$true)][string]$ViceHookZip,[string]$LegacyReleaseZip)
$ErrorActionPreference='Stop'
$zip=(Get-Item -LiteralPath $ReleaseZip).FullName
$temp=Join-Path ([IO.Path]::GetTempPath()) ('Leonida98A-'+[guid]::NewGuid().ToString('N'))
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
    Expand-Archive -LiteralPath $ViceHookZip -DestinationPath (Join-Path $temp 'upstream')
    $root=Join-Path $temp 'package/LeonidaNativeMap-v1.0.2-VI-All-in-One'
    Import-Module (Join-Path $root 'installer/InstallerTransaction.psm1') -Force
    $payload=Join-Path $root 'payload';$bundle=Join-Path $root 'third_party/vicehook/ViceHook.dll'
    $up=Join-Path $temp 'upstream/bin'
    Assert ((Digest (Join-Path $up 'ViceHook.dll')) -ceq '46392d8109bb86ebf2135725b2ad0a5aefc13c855d362841b74a8f68cbeb6db0') 'upstream hook mismatch'
    Assert ((Digest (Join-Path $up 'ViceMenu.asi')) -ceq '9c2341c313ea049d875b67561889d152b2dec3a143d783273701208ea7eda835') 'upstream menu mismatch'
    Assert ((Digest $bundle) -ceq (Digest (Join-Path $up 'ViceHook.dll'))) 'bundle mismatch'
    $v=Game 'official-pair';$m=Join-Path $v 'mods'
    foreach($f in @('ViceHook.dll','ViceMenu.asi','ViceJS.asi','ViceLua.asi','ViceLuau.asi','ViceModSdk.asi')){Copy-Item -LiteralPath (Join-Path $up $f) -Destination $m}
    foreach($f in @('cnf_viethoa.asi','GunEcho.asi','protagonist-swap.dll','LeonidaMap/progress.json','LeonidaNativeMap.ini')){Put (Join-Path $m $f) "fixture $f"}
    $before=Snapshot $v;$p=Preview $v;Status $p 'ReadyForConfirmation'
    Assert ($p.Base.Dependency.Decision -eq 'KeepOfficialSame' -and $p.Base.Dependency.Existing.OfficialVersion -eq '0.29.2' -and $p.Base.Dependency.MenuDisable.Count -eq 0 -and !$p.RequiresCompatibilityApproval -and (Snapshot $v) -ceq $before) 'official pair not preserved'
    $r=Apply $v $p;Status $r 'InstalledVerifiedByHash'
    foreach($f in @('ViceHook.dll','ViceMenu.asi','ViceJS.asi','ViceLua.asi','ViceLuau.asi','ViceModSdk.asi')){Assert ((Digest (Join-Path $m $f)) -ceq (Digest (Join-Path $up $f))) "modified $f"}
    $r=Undo $v $r.TransactionId;Status $r 'RolledBack';Assert ((Snapshot $v) -ceq $before) 'rollback not exact'
    Pass 'genuine 0.29.2 hook/menu and plugins preserved, exact rollback'
    $v=Game 'unknown-valid';$m=Join-Path $v 'mods'
    [IO.File]::WriteAllBytes((Join-Path $m 'ViceHook.dll'),([byte[]]([IO.File]::ReadAllBytes($bundle)+[byte]42)))
    Copy-Item (Join-Path $up 'ViceMenu.asi') $m
    $before=Snapshot $v;$p=Preview $v;Status $p 'BlockDependencyReview'
    Assert ($p.Base.Dependency.Decision -eq 'ReviewUnknownHook' -and !$p.CanApply -and (Snapshot $v) -ceq $before) 'unknown valid hook was not protected'
    Pass 'unknown valid hook and menu blocked without writes'
    if($LegacyReleaseZip){
        # Isolate legacy journal storage from the 9.8A cases above.
        # Both legacy install and 9.8A recovery use this same fresh root.
        $env:LOCALAPPDATA=Join-Path $temp 'legacy-local'
        $env:APPDATA=Join-Path $temp 'legacy-app'
        $null=[IO.Directory]::CreateDirectory($env:LOCALAPPDATA)
        $null=[IO.Directory]::CreateDirectory($env:APPDATA)
        Expand-Archive -LiteralPath $LegacyReleaseZip -DestinationPath (Join-Path $temp 'legacy')
        $entry=Join-Path $temp 'legacy/LeonidaNativeMap-v1.0.2-VI-All-in-One/installer/Release-Menu.ps1'
        $v=Game 'legacy-case';$m=Join-Path $v 'mods';$before=Snapshot $v
        $out=Menu $v @('CAI DAT') 0;Assert ($out -match 'InstalledVerifiedByHash') 'legacy install failed'
        $tx=@(Get-LeonidaTransactionSummaries|Where-Object {$_.Mods -eq $m -and $_.State -eq 'Committed'})
        Assert ($tx.Count -eq 1) 'legacy journal not readable'
        $r=Undo $v $tx[0].Id;Status $r 'RolledBack';Assert ((Snapshot $v) -ceq $before) 'legacy rollback not exact'
        Pass '9.8 legacy transaction read and rollback with 9.8A'
    }else{Write-Host 'SKIP legacy candidate fixture not supplied'}
    Write-Host "RESULT: $script:passed PASS; zero failures."
}finally{
    $env:LOCALAPPDATA=$oldLocal;$env:APPDATA=$oldApp;$env:LARP_MODS_DIR=$oldMods
    Remove-Item -LiteralPath $temp -Recurse -Force
}
