#requires -Version 5.1
[CmdletBinding()]
param([string]$NewerDll)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$module=Import-Module (Join-Path $root 'installer/InstallerPlanner.psm1') -Force -PassThru
$bundle=Join-Path $root 'third_party/vicehook/ViceHook.dll'
$temp=Join-Path ([IO.Path]::GetTempPath()) ('Leonida94-'+[guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($temp)|Out-Null
$oldLocal=$env:LOCALAPPDATA;$oldApp=$env:APPDATA;$oldMods=$env:LARP_MODS_DIR
$env:LOCALAPPDATA=Join-Path $temp 'local';$env:APPDATA=Join-Path $temp 'app';$env:LARP_MODS_DIR=$null
$script:passed=0;$script:skipped=0
function New-TestDirectory($p){[IO.Directory]::CreateDirectory($p)|Out-Null;$p}
function Put($p,$content){[IO.Directory]::CreateDirectory((Split-Path -Parent $p))|Out-Null;[IO.File]::WriteAllText($p,$content)}
function Loader($case,$name='vodka.exe',[switch]$Bin,[switch]$NoMods){$p=New-TestDirectory (Join-Path $temp $case);if($Bin){$p=New-TestDirectory (Join-Path $p 'bin')};Put (Join-Path $p $name) 'synthetic filename only';if(!$NoMods){$null=New-TestDirectory (Join-Path $p 'mods')};$p}
function Hook($p,$file=$bundle){Copy-Item -LiteralPath $file -Destination (Join-Path $p 'ViceHook.dll')}
function Snapshot { (@(Get-ChildItem -LiteralPath $temp -Recurse -Force | Sort-Object FullName | ForEach-Object {if($_.Attributes -band [IO.FileAttributes]::ReparsePoint){$_.FullName+'|LINK'}elseif($_.PSIsContainer){$_.FullName+'|DIR'}else{$_.FullName+'|'+(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash}})) -join "`n" }
function Assert($passed,$message){if(!$passed){throw $message}}
function Check($name,$expected,$params,$decision=''){
    $before=Snapshot
    $p=Get-LeonidaInstallerPlan @params
    Assert ((Snapshot) -ceq $before) "$name modified fixture"
    Assert ($p.ReadOnly -and !$p.WriteEnabled -and !$p.PayloadReady -and $p.RuntimeCompatibility -eq 'NotVerified') "$name false install claim"
    Assert ($p.Status -eq $expected) "$name expected $expected; got $($p.Status) : $($p.Reason)"
    if($decision){Assert ($p.Dependency.Decision -eq $decision) "$name expected dependency $decision got $($p.Dependency.Decision)"}
    $script:passed++;Write-Host "PASS $name -> $expected $decision (tree and hashes unchanged)"
    $p
}
function Action($p,$target,$expected){$a=@($p.Actions|Where-Object {$_.Target -eq $target});Assert ($a.Count -eq 1 -and $a[0].Action -eq $expected) "Expected $target $expected"}
$config=Join-Path $env:APPDATA 'app.skuza.vodka/launcher-config.json'
try {
    $v=Loader 'clean';Put (Join-Path $v 'SDL3.dll') 'ordinary loader dll'
    $p=Check 'clean VODKA, inert root loader DLL' 'PreviewReady' @{LauncherPath=$v} 'PlanInstallBundled'
    Action $p 'ViceHook.dll' 'Create';Action $p 'LeonidaNativeMap.asi' 'AwaitWindowsBuild';Assert ($p.Actions.Count -eq 10) 'inventory count'
    $v=Loader 'missing' -NoMods;$p=Check 'missing standard mods' 'PreviewReady' @{LauncherPath=$v} 'PlanInstallBundled';Assert (!(Test-Path (Join-Path $v 'mods'))) 'mods created'
    $v=Loader 'same';$m=Join-Path $v 'mods';Hook $m
    Put (Join-Path $m 'LeonidaMap/progress.json') '{"myProgress":true}'
    Put (Join-Path $m 'LeonidaNativeMap.ini') 'my config'
    Put (Join-Path $m 'ViceHook.ini') 'hook config'
    Put (Join-Path $m 'LeonidaMap/data/calibration.json') 'my calibration'
    Put (Join-Path $m 'LeonidaMap/data/native_vi.json') 'old localization'
    Copy-Item (Join-Path $root 'assets/data/mapgenie.json') (Join-Path $m 'LeonidaMap/data/mapgenie.json')
    Put (Join-Path $m 'LeonidaNativeMap.asi') 'old native'
    Put (Join-Path $m 'other.asi') 'other mod'
    $p=Check 'same hook, upgrade with user state' 'PreviewReady' @{LauncherPath=(Join-Path $v 'vodka.exe')} 'KeepOfficialSame'
    Assert ($p.Actions.Count -eq 7 -and @($p.Actions|Where-Object {$_.Target -eq 'ViceHook.dll' -or $_.Target -match 'progress|\.ini$|other\.asi'}).Count -eq 0) 'protected payload'
    Action $p 'LeonidaMap/data/calibration.json' 'PreserveExisting';Action $p 'LeonidaMap/data/native_vi.json' 'BackupThenReplace';Action $p 'LeonidaMap/data/mapgenie.json' 'KeepSame';Action $p 'LeonidaNativeMap.asi' 'AwaitWindowsBuild'
    if($NewerDll){$v=Loader 'newer';Hook (Join-Path $v 'mods') $NewerDll;$p=Check 'genuine newer official DLL' 'PreviewReady' @{LauncherPath=$v} 'KeepOfficialNewer';Assert ($p.Actions.Count -eq 7) 'newer hook must not be planned'}else{$script:skipped++;Write-Host 'SKIP optional genuine newer DLL'}
    $v=Loader 'larp-parent' 'larp.exe' -Bin -NoMods;$m=New-TestDirectory (Join-Path (Split-Path -Parent $v) 'mods');Hook $m
    $p=Check 'LARP bin with parent mods' 'PreviewReady' @{LauncherPath=(Split-Path -Parent $v)} 'KeepOfficialSame';Assert ($p.SelectedMods.Path -eq $m) 'parent target'
    $v=Loader 'extra';$m=New-TestDirectory (Join-Path $temp 'extra-mods');Hook $m;Put $config (@{paths=@{modsDir=$m}}|ConvertTo-Json)
    $p=Check 'VODKA config custom mods' 'PreviewReady' @{LauncherPath=$v} 'KeepOfficialSame';Assert ($p.SelectedMods.Path -eq $m) 'config target'
    Hook (Join-Path $v 'mods');$null=Check 'duplicate hooks' 'BlockMultipleHookCandidates' @{LauncherPath=$v};Remove-Item (Join-Path $v 'mods/ViceHook.dll')
    $null=Check 'explicit wrong mods while hook in configured folder' 'BlockDependencyReview' @{LauncherPath=$v;ModsFolder=(Join-Path $v 'mods')} 'BlockHookOutsideTarget'
    Put (Join-Path $v 'mods/LeonidaNativeMap.asi') 'old native';$null=Check 'native in alternate location' 'BlockOtherNativeMap' @{LauncherPath=$v}
    Remove-Item (Join-Path $v 'mods/LeonidaNativeMap.asi')
    Remove-Item (Join-Path $m 'ViceHook.dll');$null=Check 'two empty possible mods folders' 'NeedsModsSelection' @{LauncherPath=$v}
    $null=Check 'explicit discovered mods choice' 'PreviewReady' @{LauncherPath=$v;ModsFolder=$m} 'PlanInstallBundled'
    Put $config (@{paths=@{modsDir=(Join-Path $temp 'absent-extra')}}|ConvertTo-Json);$null=Check 'missing configured mods directory' 'ReviewConfiguredModsPath' @{LauncherPath=$v}
    Put $config '{unparseable';$null=Check 'invalid VODKA config' 'BlockUnsafeOrUnreadablePath' @{LauncherPath=$v};Remove-Item $config
    $v=Loader 'larp-env' 'larp.exe';$m=New-TestDirectory (Join-Path $temp 'env-mods');Hook $m;$env:LARP_MODS_DIR=$m
    $p=Check 'LARP_MODS_DIR' 'PreviewReady' @{LauncherPath=$v} 'KeepOfficialSame';Assert ($p.SelectedMods.Path -eq $m) 'env target';$env:LARP_MODS_DIR=$null
    $v=Loader 'local';$m=New-TestDirectory (Join-Path $env:LOCALAPPDATA 'VODKA/mods');Hook $m
    $p=Check 'LocalAppData VODKA fallback' 'PreviewReady' @{LauncherPath=$v} 'KeepOfficialSame';Assert ($p.SelectedMods.Path -eq $m) 'local target';Remove-Item -LiteralPath (Join-Path $env:LOCALAPPDATA 'VODKA') -Recurse
    $d=New-TestDirectory (Join-Path $temp 'discovery');$v=Loader 'discovery/VODKA';$l=Loader 'discovery/LARP' 'larp.exe'
    $null=Check 'two discoverable launchers' 'NeedsLauncherSelection' @{SearchRoot=@($d)}
    $p=Check 'choose one launcher explicitly' 'PreviewReady' @{LauncherPath=$l} 'PlanInstallBundled';Assert ($p.Launcher.Type -eq 'LARP') 'explicit loader'
    $null=Check 'search budget reached' 'NeedsExplicitLauncher' @{SearchRoot=@($d);MaxDirectories=1}
    $null=Check 'one automatically discovered launcher' 'PreviewReady' @{SearchRoot=@($v)} 'PlanInstallBundled'
    $null=Check 'missing launcher' 'NeedsLauncherPath' @{LauncherPath=(Join-Path $temp 'unknown')}
    $null=Check 'arbitrary manual mods not discovered' 'ReviewManualModsPath' @{LauncherPath=$v;ModsFolder=(New-TestDirectory (Join-Path $temp 'arbitrary'))}
    $v=Loader 'root-hook';Hook $v;$null=Check 'hook outside target in root' 'BlockDependencyReview' @{LauncherPath=$v} 'BlockHookOutsideTarget'
    $v=Loader 'standalone';Put (Join-Path $v 'mods/LeonidaMap.asi') 'standalone';$null=Check 'active standalone' 'BlockDependencyReview' @{LauncherPath=$v} 'BlockStandaloneActive'
    $v=Loader 'disabled-hook';Copy-Item $bundle (Join-Path $v 'mods/ViceHook.dll.off');$null=Check 'disabled hook' 'BlockDependencyReview' @{LauncherPath=$v} 'BlockDisabledHook'
    $v=Loader 'disabled-native';Put (Join-Path $v 'mods/LeonidaNativeMap.asi.disabled') 'disabled';$null=Check 'disabled native' 'BlockUnsafeOrUnreadablePath' @{LauncherPath=$v}
    $v=Loader 'asset-directory';$null=New-TestDirectory (Join-Path $v 'mods/LeonidaMap/data/native_vi.json');$null=Check 'asset destination is a directory' 'BlockUnsafeOrUnreadablePath' @{LauncherPath=$v}
    $v=Loader 'license-conflict';Put (Join-Path $v 'mods/LeonidaMap/licenses/ViceHook-0.14.2/LICENSE') 'not our license';$p=Check 'license collision' 'ReviewPayloadConflict' @{LauncherPath=$v} 'PlanInstallBundled';Action $p 'LeonidaMap/licenses/ViceHook-0.14.2/LICENSE' 'ReviewConflict'
    $v=Loader 'linked-path' -NoMods;$m=New-TestDirectory (Join-Path $temp 'real-mods');$link=Join-Path $v 'mods'
    try {New-Item -ItemType SymbolicLink -Path $link -Target $m -ErrorAction Stop|Out-Null}catch{$script:skipped++;Write-Host 'SKIP symlink creation not permitted'}
    if(Test-Path -LiteralPath $link){$null=Check 'linked mods rejected' 'BlockUnsafeOrUnreadablePath' @{LauncherPath=$v};[IO.Directory]::Delete($link)}
    $v=Loader 'running-game'
    & $module {function script:Get-RunningGameNames {@('vodka')}}
    $null=Check 'running game guard (mock)' 'BlockGameRunning' @{LauncherPath=$v}
    Write-Host "RESULT: $script:passed PASS; $script:skipped SKIP; zero failures."
} finally {
    $env:LOCALAPPDATA=$oldLocal;$env:APPDATA=$oldApp;$env:LARP_MODS_DIR=$oldMods
    Remove-Module $module -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $temp -Recurse -Force
}
