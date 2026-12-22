#requires -Version 5.1
# Read-only decisions; all mutations below are in disposable test fixtures only.
[CmdletBinding()]
param([string]$OlderDll,[string]$NewerDll,[string]$MatchingMenu,[string]$NewerBundle,[string]$NewerBundleSidecar,[switch]$LiveLookup)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$modFile=Join-Path $root 'installer/DependencyManager.psm1'
$bundled=Join-Path $root 'third_party/vicehook/ViceHook.dll'
Import-Module $modFile -Force
$testRoot=Join-Path ([IO.Path]::GetTempPath()) ('Leonida93-'+[guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($testRoot)|Out-Null
$script:Passed=0; $script:Skipped=0
function Assert($condition,[string]$message){if(!$condition){throw $message}}
function New-Case([string]$name){$p=Join-Path $testRoot $name; [IO.Directory]::CreateDirectory($p)|Out-Null; $p}
function Snapshot([string]$path){@((Get-ChildItem -LiteralPath $path -File -Recurse -Force | Sort-Object FullName | ForEach-Object {$_.FullName+'|'+(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash}) + @(Get-ChildItem -LiteralPath $path -Directory -Recurse -Force | Sort-Object FullName | ForEach-Object {$_.FullName+'|DIR'})) -join "`n"}
function Check([string]$Name,[string]$Folder,[string]$Expected,[string[]]$Others=@(),[switch]$Online,[string]$Hint){
    $before=Snapshot $testRoot
    $result=Get-LeonidaDependencyPlan -ModsFolder $Folder -OtherLoadDirectories $Others -OnlineLookup:$Online -OnlineVersionHint $Hint
    $after=Snapshot $testRoot
    Assert ($before -ceq $after) "$Name changed test fixture"
    Assert ($result.ReadOnly -eq $true) "$Name not read-only"
    Assert ($result.Decision -ceq $Expected) "$Name expected $Expected, got $($result.Decision): $($result.Reason)"
    Assert ($result.RuntimeCompatibility -eq 'NotVerified') "$Name false runtime claim"
    Assert ($result.ProposeBundledInstall -eq ($Expected -in @('PlanInstallBundled','PlanReplaceBundled'))) "$Name unexpected install recommendation"
    Assert ($result.CanProceedToInstallerPlanning -eq ($Expected -in @('PlanInstallBundled','PlanReplaceBundled','KeepOfficialSame','KeepOfficialNewer'))) "$Name unexpected planning permission"
    $script:Passed++; Write-Host "PASS $Name -> $Expected (file tree and hashes unchanged)"
    $result
}
function Skip([string]$name){$script:Skipped++;Write-Host "SKIP $name (optional genuine release fixture not supplied)"}
try {
    $p=New-Case '01-empty'; $null=Check 'clean install plan' $p 'PlanInstallBundled'
    $p=New-Case '02-bundled'; Copy-Item $bundled (Join-Path $p 'ViceHook.dll'); [IO.Directory]::CreateDirectory((Join-Path $p 'LeonidaMap'))|Out-Null; [IO.File]::WriteAllText((Join-Path $p 'LeonidaMap/progress.json'),'progress test'); [IO.File]::WriteAllText((Join-Path $p 'LeonidaMap/LeonidaNativeMap.ini'),'config test'); [IO.File]::WriteAllText((Join-Path $p 'ViceHook.ini'),'hook settings'); [IO.File]::WriteAllText((Join-Path $p 'cnf_viethoa.asi'),'unrelated test mod'); $r=Check 'same version with existing data and mods' $p 'KeepOfficialSame'; Assert ($r.Existing.OfficialVersion -eq '0.29.2' -and $r.MissingApis.Count -eq 0) 'same version evidence'; $null=Check 'repeat and duplicate directory input' $p 'KeepOfficialSame' @($p)
    if ($OlderDll) {$p=New-Case '03-older'; Copy-Item $OlderDll (Join-Path $p 'ViceHook.dll'); $r=Check 'genuine older 0.14.0' $p 'PlanReplaceBundled'; Assert ($r.Existing.OfficialVersion -eq '0.14.0') 'older version evidence'} else {Skip 'genuine older 0.14.0'}
    if ($NewerDll) {$p=New-Case '04-newer'; Copy-Item $NewerDll (Join-Path $p 'ViceHook.dll'); $r=Check 'genuine historical 0.28.1 upgrade' $p 'PlanReplaceBundled'; Assert ($r.Existing.OfficialVersion -eq '0.28.1' -and $r.MissingApis.Count -eq 0) 'newer version evidence'; if ($MatchingMenu) {Copy-Item $MatchingMenu (Join-Path $p 'ViceMenu.asi'); $null=Check 'historical ViceMenu upgrade review' $p 'PlanReplaceBundled'} else {Skip 'matching newer ViceMenu'}} else {Skip 'genuine historical 0.28.1';Skip 'matching newer ViceMenu'}
    $p=New-Case '05-unknown'; $f=Join-Path $p 'ViceHook.dll'; [IO.File]::WriteAllBytes($f,([byte[]]([IO.File]::ReadAllBytes($bundled)+[byte]42))); $r=Check 'unknown valid PE with all APIs' $p 'ReviewUnknownHook'; Assert ($r.Existing.PeValid -and $r.MissingApis.Count -eq 0 -and !$r.Existing.OfficialVersion) 'unknown version was incorrectly accepted'
    $p=New-Case '06-invalid'; [IO.File]::WriteAllText((Join-Path $p 'ViceHook.dll'),'unrelated file'); $null=Check 'corrupt non-PE DLL' $p 'PlanReplaceBundled'
    $p=New-Case '07-architecture'; $bytes=[IO.File]::ReadAllBytes($bundled); $o=[BitConverter]::ToInt32($bytes,0x3c)+4; $bytes[$o]=0x4c; $bytes[$o+1]=0x01; [IO.File]::WriteAllBytes((Join-Path $p 'ViceHook.dll'),$bytes); $null=Check 'wrong PE architecture' $p 'PlanReplaceBundled'
    foreach($suffix in @('off','disabled')) {$p=New-Case ('08-disabled-'+$suffix); Copy-Item $bundled (Join-Path $p ('ViceHook.dll.'+$suffix)); $null=Check ('disabled '+$suffix) $p 'BlockDisabledHook'}
    $p=New-Case '09-dupe'; $q=New-Case '09-secondary'; Copy-Item $bundled (Join-Path $p 'ViceHook.dll'); Copy-Item $bundled (Join-Path $q 'ViceHook.dll'); $null=Check 'multiple active hook directories' $p 'BlockMultipleHooks' @($q)
    $p=New-Case '10-renamed'; Copy-Item $bundled (Join-Path $p 'PluginBackup.dll'); $null=Check 'renamed hook recognized by API' $p 'BlockHookOutsideTarget'
    $p=New-Case '11-external'; $null=Check 'hook only in secondary load directory' $p 'BlockHookOutsideTarget' @($q)
    $p=New-Case '12-standalone'; [IO.File]::WriteAllText((Join-Path $p 'LeonidaMap.asi'),'standalone test'); $null=Check 'standalone active' $p 'BlockStandaloneActive'
    $p=New-Case '13-missing-existing'; [IO.File]::WriteAllText((Join-Path $p 'protagonist-swap.dll'),'another plugin'); $r=Check 'no hook with existing plugin' $p 'PlanInstallBundled'; Assert ($r.ExistingPlugins.Count -eq 1 -and $r.MenuDisable.Count -eq 0) 'existing plugin not preserved'
    $p=New-Case '14-menu-mismatch'; Copy-Item $bundled (Join-Path $p 'ViceHook.dll'); [IO.File]::WriteAllText((Join-Path $p 'ViceMenu.asi'),'unknown menu'); $r=Check 'menu mismatch' $p 'KeepOfficialSame'; Assert ($r.MenuDisable.Count -eq 1 -and $r.MenuDisable[0].Name -eq 'ViceMenu.asi') 'mismatched menu not proposed'
    $p=New-Case '15-missing-dir'; $null=Check 'nonexistent mods directory' (Join-Path $p 'absent') 'BlockInspectionFailed'
    $p=New-Case '16-name-dir'; [IO.Directory]::CreateDirectory((Join-Path $p 'ViceHook.dll'))|Out-Null; $null=Check 'target name is a directory' $p 'BlockInspectionIncomplete'
    $p=New-Case '17-disabled-plus-active'; Copy-Item $bundled (Join-Path $p 'ViceHook.dll'); Copy-Item $bundled (Join-Path $p 'ViceHook.dll.off'); $null=Check 'active hook plus disabled backup' $p 'KeepOfficialSame'
    $p=New-Case '18-native-only'; [IO.File]::WriteAllText((Join-Path $p 'LeonidaNativeMap.asi'),'already installed native map'); $null=Check 'missing hook with Native Map only' $p 'PlanInstallBundled'
    $p=New-Case '19-missing-api'; $f=Join-Path $p 'ViceHook.dll'; $bytes=[IO.File]::ReadAllBytes($bundled); $ascii=[Text.Encoding]::ASCII.GetString($bytes); $i=$ascii.IndexOf(('scriptRegister'+[char]0),[StringComparison]::Ordinal); Assert ($i -ge 0) 'export fixture not found'; while($i -ge 0){$bytes[$i]=[byte][char]'X';$i=$ascii.IndexOf(('scriptRegister'+[char]0),$i+1,[StringComparison]::Ordinal)}; [IO.File]::WriteAllBytes($f,$bytes); $r=Check 'unknown modified API' $p 'ReviewUnknownHook'; Assert ('scriptRegister' -cin $r.MissingApis) 'missing export not detected'
    # Mock only the HTTPS transport inside this dedicated test process; no test fixture is catalogued as official.
    $module=Get-Module DependencyManager
    $p=New-Case '20-online-mock'; $f=Join-Path $p 'ViceHook.dll'; [IO.File]::WriteAllBytes($f,([byte[]]([IO.File]::ReadAllBytes($bundled)+[byte]42))); $h=(Get-FileHash $f -Algorithm SHA256).Hash.ToLowerInvariant(); $len=(Get-Item $f).Length
    $bundleText=@{schema=1;name='ViceHook';version='0.99.0';game_builds=@('1.0.2.1');files=@(@{path='bin/ViceHook.dll';to='mods/ViceHook.dll';sha256=$h;size=$len})}|ConvertTo-Json -Depth 5 -Compress
    $bb=[Text.Encoding]::UTF8.GetBytes($bundleText)
    & $module {param($data) $script:MockBundle=$data; $script:MockOriginal=${function:Get-OfficialReleaseBytes}; function script:Get-OfficialReleaseBytes([string]$Version,[string]$Asset){if($Version -ne '0.99.0'){throw 'mock request version mismatch'};if($Asset -eq 'vicehook-bundle.json'){return ,$script:MockBundle};return ,([Text.Encoding]::UTF8.GetBytes((Get-Sha256Bytes $script:MockBundle)+' *vicehook-bundle.json'))}} $bb
    try {
        $r=Check 'mock future official metadata matches' $p 'KeepOfficialNewer' -Online -Hint '0.99.0'; Assert ($r.Existing.Evidence -eq 'OfficialHttpsManifest' -and $r.OnlineStatus -eq 'MatchedOfficialManifest') 'mock online evidence mismatch'
        $null=Check 'offline never consults mock transport' $p 'ReviewUnknownHook'
        $null=Check 'mock invalid lookup hint' $p 'ReviewUnknownHook' -Online -Hint '../bad'
        $bad=[Text.Encoding]::UTF8.GetBytes($bundleText.Replace($h,('0'*64))); & $module {param($data)$script:MockBundle=$data} $bad
        $null=Check 'mock checksum identifies different DLL' $p 'ReviewUnknownHook' -Online -Hint '0.99.0'
        $bad=[Text.Encoding]::UTF8.GetBytes($bundleText.Replace('1.0.2.1','9.9.9.9')); & $module {param($data)$script:MockBundle=$data} $bad
        $null=Check 'mock release lacks target game build' $p 'ReviewGameBuild' -Online -Hint '0.99.0'
        $p2=Join-Path $testRoot '19-missing-api'; $f2=Join-Path $p2 'ViceHook.dll'; $h2=(Get-FileHash $f2 -Algorithm SHA256).Hash.ToLowerInvariant(); $len2=(Get-Item $f2).Length
        $newText=@{schema=1;name='ViceHook';version='0.99.0';game_builds=@('1.0.2.1');files=@(@{path='bin/ViceHook.dll';to='mods/ViceHook.dll';sha256=$h2;size=$len2})}|ConvertTo-Json -Depth 5 -Compress
        & $module {param($data)$script:MockBundle=$data} ([Text.Encoding]::UTF8.GetBytes($newText))
        $null=Check 'mock official newer with missing export' $p2 'ReviewMissingApis' -Online -Hint '0.99.0'
        & $module {function script:Get-OfficialReleaseBytes {throw 'simulated network unavailable'}}
        $r=Check 'mock network failure preserves DLL' $p 'ReviewUnknownHook' -Online -Hint '0.99.0'; Assert ($r.OnlineStatus -eq 'Unconfirmed') 'network failure not reported'
    } finally { & $module {Set-Item -LiteralPath Function:script:Get-OfficialReleaseBytes -Value $script:MockOriginal; Remove-Variable -Name MockOriginal,MockBundle -Scope Script -ErrorAction SilentlyContinue} }
    if ($NewerDll -and $NewerBundle -and $NewerBundleSidecar) {
        $h=(Get-FileHash $NewerDll -Algorithm SHA256).Hash.ToLowerInvariant(); $n=(Get-Item $NewerDll).Length
        $b=[IO.File]::ReadAllBytes($NewerBundle);$s=[IO.File]::ReadAllBytes($NewerBundleSidecar)
        $e=& $module {param($data,$sum,$hash,$len) Test-OfficialBundleEvidence $data $sum '0.28.1' $hash $len} $b $s $h $n; Assert ($e.Matched -and $e.GameBuildListed) 'genuine metadata check failed';$script:Passed++;Write-Host 'PASS genuine 0.28.1 manifest, checksum, DLL size/hash and game build'
        $e=& $module {param($data,$sum,$hash,$len) Test-OfficialBundleEvidence $data $sum '0.28.1' $hash $len} $b ([byte[]]($s+[byte]42)) $h $n;Assert (!$e.Matched) 'bad sidecar accepted';$script:Passed++;Write-Host 'PASS tampered online metadata checksum rejected'
    } else {Skip 'genuine manifest and sidecar';Skip 'tampered manifest sidecar'}
    if($LiveLookup -and $NewerDll){$h=(Get-FileHash $NewerDll -Algorithm SHA256).Hash.ToLowerInvariant();$n=(Get-Item $NewerDll).Length;$e=& $module {param($path,$hash,$len) Get-OnlineIdentification $path $hash $len '0.28.1'} $NewerDll $h $n;if($e.Matched){$script:Passed++;Write-Host 'PASS live HTTPS manifest lookup'}else{$script:Skipped++;Write-Host ('NOT VERIFIED live lookup: '+$e.Error)}}
    # Tamper package via a detached copy; source and fixture mods remain unchanged.
    $clone=New-Case '21-package-copy'; Copy-Item -LiteralPath (Join-Path $root 'installer') -Destination (Join-Path $clone 'installer') -Recurse; [IO.Directory]::CreateDirectory((Join-Path $clone 'third_party'))|Out-Null; Copy-Item -LiteralPath (Join-Path $root 'third_party/vicehook') -Destination (Join-Path $clone 'third_party/vicehook') -Recurse
    $p=New-Case '21-target'; $exe=(Get-Process -Id $PID).Path; $inspect=Join-Path $clone 'installer/Inspect-Dependency.ps1'
    foreach($rel in @('third_party/vicehook/ViceHook.dll','third_party/vicehook/NOTICE.md','installer/vicehook-known-releases.json')) {
        $file=Join-Path $clone $rel; $original=[IO.File]::ReadAllBytes($file); [IO.File]::WriteAllBytes($file,([byte[]]($original+[byte]42))); $before=Snapshot $p; $output=& $exe -NoLogo -NoProfile -File $inspect -ModsFolder $p -Json; $exit=$LASTEXITCODE; $result=($output -join "`n")|ConvertFrom-Json; Assert ($result.Decision -eq 'BlockInvalidPackage' -and $exit -eq 2 -and $before -ceq (Snapshot $p)) ('tampered package accepted '+$rel); [IO.File]::WriteAllBytes($file,$original); $script:Passed++;Write-Host ('PASS package tamper block: '+$rel)
    }
    Write-Host "RESULT: $script:Passed PASS; $script:Skipped SKIP / NOT VERIFIED; zero failures."
} finally {Remove-Item -LiteralPath $testRoot -Recurse -Force}
