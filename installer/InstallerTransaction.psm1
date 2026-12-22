# Module 9.8 – transaction engine. Never loads or executes a DLL/ASI.
Set-StrictMode -Version Latest
$script:PackageRoot=Split-Path -Parent $PSScriptRoot
$script:Planner=Import-Module (Join-Path $PSScriptRoot 'InstallerPlanner.psm1') -PassThru
Import-Module (Join-Path $PSScriptRoot 'PayloadBuilder.psm1')
$script:InventoryPath=Join-Path $PSScriptRoot 'install-plan-manifest.json'
$script:InventoryHash='c3dc6a4a9f2babdab6ac07ea58d4c802af1e1abea758e42c897eb8df0eb9ad1a'

function Safe([string]$p){& $script:Planner {param($v) Get-SafePathFact $v} $p}
function Hash([string]$p){
    $f=Safe $p
    if(!$f.Exists){return $null}
    if($f.IsDirectory){throw "Expected file, found directory: $p"}
    (Get-FileHash -LiteralPath $f.Path -Algorithm SHA256 -ErrorAction Stop).Hash.ToLowerInvariant()
}
function IsHash($h){$h -is [string] -and $h -cmatch '^[0-9a-f]{64}$'}
function Guard-Game {
    $running=@(& $script:Planner {Get-RunningGameNames})
    if($running.Count){throw ('Game or launcher running: '+($running -join ', '))}
}
function Get-Inventory([switch]$Legacy) {
    $path=$script:InventoryPath;$pin=$script:InventoryHash
    if($Legacy){$path=Join-Path $PSScriptRoot 'install-plan-manifest-v0142-legacy.json';$pin='237ffbe5e4b520380dfc0e4cd3d120d61cfadee8a1f214f7643de93147f28a5e'}
    if((Hash $path) -cne $pin){throw 'Inventory checksum mismatch'}
    $m=[IO.File]::ReadAllText($path)|ConvertFrom-Json
    $map=@{}
    foreach($e in $m.files){$map[$e.target]=$e}
    $map
}
function Get-Payload([string]$Folder){Get-LeonidaVerifiedPayload $Folder}
function Get-PreviewKey($Base,$Entries){
    # No source path supplied by the caller is trusted during apply.
    $key=[ordered]@{launcher=$Base.Launcher.Executable;mods=$Base.SelectedMods.Path;dependency=$Base.Dependency.Decision;hook=$(if($Base.Dependency.Existing){$Base.Dependency.Existing.Sha256}else{$null});candidates=@($Base.ModsCandidates|ForEach-Object {$_.Path}|Sort-Object);plugins=@($Base.Dependency.ExistingPlugins|ForEach-Object {[ordered]@{path=$_.Path;hash=$_.Sha256}});entries=@($Entries|ForEach-Object {[ordered]@{target=$_.Target;action=$_.Action;old=$_.OldHash;new=$_.NewHash}})}
    $sha=[Security.Cryptography.SHA256]::Create()
    try{[BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes(($key|ConvertTo-Json -Depth 7 -Compress)))).Replace('-','').ToLowerInvariant()}finally{$sha.Dispose()}
}
function Get-LeonidaTransactionPreview {
    [CmdletBinding()]
    param([string]$LauncherPath,[string[]]$SearchRoot=@(),[string]$ModsFolder,[string]$PayloadFolder,[switch]$OnlineLookup,[string]$OnlineVersionHint)
    $ErrorActionPreference='Stop'
    $base=Get-LeonidaInstallerPlan -LauncherPath $LauncherPath -SearchRoot $SearchRoot -ModsFolder $ModsFolder -OnlineLookup:$OnlineLookup -OnlineVersionHint $OnlineVersionHint
    $r=[pscustomobject]@{Stage='9.8A';Status=$base.Status;Reason=$base.Reason;Base=$base;Entries=@();PayloadReady=$false;CanApply=$false;RequiresAssetApproval=$false;RequiresCompatibilityApproval=$false;PlanKey=$null;RuntimeCompatibility='NotVerified'}
    if($base.Status -ne 'PreviewReady'){return $r}
    try {
        $inv=Get-Inventory
        $payload=$null
        if($PayloadFolder){$payload=Get-Payload $PayloadFolder}
        $entries=@()
        foreach($a in $base.Actions){
            $src=$null;$new=$a.SourceHash;$action=$a.Action
            if($a.Target -ceq 'LeonidaNativeMap.asi'){
                if($payload){$src=$payload.Path;$new=$payload.Sha256;$action=if(!$a.ExistingHash){'Create'}elseif($a.ExistingHash -ceq $new){'KeepSame'}else{'BackupThenReplace'}}
            }elseif($action -eq 'DisableMenu'){
                $src=$null
            }else{
                if(!$inv.ContainsKey($a.Target)){throw 'Unexpected target in planner'}
                $src=Join-Path $script:PackageRoot $inv[$a.Target].source
            }
            $entries+=[pscustomobject]@{Target=$a.Target;Action=$action;OldHash=$a.ExistingHash;NewHash=$new;Source=$src}
        }
        $r.Entries=$entries
        $r.RequiresAssetApproval=(@($entries|Where-Object {$_.Action -eq 'BackupThenReplace' -and $_.Target -notin @('LeonidaNativeMap.asi','ViceHook.dll')}).Count -gt 0)
        $r.RequiresCompatibilityApproval=(@($entries|Where-Object {$_.Action -eq 'DisableMenu' -or ($_.Action -eq 'BackupThenReplace' -and $_.Target -eq 'ViceHook.dll')}).Count -gt 0) -or ($base.Dependency.ProposeBundledInstall -and $base.Dependency.ExistingPlugins.Count -gt 0)
        if(!$payload){$r.Status='AwaitWindowsBuild';$r.Reason='Build and CTest receipt required; preview only';return $r}
        $r.PayloadReady=$true;$r.CanApply=$true;$r.Status='ReadyForConfirmation';$r.Reason='No files written; user confirmation required';$r.PlanKey=Get-PreviewKey $base $entries
    }catch{$r.Status='BlockInvalidPayload';$r.Reason=$_.Exception.Message;$r.CanApply=$false;$r.PlanKey=$null}
    $r
}
function IsWithin([string]$Path,[string]$Parent){
    $sep=[IO.Path]::DirectorySeparatorChar
    $Path -ieq $Parent -or $Path.StartsWith($Parent.TrimEnd([char[]]@('\','/'))+$sep,[StringComparison]::OrdinalIgnoreCase)
}
function Get-TxRoot {
    if(!$env:LOCALAPPDATA){throw 'LOCALAPPDATA required for safe transaction storage'}
    (Safe (Join-Path $env:LOCALAPPDATA 'LeonidaNativeMap/Installer/Transactions')).Path
}
function Assert-ExternalRoot([string]$Root,$Launcher,$Candidates){
    $locations=@($Launcher.Directory,$script:PackageRoot)+@($Candidates|ForEach-Object {$_.Path})
    if([IO.Path]::GetFileName($Launcher.Directory) -ieq 'bin'){$locations+=Split-Path -Parent $Launcher.Directory}
    foreach($p in $locations){if((IsWithin $Root $p) -or (IsWithin $p $Root)){throw "Transaction storage overlaps source or game/load folder: $p"}}
}
function Open-TxLock([string]$Root){
    $f=Safe $Root
    if($f.Exists -and !$f.IsDirectory){throw 'Transaction storage is not a directory'}
    $null=[IO.Directory]::CreateDirectory($Root)
    $lock=Safe (Join-Path $Root 'installer.lock')
    if($lock.Exists -and $lock.IsDirectory){throw 'Invalid lock path'}
    [IO.File]::Open($lock.Path,[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
}
function Write-NewBytes([string]$Path,[byte[]]$Bytes){
    $f=Safe $Path
    if($f.Exists){throw "Refusing to overwrite journal file: $Path"}
    $s=[IO.FileStream]::new($f.Path,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None,4096,[IO.FileOptions]::WriteThrough)
    try{$s.Write($Bytes,0,$Bytes.Length);$s.Flush($true)}finally{$s.Dispose()}
}
function Write-Record([string]$Path,[string]$Text){
    $tmp=$Path+'.new'
    Write-NewBytes $tmp ([Text.Encoding]::UTF8.GetBytes($Text))
    [IO.File]::Move($tmp,$Path)
}
function Marker([string]$Dir,[string]$Name,[string]$Id){
    $p=Join-Path $Dir $Name
    if(!(HasMarker $Dir $Name $Id)){Write-Record $p $Id}
}
function HasMarker([string]$Dir,[string]$Name,[string]$Id){
    $p=Safe (Join-Path $Dir $Name)
    if(!$p.Exists){return $false}
    if($p.IsDirectory -or $p.Item.Length -ne $Id.Length -or [IO.File]::ReadAllText($p.Path) -cne $Id){throw "Invalid transaction marker: $Name"}
    $true
}
function Copy-Durable([string]$From,[string]$To,[string]$Expected){
    if((Hash $From) -cne $Expected){throw "Source hash changed: $From"}
    $f=Safe $To
    if($f.Exists){throw "Destination already exists: $To"}
    $input=[IO.File]::Open($From,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
    try{
        $output=[IO.FileStream]::new($f.Path,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None,65536,[IO.FileOptions]::WriteThrough)
        try{$input.CopyTo($output);$output.Flush($true)}finally{$output.Dispose()}
    }finally{$input.Dispose()}
    if((Hash $f.Path) -cne $Expected){throw "Copy verification failed: $To"}
}
function Blob([string]$Dir,[int]$Index,[string]$Kind){Join-Path $Dir ("$Index.$Kind.blob")}
function Dest([string]$Mods,[string]$Target){(Safe (Join-Path $Mods $Target)).Path}
function DirDest([string]$Mods,[string]$Rel){if(!$Rel){(Safe $Mods).Path}else{Dest $Mods $Rel}}
function Get-TargetParents([string]$Target){
    $p=$Target
    while($p.Contains('/')){$p=$p.Substring(0,$p.LastIndexOf('/'));$p}
    ''
}
function Get-MissingDirs([string]$Mods,$Entries){
    $all=@()
    foreach($e in $Entries){
        foreach($rel in @(Get-TargetParents $e.Target)){
            $f=Safe (DirDest $Mods $rel)
            if($f.Exists -and !$f.IsDirectory){throw "Parent is not a directory: $($f.Path)"}
            if(!$f.Exists -and $rel -cnotin $all){$all+= $rel}
        }
    }
    @($all|Sort-Object { $_.Length })
}
function Check-Space([string]$Root,[string]$Mods,$Entries){
    $backupBytes=[long]0;$stageBytes=[long]0
    foreach($e in $Entries){
        if($e.Action -ne 'DisableMenu'){$stageBytes+=[long](Get-Item -LiteralPath $e.Source).Length}
        if($e.OldHash){$backupBytes+=[long](Get-Item -LiteralPath (Dest $Mods $e.Target)).Length}
    }
    $txDrive=[IO.DriveInfo]::new([IO.Path]::GetPathRoot($Root))
    $gameDrive=[IO.DriveInfo]::new([IO.Path]::GetPathRoot($Mods))
    if($txDrive.Name -eq $gameDrive.Name){if($txDrive.AvailableFreeSpace -lt ($backupBytes+2*$stageBytes+4MB)){throw 'Insufficient space on transaction/game volume'}}
    else{if($txDrive.AvailableFreeSpace -lt ($backupBytes+$stageBytes+2MB) -or $gameDrive.AvailableFreeSpace -lt ($stageBytes+2MB)){throw 'Insufficient backup or game volume space'}}
}
function IsMenuTarget([string]$Name){
    $Name -match '^[A-Za-z0-9][A-Za-z0-9 _.-]{0,115}\.(asi|dll)$' -and
    $Name -match '(menu|trainer)' -and
    $Name -notmatch '(viethoa|locali[sz]|translation|language|^Leonida|^ViceHook)'
}
function IsDisableEntry($Entry){
    $null -ne $Entry.PSObject.Properties['action'] -and $Entry.action -ceq 'DisableMenu'
}
function Get-MenuState([string]$Mods,$Entry){
    $active=Dest $Mods $Entry.target;$disabled=Dest $Mods ($Entry.target+'.disabled')
    $a=Hash $active;$b=Hash $disabled
    if($a -ceq $Entry.oldHash -and $null -eq $b){return 'Active'}
    if($null -eq $a -and $b -ceq $Entry.oldHash){return 'Disabled'}
    throw "Menu file or disabled destination changed: $active"
}
function Move-Menu([string]$Mods,$Entry,[switch]$Restore){
    Guard-Game
    $state=Get-MenuState $Mods $Entry
    $active=Dest $Mods $Entry.target;$disabled=Dest $Mods ($Entry.target+'.disabled')
    if($Restore){if($state -eq 'Disabled'){[IO.File]::Move($disabled,$active)}}
    else{if($state -ne 'Active'){throw 'Menu is no longer active'};[IO.File]::Move($active,$disabled)}
    $expected=if($Restore){'Active'}else{'Disabled'}
    if((Get-MenuState $Mods $Entry) -ne $expected){throw 'Menu rename verification failed'}
}
function Read-Journal([string]$Dir){
    $df=Safe $Dir;$id=[IO.Path]::GetFileName($df.Path)
    if(!$df.Exists -or !$df.IsDirectory -or $id -cnotmatch '^[0-9a-f]{32}$' -or !(HasMarker $Dir 'prepared' $id)){throw 'Invalid or unprepared transaction'}
    $pf=Safe (Join-Path $Dir 'plan.json');$hf=Safe (Join-Path $Dir 'plan.sha256')
    if(!$pf.Exists -or $pf.IsDirectory -or $pf.Item.Length -gt 1MB -or !$hf.Exists -or $hf.IsDirectory -or $hf.Item.Length -ne 64){throw 'Journal is missing or malformed'}
    $seal=[IO.File]::ReadAllText($hf.Path)
    if(!(IsHash $seal) -or (Hash $pf.Path) -cne $seal){throw 'Journal checksum mismatch'}
    $j=[IO.File]::ReadAllText($pf.Path)|ConvertFrom-Json
    if($j.schema -ne 1 -or $j.stage -notin @('9.5','9.8','9.8A') -or $j.id -cne $id -or $j.sequence -lt 1 -or ![IO.Path]::IsPathRooted($j.mods) -or ![IO.Path]::IsPathRooted($j.launcher)){throw 'Journal header invalid'}
    $inv=Get-Inventory -Legacy:($j.stage -ne '9.8A');$seen=@{};$parents=@()
    $entries=@($j.entries)
    $maxEntries=if($j.stage -in @('9.8','9.8A')){128}else{10}
    if($entries.Count -lt 1 -or $entries.Count -gt $maxEntries){throw 'Journal entry count invalid'}
    for($i=0;$i -lt $entries.Count;$i++){
        $e=$entries[$i]
        if($e.index -ne $i -or $e.target -isnot [string] -or $seen.ContainsKey($e.target) -or ($null -ne $e.oldHash -and !(IsHash $e.oldHash))){throw 'Invalid journal entry'}
        if(IsDisableEntry $e){
            if($j.stage -notin @('9.8','9.8A') -or !(IsMenuTarget $e.target) -or !(IsHash $e.oldHash) -or $null -ne $e.newHash){throw 'Invalid menu disable entry'}
            if((Hash (Blob $Dir $i 'old')) -cne $e.oldHash){throw 'Menu backup checksum mismatch'}
        }else{
            if($j.stage -in @('9.8','9.8A') -and ($null -eq $e.PSObject.Properties['action'] -or $e.action -notin @('Create','BackupThenReplace') -or ($e.action -eq 'Create' -and $null -ne $e.oldHash) -or ($e.action -eq 'BackupThenReplace' -and $null -eq $e.oldHash))){throw 'Invalid action'}
            if(!(IsHash $e.newHash) -or $e.newHash -ceq $e.oldHash){throw 'Invalid journal hash'}
            if($e.target -cne 'LeonidaNativeMap.asi'){
                if(!$inv.ContainsKey($e.target) -or $inv[$e.target].target -cne $e.target -or $inv[$e.target].sha256 -cne $e.newHash){throw 'Journal target/hash not in inventory'}
                if($inv[$e.target].policy -in @('PreserveExisting','CreateOnlyIfBundledHook') -and $null -ne $e.oldHash -and !($j.stage -in @('9.8','9.8A') -and $e.target -ceq 'ViceHook.dll' -and $j.dependency -eq 'PlanReplaceBundled')){throw 'Journal attempts to replace protected dependency/configuration'}
            }
            if((Hash (Blob $Dir $i 'new')) -cne $e.newHash -or ($e.oldHash -and (Hash (Blob $Dir $i 'old')) -cne $e.oldHash)){throw 'Journal payload/backup checksum mismatch'}
        }
        $seen[$e.target]=$true;$parents+=@(Get-TargetParents $e.target)
    }
    if($j.stage -in @('9.8','9.8A')){
        if(!$j.PSObject.Properties['plugins']){throw 'Missing original plugin inventory'}
        $pluginSeen=@{}
        foreach($plugin in @($j.plugins)){
            if($null -eq $plugin -or $plugin.path -isnot [string] -or ![IO.Path]::IsPathRooted($plugin.path) -or !(IsHash $plugin.sha256) -or $pluginSeen.ContainsKey($plugin.path)){throw 'Invalid original plugin inventory'}
            $pluginSeen[$plugin.path]=$plugin.sha256
        }
        foreach($e in $entries){if(IsDisableEntry $e){
            $original=Dest $j.mods $e.target
            if(!$pluginSeen.ContainsKey($original) -or $pluginSeen[$original] -cne $e.oldHash){throw 'Menu not in original plugin inventory'}
        }}
    }
    $dirs=@($j.dirs)
    if($dirs.Count -gt 20){throw 'Invalid directory list'}
    $unique=@()
    foreach($d in $dirs){if($null -eq $d -or $d -isnot [string] -or $d -cnotin $parents -or $d -cin $unique){throw 'Journal directory outside allowed parents'};$unique+=$d}
    $null=HasMarker $Dir 'committed' $id;$null=HasMarker $Dir 'rollback-started' $id;$null=HasMarker $Dir 'rolledback' $id
    $j
}
function Get-TxStates([string]$Root){
    $states=@()
    foreach($d in @(Get-ChildItem -LiteralPath $Root -Directory -Force -ErrorAction Stop)){
        if($d.Name -cnotmatch '^[0-9a-f]{32}$'){continue}
        $null=Safe $d.FullName
        if(!(HasMarker $d.FullName 'prepared' $d.Name)){continue} # No game writes possible before this marker.
        $j=Read-Journal $d.FullName
        $rolled=HasMarker $d.FullName 'rolledback' $d.Name
        $commit=HasMarker $d.FullName 'committed' $d.Name
        $undo=HasMarker $d.FullName 'rollback-started' $d.Name
        $states+=[pscustomobject]@{Id=$d.Name;Dir=$d.FullName;Journal=$j;Pending=(!$rolled -and (!$commit -or $undo));Committed=($commit -and !$undo -and !$rolled);RolledBack=$rolled}
    }
    $states
}
function Assert-RecoveryContext($Journal,[string]$Root,[string]$LauncherPath,[string]$ModsFolder){
    Guard-Game
    # Caller must explicitly identify the recorded game. Never search by an arbitrary journal path.
    if(!$LauncherPath -or !$ModsFolder){throw 'Recovery requires explicit -LauncherPath and -ModsFolder'}
    $d=& $script:Planner {param($p) Get-LeonidaLaunchers -LauncherPath $p} $LauncherPath
    if($d.Launchers.Count -ne 1 -or $d.Launchers[0].Executable -ine $Journal.launcher){throw 'Recovery launcher differs from journal'}
    $target=Safe $ModsFolder
    if($target.Path -ine $Journal.mods){throw 'Recovery mods folder differs from journal'}
    $loader=$d.Launchers[0]
    $set=& $script:Planner {param($l,$m) Get-ModCandidates $l $m} $loader $target.Path
    $match=@($set.Candidates|Where-Object {$_.Path -ieq $target.Path})
    if($match.Count -ne 1 -or ($match[0].Sources.Count -eq 1 -and $match[0].Sources[0] -eq 'ExplicitModsFolder')){throw 'Recorded mods location no longer recognised; review manually'}
    Assert-ExternalRoot $Root $loader $set.Candidates
    # Do not restore menus or remove/replace a hook under new or changed plugins. For v1.0.2
    # pre-existing unchanged plugins are allowed; old journals retain strict behavior.
    if(@($Journal.entries|Where-Object {$_.target -ceq 'ViceHook.dll' -or (IsDisableEntry $_)}).Count){
        $baseline=@{}
        if($Journal.stage -in @('9.8','9.8A')){foreach($plugin in @($Journal.plugins)){$baseline[$plugin.path]=$plugin.sha256}}
        $locations=@($set.Candidates|Where-Object {$_.Exists}|ForEach-Object {[pscustomobject]@{Path=$_.Path;Probe=$false}})
        $probe=@($loader.Directory)
        if([IO.Path]::GetFileName($loader.Directory) -ieq 'bin'){$probe+=Split-Path -Parent $loader.Directory}
        $locations+=@($probe|ForEach-Object {[pscustomobject]@{Path=$_;Probe=$true}})
        foreach($loc in $locations){
            foreach($f in @(Get-ChildItem -LiteralPath $loc.Path -File -Force)){
                if($f.Name -notmatch '\.(dll|asi)$' -or ($loc.Probe -and $f.Name -notmatch '\.asi$')){continue}
                if($loc.Path -ieq $Journal.mods -and $f.Name -in @('ViceHook.dll','LeonidaNativeMap.asi')){continue}
                if(!$baseline.ContainsKey($f.FullName) -or (Hash $f.FullName) -cne $baseline[$f.FullName]){throw 'New or changed plugin present; cannot safely restore menus or restore/remove the hook automatically'}
            }
        }
    }
}
function TempFile([string]$Target,[string]$Id,[int]$Index,[string]$Kind){Join-Path (Split-Path -Parent $Target) ('.leonida-'+$Id+'-'+$Index+'-'+$Kind+'.tmp')}
function Clean-Temp([string]$Path){
    # The random, journal-owned path is reserved only after a durable intent.
    $f=Safe $Path
    if($f.Exists){if($f.IsDirectory){throw 'Transaction temp path is a directory'};[IO.File]::Delete($f.Path)}
}
function Publish-File([string]$Source,[string]$Target,[string]$Old,[string]$New,[string]$Tmp){
    Guard-Game
    $expected=if($Old){$Old}else{$null}
    if((Hash $Target) -cne $expected){throw "Destination changed since confirmation: $Target"}
    Copy-Durable $Source $Tmp $New
    Guard-Game
    if((Hash $Target) -cne $expected){throw "Destination changed before publish: $Target"}
    if($expected){[IO.File]::Replace($Tmp,$Target,[NullString]::Value)}
    else{[IO.File]::Move($Tmp,$Target)}
    if((Hash $Target) -cne $New){throw "Post-write verification failed: $Target"}
}
# Private no-op checkpoint used by disposable tests to simulate faults; no CLI injection switch.
function Checkpoint([string]$Name,[int]$Index){}
function Undo-Journal([string]$Dir,$j,[string]$Root,[string]$LauncherPath,[string]$ModsFolder){
    Assert-RecoveryContext $j $Root $LauncherPath $ModsFolder
    $id=$j.id;$entries=@($j.entries);$dirs=@($j.dirs)
    # Before any rollback mutation, check every intended file/backup; never overwrite later edits.
    foreach($e in $entries){
        if(!(HasMarker $Dir ("file-"+$e.index+'.intent') $id)){continue}
        if(IsDisableEntry $e){$null=Get-MenuState $j.mods $e;continue}
        $dest=Dest $j.mods $e.target
        $actual=Hash $dest
        if($actual -cne $e.oldHash -and $actual -cne $e.newHash){throw "Rollback conflict (file changed): $dest"}
        if($e.oldHash -and (Hash (Blob $Dir $e.index 'old')) -cne $e.oldHash){throw "Backup corrupt: $dest"}
    }
    Marker $Dir 'rollback-started' $id
    for($i=$entries.Count-1;$i -ge 0;$i--){
        $e=$entries[$i]
        if(!(HasMarker $Dir ("file-"+$i+'.intent') $id)){continue}
        Guard-Game
        if(IsDisableEntry $e){Move-Menu $j.mods $e -Restore;Checkpoint 'AfterUndoFile' $i;continue}
        $dest=Dest $j.mods $e.target;$actual=Hash $dest
        if($actual -cne $e.oldHash -and $actual -cne $e.newHash){throw "Rollback conflict: $dest"}
        $applyTemp=TempFile $dest $id $i 'apply';$undoTemp=TempFile $dest $id $i 'undo'
        Clean-Temp $applyTemp;Clean-Temp $undoTemp
        if($actual -ceq $e.newHash){
            if($e.oldHash){Publish-File (Blob $Dir $i 'old') $dest $e.newHash $e.oldHash $undoTemp}
            else{Guard-Game;if((Hash $dest) -cne $e.newHash){throw 'Rollback destination changed'};[IO.File]::Delete($dest)}
        }
        if((Hash $dest) -cne $e.oldHash){throw "Rollback hash verification failed: $dest"}
        Checkpoint 'AfterUndoFile' $i
    }
    for($i=$dirs.Count-1;$i -ge 0;$i--){
        if(!(HasMarker $Dir ("dir-"+$i+'.intent') $id)){continue}
        Guard-Game
        $f=Safe (DirDest $j.mods $dirs[$i])
        if($f.Exists){
            if(!$f.IsDirectory){throw 'Rollback directory replaced by a file'}
            if(@(Get-ChildItem -LiteralPath $f.Path -Force -ErrorAction Stop).Count -eq 0){[IO.Directory]::Delete($f.Path,$false)}
        }
    }
    Marker $Dir 'rolledback' $id
}
function Invoke-LeonidaInstallTransaction {
    [CmdletBinding()]
    param([Parameter(Mandatory=$true)][string]$LauncherPath,[Parameter(Mandatory=$true)][string]$ModsFolder,[Parameter(Mandatory=$true)][string]$PayloadFolder,[Parameter(Mandatory=$true)][string]$PlanKey,[switch]$Confirmed,[switch]$ApproveAssetUpdates,[switch]$ApproveCompatibility,[switch]$OnlineLookup,[string]$OnlineVersionHint)
    $ErrorActionPreference='Stop';$lock=$null;$dir=$null;$j=$null;$id=$null;$prepared=$false
    try{
        if(!$Confirmed){throw 'Explicit user confirmation required'}
        $p=Get-LeonidaTransactionPreview -LauncherPath $LauncherPath -ModsFolder $ModsFolder -PayloadFolder $PayloadFolder -OnlineLookup:$OnlineLookup -OnlineVersionHint $OnlineVersionHint
        if(!$p.CanApply -or $p.PlanKey -cne $PlanKey){throw ('Plan changed or not ready: '+$p.Reason)}
        if($p.RequiresAssetApproval -and !$ApproveAssetUpdates){throw 'Modified map assets require separate approval'}
        if($p.RequiresCompatibilityApproval -and !$ApproveCompatibility){throw 'Existing plugins, hook replacement or menu disable require separate compatibility approval'}
        $root=Get-TxRoot
        Assert-ExternalRoot $root $p.Base.Launcher $p.Base.ModsCandidates
        $lock=Open-TxLock $root
        $states=@(Get-TxStates $root)
        if(@($states|Where-Object {$_.Pending}).Count){throw 'An interrupted transaction needs recovery first'}
        # Replan under installer lock before creating the journal and touching the game.
        $p=Get-LeonidaTransactionPreview -LauncherPath $LauncherPath -ModsFolder $ModsFolder -PayloadFolder $PayloadFolder -OnlineLookup:$OnlineLookup -OnlineVersionHint $OnlineVersionHint
        if(!$p.CanApply -or $p.PlanKey -cne $PlanKey){throw 'Plan changed while acquiring installer lock'}
        $mods=$p.Base.SelectedMods.Path
        $mut=@($p.Entries|Where-Object {$_.Action -in @('Create','BackupThenReplace','DisableMenu')}|Sort-Object @{Expression={if($_.Action -eq 'DisableMenu'){0}elseif($_.Target -ceq 'LeonidaNativeMap.asi'){3}elseif($_.Target -ceq 'ViceHook.dll'){2}else{1}}},Target)
        if(!$mut.Count){return [pscustomobject]@{Status='AlreadyCurrent';TransactionId=$null;Reason='No target writes necessary';Storage=$root;RuntimeCompatibility='NotVerified'}}
        if($mut.Count -gt 128){throw 'Too many mutations for one transaction'}
        Check-Space $root $mods $mut
        $dirs=@(Get-MissingDirs $mods $mut)
        $id=[guid]::NewGuid().ToString('N');$dir=Join-Path $root $id
        $null=[IO.Directory]::CreateDirectory($dir)
        $seq=1;if($states.Count){$seq=1+[long](($states|ForEach-Object {$_.Journal.sequence}|Measure-Object -Maximum).Maximum)}
        $entries=@()
        for($i=0;$i -lt $mut.Count;$i++){
            $e=$mut[$i];$dest=Dest $mods $e.Target
            if((Hash $dest) -cne $e.OldHash){throw 'Destination changed during backup'}
            if($e.OldHash){Copy-Durable $dest (Blob $dir $i 'old') $e.OldHash}
            if($e.Action -ne 'DisableMenu'){Copy-Durable $e.Source (Blob $dir $i 'new') $e.NewHash}
            $entries+=[ordered]@{index=$i;target=$e.Target;action=$e.Action;oldHash=$e.OldHash;newHash=$e.NewHash}
        }
        $plan=[ordered]@{schema=1;stage='9.8A';id=$id;sequence=$seq;createdUtc=[DateTime]::UtcNow.ToString('o');launcher=$p.Base.Launcher.Executable;mods=$mods;entries=$entries;dirs=$dirs;dependency=$p.Base.Dependency.Decision;plugins=@($p.Base.Dependency.ExistingPlugins|ForEach-Object {[ordered]@{path=$_.Path;sha256=$_.Sha256}})}
        Write-Record (Join-Path $dir 'plan.json') ($plan|ConvertTo-Json -Depth 8)
        Write-Record (Join-Path $dir 'plan.sha256') (Hash (Join-Path $dir 'plan.json'))
        # Only after all backups and staged payloads have been durably verified.
        Marker $dir 'prepared' $id;$prepared=$true;$j=Read-Journal $dir
        Checkpoint 'Prepared' -1
        $fresh=Get-LeonidaTransactionPreview -LauncherPath $LauncherPath -ModsFolder $ModsFolder -PayloadFolder $PayloadFolder -OnlineLookup:$OnlineLookup -OnlineVersionHint $OnlineVersionHint
        if(!$fresh.CanApply -or $fresh.PlanKey -cne $PlanKey){throw 'Plan changed after staging; no install'}
        for($i=0;$i -lt $dirs.Count;$i++){
            Guard-Game;$path=DirDest $mods $dirs[$i];$f=Safe $path
            if($f.Exists){throw "Planned missing directory appeared: $path"}
            Marker $dir ("dir-"+$i+'.intent') $id
            $null=[IO.Directory]::CreateDirectory($path)
            Checkpoint 'AfterDirectory' $i
        }
        for($i=0;$i -lt $entries.Count;$i++){
            Guard-Game;$e=$j.entries[$i];$dest=Dest $mods $e.target;$tmp=TempFile $dest $id $i 'apply'
            if((Hash $dest) -cne $e.oldHash -or (Safe $tmp).Exists){throw 'Destination or reserved temporary path changed'}
            if((IsDisableEntry $e) -and (Get-MenuState $mods $e) -ne 'Active'){throw 'Menu changed before disable'}
            Marker $dir ("file-"+$i+'.intent') $id
            Checkpoint 'AfterIntent' $i
            if(IsDisableEntry $e){Move-Menu $mods $e}else{Publish-File (Blob $dir $i 'new') $dest $e.oldHash $e.newHash $tmp}
            Checkpoint 'AfterFile' $i
        }
        foreach($e in $j.entries){if(IsDisableEntry $e){if((Get-MenuState $mods $e) -ne 'Disabled'){throw 'Final menu verification failed'}}elseif((Hash (Dest $mods $e.target)) -cne $e.newHash){throw 'Final verification failed'}}
        foreach($plugin in $p.Base.Dependency.ExistingPlugins){
            if($plugin.Path -in @($p.Base.Dependency.MenuDisable|ForEach-Object {$_.Path})){continue}
            if((Hash $plugin.Path) -cne $plugin.Sha256){throw 'Preserved plugin changed during install'}
        }
        foreach($e in @($p.Entries|Where-Object {$_.Action -in @('KeepSame','PreserveExisting')})){
            if((Hash (Dest $mods $e.Target)) -cne $e.OldHash){throw 'Preserved/unchanged file was changed externally during install'}
        }
        if($null -ne $p.Base.Dependency.Existing -and $p.Base.Dependency.Decision -ne 'PlanReplaceBundled'){
            if((Hash (Dest $mods 'ViceHook.dll')) -cne $p.Base.Dependency.Existing.Sha256){throw 'Preserved ViceHook changed during install'}
        }
        Guard-Game
        Marker $dir 'committed' $id
        [pscustomobject]@{Status='InstalledVerifiedByHash';TransactionId=$id;Reason='File hashes verified; runtime not verified';Storage=$dir;RuntimeCompatibility='NotVerified'}
    }catch{
        $reason=$_.Exception.Message
        if($prepared){
            try{
                if(HasMarker $dir 'committed' $id){return [pscustomobject]@{Status='InstalledVerifiedByHash';TransactionId=$id;Reason='Commit recorded; runtime not verified';Storage=$dir;RuntimeCompatibility='NotVerified'}}
                $j=Read-Journal $dir
                Undo-Journal $dir $j $root $LauncherPath $ModsFolder
                return [pscustomobject]@{Status='RolledBack';TransactionId=$id;Reason=$reason;Storage=$dir;RuntimeCompatibility='NotVerified'}
            }catch{return [pscustomobject]@{Status='RecoveryRequired';TransactionId=$id;Reason=($reason+' | '+$_.Exception.Message);Storage=$dir;RuntimeCompatibility='NotVerified'}}
        }
        [pscustomobject]@{Status='BlockedNoGameWrites';TransactionId=$id;Reason=$reason;Storage=$dir;RuntimeCompatibility='NotVerified'}
    }finally{if($lock){$lock.Dispose()}}
}
function Invoke-LeonidaTransactionRecovery {
    [CmdletBinding()]
    param([Parameter(Mandatory=$true)][ValidatePattern('^[0-9a-f]{32}$')][string]$TransactionId,[Parameter(Mandatory=$true)][string]$LauncherPath,[Parameter(Mandatory=$true)][string]$ModsFolder,[ValidateSet('Recover','Rollback')][string]$Mode='Recover',[switch]$Confirmed)
    $ErrorActionPreference='Stop';$lock=$null;$dir=$null
    try{
        if(!$Confirmed){throw 'Explicit recovery confirmation required'}
        $root=Get-TxRoot;$dir=Join-Path $root $TransactionId
        $j=Read-Journal $dir
        Assert-RecoveryContext $j $root $LauncherPath $ModsFolder
        $lock=Open-TxLock $root
        $states=@(Get-TxStates $root)
        $s=@($states|Where-Object {$_.Id -ceq $TransactionId})[0]
        if($s.RolledBack){return [pscustomobject]@{Status='AlreadyRolledBack';TransactionId=$TransactionId;Reason='No writes';Storage=$dir;RuntimeCompatibility='NotVerified'}}
        if(@($states|Where-Object {$_.Pending -and $_.Id -ne $TransactionId}).Count){throw 'Another transaction requires recovery first'}
        if($Mode -eq 'Recover' -and !$s.Pending){throw 'Recover is only for interrupted transactions; use Rollback for a committed install'}
        if($Mode -eq 'Rollback' -and !$s.Committed){throw 'Rollback requires a committed transaction; use Recover for an interrupted transaction'}
        if(@($states|Where-Object {$_.Journal.mods -ieq $j.mods -and $_.Journal.sequence -gt $j.sequence -and !$_.RolledBack}).Count){throw 'A newer active transaction exists for this target'}
        $j=Read-Journal $dir
        Undo-Journal $dir $j $root $LauncherPath $ModsFolder
        [pscustomobject]@{Status='RolledBack';TransactionId=$TransactionId;Reason='Original hashes restored; only empty transaction-created directories removed';Storage=$dir;RuntimeCompatibility='NotVerified'}
    }catch{[pscustomobject]@{Status='RecoveryBlockedOrIncomplete';TransactionId=$TransactionId;Reason=$_.Exception.Message;Storage=$dir;RuntimeCompatibility='NotVerified'}}
    finally{if($lock){$lock.Dispose()}}
}
function Get-LeonidaTransactionSummaries {
    [CmdletBinding()]param()
    $ErrorActionPreference='Stop'
    $root=Get-TxRoot;$fact=Safe $root
    if(!$fact.Exists){return}
    if(!$fact.IsDirectory){throw 'Transaction storage invalid'}
    foreach($d in @(Get-ChildItem -LiteralPath $root -Directory -Force)){
        if($d.Name -cnotmatch '^[0-9a-f]{32}$'){continue}
        try{
            $null=Safe $d.FullName
            if(!(HasMarker $d.FullName 'prepared' $d.Name)){
                [pscustomobject]@{Id=$d.Name;State='UnpreparedNoGameWrites';Launcher=$null;Mods=$null;Storage=$d.FullName;Reason='Staging interrupted before game writes'}
                continue
            }
            $j=Read-Journal $d.FullName
            $state=if(HasMarker $d.FullName 'rolledback' $d.Name){'RolledBack'}elseif((HasMarker $d.FullName 'committed' $d.Name) -and !(HasMarker $d.FullName 'rollback-started' $d.Name)){'Committed'}else{'RecoveryRequiredOrActive'}
            [pscustomobject]@{Id=$d.Name;State=$state;Launcher=$j.launcher;Mods=$j.mods;Storage=$d.FullName;Reason=$null}
        }catch{[pscustomobject]@{Id=$d.Name;State='ReviewUnreadableJournal';Launcher=$null;Mods=$null;Storage=$d.FullName;Reason=$_.Exception.Message}}
    }
}
Export-ModuleMember -Function Get-LeonidaTransactionPreview,Invoke-LeonidaInstallTransaction,Invoke-LeonidaTransactionRecovery,Get-LeonidaTransactionSummaries
