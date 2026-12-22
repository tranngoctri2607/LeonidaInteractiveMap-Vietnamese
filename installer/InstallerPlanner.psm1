# Module 9.4 – automatic discovery and read-only install preview (PS 5.1 syntax).
Set-StrictMode -Version Latest
$script:Root=Split-Path -Parent $PSScriptRoot
$script:InventoryHash='c3dc6a4a9f2babdab6ac07ea58d4c802af1e1abea758e42c897eb8df0eb9ad1a'
Import-Module (Join-Path $PSScriptRoot 'DependencyManager.psm1') -Force

function Get-LocalPath([string]$Path) {
    if ([string]::IsNullOrWhiteSpace($Path)) {throw 'Empty path'}
    if ($Path -match '^\\\\|^//') {throw 'UNC/device paths are not accepted'}
    if (![IO.Path]::IsPathRooted($Path)) { $Path=Join-Path (Get-Location).ProviderPath $Path }
    $full=[IO.Path]::GetFullPath($Path)
    if ($full -match '^\\\\|^//') {throw 'UNC/device paths are not accepted'}
    if ([Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT) {
        if ($full -notmatch '^[a-zA-Z]:\\' -or $full.Substring(3).Contains(':')) {throw 'Invalid local Windows path'}
        $drive=New-Object IO.DriveInfo -ArgumentList ([IO.Path]::GetPathRoot($full))
        if ($drive.DriveType -ne [IO.DriveType]::Fixed -and $drive.DriveType -ne [IO.DriveType]::Removable) {throw 'Non-local drive'}
    }
    if ($full -ne [IO.Path]::GetPathRoot($full)) { $full=$full.TrimEnd([IO.Path]::DirectorySeparatorChar,[IO.Path]::AltDirectorySeparatorChar) }
    $full
}
function Get-SafePathFact([string]$Path) {
    $full=Get-LocalPath $Path
    $chain=New-Object 'System.Collections.Generic.List[string]'; $cur=$full
    while($cur){$chain.Add($cur);$parent=[IO.Path]::GetDirectoryName($cur);if(!$parent -or $parent -eq $cur){break};$cur=$parent}
    $chain.Reverse(); $last=$null
    foreach($part in $chain){
        try {$item=Get-Item -LiteralPath $part -Force -ErrorAction Stop}
        catch [System.Management.Automation.ItemNotFoundException] {return [pscustomobject]@{Path=$full;Exists=$false;IsDirectory=$false;Item=$null}}
        if($item.Attributes -band [IO.FileAttributes]::ReparsePoint){throw "Linked/reparse path rejected: $part"}
        if($part -ne $full -and !$item.PSIsContainer){throw "File is a path ancestor: $part"}
        $last=$item
    }
    [pscustomobject]@{Path=$full;Exists=$true;IsDirectory=$last.PSIsContainer;Item=$last}
}
function Get-RunningGameNames {
    @(Get-Process -ErrorAction Stop | Where-Object { $_.ProcessName -match '^(vodka|larp|victory|darner|game_.*_master)(\.exe)?$' } | Select-Object -ExpandProperty ProcessName -Unique)
}
function Get-DefaultSearchRoots {
    $roots=@()
    if($env:LOCALAPPDATA){$roots+=Join-Path $env:LOCALAPPDATA 'VODKA';$roots+=Join-Path $env:LOCALAPPDATA 'larp'}
    if([Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT){
        foreach($drive in [IO.DriveInfo]::GetDrives()){
            try {if(!$drive.IsReady -or $drive.DriveType -ne [IO.DriveType]::Fixed){continue};foreach($name in @('Game','Games','GTA VI','GTA 6','VODKA','LARP','SteamLibrary')){$roots+=Join-Path $drive.RootDirectory.FullName $name};foreach($exe in @('vodka.exe','larp.exe')){if([IO.File]::Exists((Join-Path $drive.RootDirectory.FullName $exe))){$roots+=$drive.RootDirectory.FullName}}}catch{continue}
        }
        if($env:ProgramFiles){$roots+=Join-Path $env:ProgramFiles 'VODKA';$roots+=Join-Path $env:ProgramFiles 'larp'}
    }
    @($roots | Where-Object {Test-Path -LiteralPath $_ -PathType Container} | Select-Object -Unique)
}
function Get-LauncherAt([string]$Dir) {
    $found=@()
    foreach($name in @('vodka.exe','larp.exe')){
        $f=Get-SafePathFact (Join-Path $Dir $name)
        if($f.Exists -and !$f.IsDirectory){$found+=[pscustomobject]@{Type=$(if($name -eq 'vodka.exe'){'VODKA'}else{'LARP'});Executable=$f.Path;Directory=$Dir;Recognition='FilenameOnly'}}
    }
    $found
}
function Get-LeonidaLaunchers {
    [CmdletBinding()]
    param([string]$LauncherPath,[string[]]$SearchRoot=@(),[ValidateRange(0,5)][int]$Depth=3,[ValidateRange(1,5000)][int]$MaxDirectories=2500)
    $found=@();$warnings=@();$truncated=$false;$visited=0
    if($LauncherPath){
        try {
            $p=Get-SafePathFact $LauncherPath
            if(!$p.Exists){throw 'Launcher path does not exist'}
            if($p.IsDirectory){$found+=@(Get-LauncherAt $p.Path);$bin=Get-SafePathFact (Join-Path $p.Path 'bin');if($bin.Exists -and $bin.IsDirectory){$found+=@(Get-LauncherAt $bin.Path)}}
            else {if([IO.Path]::GetFileName($p.Path) -notin @('vodka.exe','larp.exe')){throw 'Expected vodka.exe or larp.exe'};$dir=Split-Path -Parent $p.Path;$found+=@(Get-LauncherAt $dir | Where-Object {$_.Executable -eq $p.Path})}
        } catch {$warnings+= $_.Exception.Message}
        return [pscustomobject]@{Launchers=@($found);Warnings=@($warnings);Truncated=$false;DirectoriesVisited=0;Explicit=$true}
    }
    $roots=@($SearchRoot);if(!$roots.Count){$roots=@(Get-DefaultSearchRoots)}
    $queue=New-Object 'System.Collections.Generic.Queue[object]';$seen=@{}
    foreach($r in $roots){try{$f=Get-SafePathFact $r;if($f.Exists -and $f.IsDirectory){$queue.Enqueue([pscustomobject]@{Path=$f.Path;Level=0})}else{$warnings+="Search root not found: $r"}}catch{$warnings+=$_.Exception.Message;$truncated=$true}}
    while($queue.Count){
        if($visited -ge $MaxDirectories){$truncated=$true;break}
        $node=$queue.Dequeue();if($seen.ContainsKey($node.Path)){continue};$seen[$node.Path]=$true;$visited++
        try {
            $here=@(Get-LauncherAt $node.Path);$found+=$here
            if($here.Count -and $node.Level -lt $Depth){$bin=Get-SafePathFact (Join-Path $node.Path 'bin');if($bin.Exists -and $bin.IsDirectory){$found+=@(Get-LauncherAt $bin.Path)}}
            if($node.Level -lt $Depth -and @($found | Where-Object {$_.Directory -eq $node.Path}).Count -eq 0){
                foreach($child in @(Get-ChildItem -LiteralPath $node.Path -Directory -Force -ErrorAction Stop)){
                    if($child.Attributes -band [IO.FileAttributes]::ReparsePoint){continue}
                    if($child.Name -match '^(mods|backups?|\.git|node_modules|Windows|ProgramData|System Volume Information|\$Recycle\.Bin)$'){continue}
                    $queue.Enqueue([pscustomobject]@{Path=$child.FullName;Level=$node.Level+1})
                    if($queue.Count -gt $MaxDirectories){$truncated=$true;break}
                }
            }
        } catch {$warnings+=('Could not inspect '+$node.Path+': '+$_.Exception.Message);$truncated=$true}
        if($queue.Count -gt $MaxDirectories){break}
    }
    # A bin launcher can coexist with an adjacent launcher. Never silently pick one.
    [pscustomobject]@{Launchers=@($found | Sort-Object Executable -Unique);Warnings=@($warnings);Truncated=$truncated;DirectoriesVisited=$visited;Explicit=$false}
}
function Get-VodkaExtraMods {
    if(!$env:APPDATA){return $null}
    $p=Get-SafePathFact (Join-Path $env:APPDATA 'app.skuza.vodka/launcher-config.json')
    if(!$p.Exists){return $null}
    if($p.IsDirectory -or $p.Item.Length -gt 1MB){throw 'Invalid VODKA launcher-config.json'}
    $config=[IO.File]::ReadAllText($p.Path)|ConvertFrom-Json -ErrorAction Stop
    if($null -eq $config -or !$config.PSObject.Properties['paths']){return $null}
    $paths=$config.paths;if($null -eq $paths -or !$paths.PSObject.Properties['modsDir']){return $null}
    if($null -eq $paths.modsDir -or $paths.modsDir -eq ''){return $null}
    if($paths.modsDir -isnot [string] -or ![IO.Path]::IsPathRooted($paths.modsDir)){throw 'VODKA modsDir must be an absolute local path'}
    $paths.modsDir
}
function Get-ModCandidates($Launcher,[string]$ModsFolder){
    $candidates=@();$warnings=@();$seen=@{};$spec=@()
    $beside=Join-Path $Launcher.Directory 'mods'; $spec+= [pscustomobject]@{Path=$beside;Source='BesideLauncher';Standard=$true}
    $parent=Split-Path -Parent $Launcher.Directory
    if([IO.Path]::GetFileName($Launcher.Directory) -ieq 'bin' -and $parent){$spec+=[pscustomobject]@{Path=(Join-Path $parent 'mods');Source='AboveBin';Standard=$true}}
    if($env:LARP_MODS_DIR){if(![IO.Path]::IsPathRooted($env:LARP_MODS_DIR)){throw 'LARP_MODS_DIR must be absolute'};$spec+=[pscustomobject]@{Path=$env:LARP_MODS_DIR;Source='LARP_MODS_DIR';Standard=$false}}
    if($Launcher.Type -eq 'VODKA'){$extra=Get-VodkaExtraMods;if($extra){$spec+=[pscustomobject]@{Path=$extra;Source='VODKALauncherConfig';Standard=$false}}}
    if($env:LOCALAPPDATA){$local=Join-Path $env:LOCALAPPDATA ($Launcher.Type+'/mods');if(Test-Path -LiteralPath $local){$spec+=[pscustomobject]@{Path=$local;Source='LocalAppData';Standard=$false}}}
    if($ModsFolder){$spec+=[pscustomobject]@{Path=$ModsFolder;Source='ExplicitModsFolder';Standard=$false}}
    foreach($s in $spec){
        $p=Get-SafePathFact $s.Path
        if($seen.ContainsKey($p.Path)){$seen[$p.Path].Sources+= $s.Source;continue}
        if($p.Exists -and !$p.IsDirectory){throw "Mods path is not a directory: $($p.Path)"}
        $hook=$false;$menuIni=$false;$native=$false;$disabled=$false
        if($p.Exists){
            $hook=(Get-SafePathFact (Join-Path $p.Path 'ViceHook.dll')).Exists
            $menuIni=(Get-SafePathFact (Join-Path $p.Path 'ViceMenu.ini')).Exists
            $native=(Get-SafePathFact (Join-Path $p.Path 'LeonidaNativeMap.asi')).Exists
            foreach($name in @('ViceHook.dll.off','ViceHook.dll.disabled','LeonidaNativeMap.asi.off','LeonidaNativeMap.asi.disabled')){if((Get-SafePathFact (Join-Path $p.Path $name)).Exists){$disabled=$true}}
        }
        $row=[pscustomobject]@{Path=$p.Path;Sources=@($s.Source);Exists=$p.Exists;Standard=$s.Standard;HasHook=$hook;HasViceMenuIni=$menuIni;HasNativeMap=$native;HasDisabled=$disabled}
        if(!$p.Exists -and !$s.Standard){$warnings+="Configured/manual mods folder does not exist: $($p.Path)"}
        $seen[$p.Path]=$row;$candidates+=$row
    }
    [pscustomobject]@{Candidates=$candidates;Warnings=$warnings}
}
function Get-AssetPlan([string]$ModsPath,$Dep) {
    $manifestPath=Join-Path $PSScriptRoot 'install-plan-manifest.json'
    if((Get-FileHash -LiteralPath $manifestPath -Algorithm SHA256 -ErrorAction Stop).Hash.ToLowerInvariant() -ne $script:InventoryHash){throw 'Install inventory checksum mismatch'}
    $m=[IO.File]::ReadAllText($manifestPath)|ConvertFrom-Json -ErrorAction Stop
    if($m.schema -ne 1 -or $m.stage -ne '9.4' -or $m.write_enabled -ne $false){throw 'Invalid preview manifest'}
    $out=@();$conflicts=@();$asiPath=Join-Path $ModsPath $m.native_binary.target
    $asi=Get-SafePathFact $asiPath
    if($asi.Exists -and $asi.IsDirectory){throw 'Native ASI destination is a directory'}
    foreach($suffix in @('.off','.disabled')){if((Get-SafePathFact ($asiPath+$suffix)).Exists){throw 'Native Map is disabled; do not re-enable it'}}
    $out+=[pscustomobject]@{Target=$m.native_binary.target;Destination=$asi.Path;Action='AwaitWindowsBuild';ExistingHash=$(if($asi.Exists){(Get-FileHash -LiteralPath $asi.Path -Algorithm SHA256).Hash.ToLowerInvariant()}else{$null});SourceHash=$null;Policy=$m.native_binary.policy}
    foreach($entry in $m.files){
        $src=Get-SafePathFact (Join-Path $script:Root $entry.source)
        if(!$src.Exists -or $src.IsDirectory -or $src.Item.Length -ne $entry.size -or (Get-FileHash -LiteralPath $src.Path -Algorithm SHA256).Hash.ToLowerInvariant() -ne $entry.sha256){throw "Payload checksum/size mismatch: $($entry.source)"}
        if($entry.policy -eq 'CreateOnlyIfBundledHook' -and !$Dep.ProposeBundledInstall){continue}
        $dest=Get-SafePathFact (Join-Path $ModsPath $entry.target)
        if($dest.Exists -and $dest.IsDirectory){throw "Destination is a directory: $($entry.target)"}
        $hash=$null;if($dest.Exists){$hash=(Get-FileHash -LiteralPath $dest.Path -Algorithm SHA256).Hash.ToLowerInvariant()}
        if(!$dest.Exists){$action='Create'}elseif($entry.policy -eq 'PreserveExisting'){$action='PreserveExisting'}elseif($hash -eq $entry.sha256){$action='KeepSame'}elseif($entry.target -ceq 'ViceHook.dll' -and $Dep.Decision -eq 'PlanReplaceBundled' -and $hash -ceq $Dep.Existing.Sha256){$action='BackupThenReplace'}elseif($entry.policy -eq 'CreateOnlyIfBundledHook'){$action='ReviewConflict';$conflicts+=$entry.target}else{$action='BackupThenReplace'}
        $out+=[pscustomobject]@{Target=$entry.target;Destination=$dest.Path;Action=$action;ExistingHash=$hash;SourceHash=$entry.sha256;Policy=$entry.policy}
    }
    foreach($menu in $Dep.MenuDisable){
        $active=Get-SafePathFact (Join-Path $ModsPath $menu.Name)
        $disabled=Get-SafePathFact ($active.Path+'.disabled')
        if(!$active.Exists -or $active.IsDirectory -or $active.Path -ine $menu.Path -or $disabled.Exists){throw 'Menu destination changed or disabled file exists'}
        if((Get-FileHash -LiteralPath $active.Path -Algorithm SHA256).Hash.ToLowerInvariant() -cne $menu.Sha256){throw 'Menu changed during inspection'}
        $out+=[pscustomobject]@{Target=$menu.Name;Destination=$active.Path;Action='DisableMenu';ExistingHash=$menu.Sha256;SourceHash=$null;Policy='ExplicitMenuApproval'}
    }
    [pscustomobject]@{Actions=$out;Conflicts=$conflicts}
}
function New-InstallResult($Status,$Reason,$Discovery,$Loader,$Candidates,$Target,$Dep,$Actions,$Warnings,$Running){
    [pscustomobject]@{Stage='9.4';Status=$Status;Reason=$Reason;ReadOnly=$true;WriteEnabled=$false;RequiresConfirmation=$true;PayloadReady=$false;RuntimeCompatibility='NotVerified';Discovery=$Discovery;Launcher=$Loader;ModsCandidates=@($Candidates);SelectedMods=$Target;Dependency=$Dep;Actions=@($Actions);Warnings=@($Warnings);RunningProcesses=@($Running);Protected=@('progress.json','LeonidaNativeMap.ini','existing calibration.json','ViceHook.ini','ViceMenu.ini','ViceMenu.asi unless explicitly approved for disable','scripts/','Standalone Map','other mods')}
}
function Get-LeonidaInstallerPlan {
    [CmdletBinding()]
    param([string]$LauncherPath,[string[]]$SearchRoot=@(),[string]$ModsFolder,[ValidateRange(0,5)][int]$Depth=3,[ValidateRange(1,5000)][int]$MaxDirectories=2500,[switch]$OnlineLookup,[string]$OnlineVersionHint)
    $ErrorActionPreference='Stop';$discovery=$null;$launcher=$null;$candidates=@();$target=$null;$dep=$null;$actions=@();$warnings=@();$running=@()
    try {
        $running=@(Get-RunningGameNames)
        if($running.Count){return New-InstallResult 'BlockGameRunning' 'Close game and loader before planning.' $discovery $launcher $candidates $target $dep $actions $warnings $running}
        $discovery=Get-LeonidaLaunchers -LauncherPath $LauncherPath -SearchRoot $SearchRoot -Depth $Depth -MaxDirectories $MaxDirectories
        $warnings+=@($discovery.Warnings)
        if($discovery.Truncated){return New-InstallResult 'NeedsExplicitLauncher' 'Search incomplete; select an executable explicitly.' $discovery $launcher $candidates $target $dep $actions $warnings $running}
        if($discovery.Launchers.Count -eq 0){return New-InstallResult 'NeedsLauncherPath' 'No VODKA/LARP launcher found in searched paths.' $discovery $launcher $candidates $target $dep $actions $warnings $running}
        if($discovery.Launchers.Count -gt 1){return New-InstallResult 'NeedsLauncherSelection' 'Multiple launcher candidates; select only one.' $discovery $launcher $candidates $target $dep $actions $warnings $running}
        $launcher=$discovery.Launchers[0]
        if($launcher.Type -eq 'LARP'){$warnings+='LARP variants differ; user must confirm that local DLL/ASI mods are enabled and supported. No proxy loader will be installed.'}
        $set=Get-ModCandidates $launcher $ModsFolder;$candidates=@($set.Candidates);$warnings+=@($set.Warnings)
        $configuredMissing=@($candidates | Where-Object {!$_.Exists -and !$_.Standard -and ($_.Sources -contains 'LARP_MODS_DIR' -or $_.Sources -contains 'VODKALauncherConfig')})
        if($configuredMissing.Count){return New-InstallResult 'ReviewConfiguredModsPath' 'Configured load directory is missing; resolve before planning.' $discovery $launcher $candidates $target $dep $actions $warnings $running}
        $hooks=@($candidates | Where-Object {$_.HasHook})
        if($hooks.Count -gt 1){return New-InstallResult 'BlockMultipleHookCandidates' 'ViceHook exists in multiple possible mods folders.' $discovery $launcher $candidates $target $dep $actions $warnings $running}
        if($ModsFolder){$path=Get-LocalPath $ModsFolder;$target=@($candidates | Where-Object {$_.Path -eq $path})[0]}
        elseif($hooks.Count -eq 1){$target=$hooks[0]}
        else {
            $evidence=@($candidates | Where-Object {$_.HasViceMenuIni -or $_.HasNativeMap -or $_.HasDisabled})
            if($evidence.Count -eq 1){$target=$evidence[0]}
            elseif($evidence.Count -gt 1){return New-InstallResult 'NeedsModsSelection' 'More than one folder has existing mod state.' $discovery $launcher $candidates $target $dep $actions $warnings $running}
            else {
                $existing=@($candidates|Where-Object {$_.Exists})
                if($existing.Count -eq 1){$target=$existing[0]}
                elseif($existing.Count -gt 1){return New-InstallResult 'NeedsModsSelection' 'More than one possible mods folder; select explicitly.' $discovery $launcher $candidates $target $dep $actions $warnings $running}
                else { $standard=@($candidates|Where-Object {$_.Standard});if($standard.Count -eq 1){$target=$standard[0]}else{return New-InstallResult 'NeedsModsSelection' 'Multiple possible missing mods folders; select explicitly.' $discovery $launcher $candidates $target $dep $actions $warnings $running}}
            }
        }
        if($target.Sources -contains 'ExplicitModsFolder' -and $target.Sources.Count -eq 1){return New-InstallResult 'ReviewManualModsPath' 'Explicit path is not a discovered loader location; confirm loader configuration first.' $discovery $launcher $candidates $target $dep $actions $warnings $running}
        if(!$target.Exists -and !$target.Standard){return New-InstallResult 'ReviewConfiguredModsPath' 'Cannot infer creation of a missing custom mods folder.' $discovery $launcher $candidates $target $dep $actions $warnings $running}
        foreach($alt in @($candidates | Where-Object {$_.Path -ne $target.Path -and $_.Exists})){
            if($alt.HasNativeMap -or (Get-SafePathFact (Join-Path $alt.Path 'LeonidaNativeMap.asi.off')).Exists -or (Get-SafePathFact (Join-Path $alt.Path 'LeonidaNativeMap.asi.disabled')).Exists){return New-InstallResult 'BlockOtherNativeMap' 'Native Map found in another possible load directory; preserve both and resolve.' $discovery $launcher $candidates $target $dep $actions $warnings $running}
        }
        $others=@($candidates | Where-Object {$_.Path -ne $target.Path -and $_.Exists} | ForEach-Object {$_.Path})
        $probe=@($launcher.Directory);if([IO.Path]::GetFileName($launcher.Directory) -ieq 'bin'){$probe+=Split-Path -Parent $launcher.Directory}
        $dep=Get-LeonidaDependencyPlan -ModsFolder $target.Path -OtherLoadDirectories $others -HookProbeDirectories $probe -AllowMissingModsFolder:(!$target.Exists) -OnlineLookup:$OnlineLookup -OnlineVersionHint $OnlineVersionHint
        if(!$dep.CanProceedToInstallerPlanning){return New-InstallResult 'BlockDependencyReview' ('Dependency result: '+$dep.Decision) $discovery $launcher $candidates $target $dep $actions $warnings $running}
        $asset=Get-AssetPlan $target.Path $dep;$actions=@($asset.Actions)
        if($asset.Conflicts.Count){return New-InstallResult 'ReviewPayloadConflict' ('Existing unrelated/conflicting license or dependency destination: '+($asset.Conflicts -join ', ')) $discovery $launcher $candidates $target $dep $actions $warnings $running}
        if(!$target.Exists){$warnings+='Standard mods folder is missing. Its creation is only proposed; 9.5 must validate and journal it.'}
        $warnings+='Native ASI has not been built for this package; no claim of install readiness.'
        return New-InstallResult 'PreviewReady' 'Read-only plan ready for review; Windows build and transactional installer still required.' $discovery $launcher $candidates $target $dep $actions $warnings $running
    }catch{return New-InstallResult 'BlockUnsafeOrUnreadablePath' $_.Exception.Message $discovery $launcher $candidates $target $dep $actions $warnings $running}
}
Export-ModuleMember -Function Get-LeonidaLaunchers,Get-LeonidaInstallerPlan
