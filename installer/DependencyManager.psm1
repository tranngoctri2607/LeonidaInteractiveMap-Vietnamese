# Module 9.8: read-only dependency and compatibility inspection. Windows PowerShell 5.1 syntax.
Set-StrictMode -Version Latest
$script:PackageRoot = Split-Path -Parent $PSScriptRoot
$script:MaxBinaryBytes = 64MB
$script:BundledVersion = '0.29.2'
$script:DllSha = '46392d8109bb86ebf2135725b2ad0a5aefc13c855d362841b74a8f68cbeb6db0'
$script:CatalogSha = '702332b7879f142b956ec9825c5b9288f335256779a0216f6e52328aa2f7c3de'
$script:BundleSha = '72b9356a3600ff18dbf337bcb0f2287bb07acc06bc5eeec1a304429afe649284'
$script:LicenseHashes = @{
    'LICENSE' = 'fe15bbb2017be99571f485bf0c811f8aab5ea858ab18d776c45d077245838cfb'
    'NOTICE.md' = '9abe4bd8b4924e838dd43582a05581760c42d617ac3e5cdd3250afa29f646f8c'
}
$script:RequiredApis = @('scriptRegister','scriptUnregister','scriptWait','nativeInit','nativePush64','nativeCall','nativeExists','keyboardHandlerRegister','keyboardHandlerUnregister','blockGameInput','getPadState','gameInView','showNotification','logLine','getHookVersion','getGameVersion','getGameBase')

function Get-Sha256Bytes([byte[]]$Bytes) {
    $sha = [Security.Cryptography.SHA256]::Create()
    try { ([BitConverter]::ToString($sha.ComputeHash($Bytes))).Replace('-','').ToLowerInvariant() }
    finally { $sha.Dispose() }
}
function Read-BoundedFile([string]$Path,[long]$MaxBytes = $script:MaxBinaryBytes) {
    $item = Get-Item -LiteralPath $Path -Force -ErrorAction Stop
    if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'Not a regular file (directory or reparse point)' }
    $stream = [IO.File]::Open($item.FullName,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
    try {
        $length = $stream.Length
        if ($length -lt 0 -or $length -gt $MaxBytes) { throw 'File exceeds inspection size limit' }
        $bytes = New-Object byte[] ([int]$length)
        $pos = 0
        while ($pos -lt $bytes.Length) {
            $n = $stream.Read($bytes,$pos,$bytes.Length-$pos)
            if ($n -le 0) { throw 'File changed while reading' }
            $pos += $n
        }
        if ($stream.Length -ne $length) { throw 'File changed while reading' }
        return ,$bytes
    } finally { $stream.Dispose() }
}
function Read-U16([byte[]]$B,[long]$O) {
    if ($O -lt 0 -or $O+2 -gt $B.Length) { throw 'PE offset outside file' }
    [BitConverter]::ToUInt16($B,[int]$O)
}
function Read-U32([byte[]]$B,[long]$O) {
    if ($O -lt 0 -or $O+4 -gt $B.Length) { throw 'PE offset outside file' }
    [BitConverter]::ToUInt32($B,[int]$O)
}
function Resolve-PeRva($Sections,[long]$Rva,[long]$Count,[long]$FileLength) {
    foreach ($s in $Sections) {
        $d = $Rva - $s.Va
        if ($d -ge 0 -and $d -lt $s.Extent -and $d+$Count -le $s.RawSize) {
            $off = $s.RawStart+$d
            if ($off -ge 0 -and $off+$Count -le $FileLength) { return $off }
        }
    }
    throw 'Unmapped PE RVA'
}
function Get-PeExportInfo([byte[]]$B) {
    try {
        if ((Read-U16 $B 0) -ne 0x5a4d) { throw 'Not MZ' }
        $pe = [long](Read-U32 $B 0x3c)
        if ((Read-U32 $B $pe) -ne 0x4550) { throw 'Invalid PE signature' }
        $coff = $pe+4; $opt = $coff+20
        $machine = Read-U16 $B $coff
        $sectionsCount = Read-U16 $B ($coff+2)
        $optSize = Read-U16 $B ($coff+16)
        $flags = Read-U16 $B ($coff+18)
        if ($machine -ne 0x8664 -or (Read-U16 $B $opt) -ne 0x20b -or ($flags -band 0x2000) -eq 0) { throw 'Not a PE32+ AMD64 DLL' }
        if ($sectionsCount -lt 1 -or $sectionsCount -gt 96 -or $optSize -lt 120 -or $opt+$optSize+40*$sectionsCount -gt $B.Length) { throw 'Invalid section/optional header' }
        if ((Read-U32 $B ($opt+108)) -lt 1) { return [pscustomobject]@{Valid=$true;Exports=@();Error=$null} }
        $rva = [long](Read-U32 $B ($opt+112)); $size = Read-U32 $B ($opt+116)
        if ($rva -eq 0 -and $size -eq 0) { return [pscustomobject]@{Valid=$true;Exports=@();Error=$null} }
        if ($rva -eq 0 -or $size -lt 40) { throw 'Invalid exports directory' }
        $sections = @()
        for ($i=0;$i -lt $sectionsCount;$i++) {
            $o = $opt+$optSize+40*$i
            $virtualSize = [long](Read-U32 $B ($o+8)); $rawSize = [long](Read-U32 $B ($o+16))
            $sections += [pscustomobject]@{Va=[long](Read-U32 $B ($o+12));Extent=[Math]::Max($virtualSize,$rawSize);RawSize=$rawSize;RawStart=[long](Read-U32 $B ($o+20))}
        }
        $directory = Resolve-PeRva $sections $rva 40 $B.Length
        $funcCount = Read-U32 $B ($directory+20); $nameCount = Read-U32 $B ($directory+24)
        if ($nameCount -eq 0) { return [pscustomobject]@{Valid=$true;Exports=@();Error=$null} }
        if ($nameCount -gt 65535 -or $funcCount -lt 1 -or $funcCount -gt 65535) { throw 'Invalid export counts' }
        $nameTable = Resolve-PeRva $sections (Read-U32 $B ($directory+32)) (4*[long]$nameCount) $B.Length
        $ordTable = Resolve-PeRva $sections (Read-U32 $B ($directory+36)) (2*[long]$nameCount) $B.Length
        $addrTable = Resolve-PeRva $sections (Read-U32 $B ($directory+28)) (4*[long]$funcCount) $B.Length
        $names = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::Ordinal)
        for ($i=0;$i -lt $nameCount;$i++) {
            $nameRva = [long](Read-U32 $B ($nameTable+4*$i))
            $start = Resolve-PeRva $sections $nameRva 1 $B.Length
            $end = $start
            while ($end -lt $B.Length -and $end-$start -lt 1024 -and $B[$end] -ne 0) { if ($B[$end] -gt 127) { throw 'Non-ASCII PE export name' }; $end++ }
            if ($end -eq $start -or $end -ge $B.Length -or $end-$start -ge 1024) { throw 'Invalid export name' }
            $null = Resolve-PeRva $sections $nameRva ($end-$start+1) $B.Length
            $name = [Text.Encoding]::ASCII.GetString($B,[int]$start,[int]($end-$start))
            $ordinal = Read-U16 $B ($ordTable+2*$i)
            if ($ordinal -ge $funcCount -or (Read-U32 $B ($addrTable+4*$ordinal)) -eq 0) { throw 'Invalid export address' }
            if (-not $names.Add($name)) { throw 'Duplicate export name' }
        }
        [pscustomobject]@{Valid=$true;Exports=@($names | Sort-Object);Error=$null}
    } catch { [pscustomobject]@{Valid=$false;Exports=@();Error=$_.Exception.Message} }
}
function Get-DependencyContext {
    # All paths are fixed relative to the trusted package, not supplied by manifest.
    $m = [Text.Encoding]::UTF8.GetString((Read-BoundedFile (Join-Path $PSScriptRoot 'manifest.json') 1MB)) | ConvertFrom-Json -ErrorAction Stop
    $vendor = Join-Path $script:PackageRoot 'third_party/vicehook'
    $catalogBytes = Read-BoundedFile (Join-Path $PSScriptRoot 'vicehook-known-releases.json') 1MB
    if ((Get-Sha256Bytes $catalogBytes) -ne $script:CatalogSha -or $m.dependency.known_releases.sha256 -ne $script:CatalogSha) { throw 'Official catalog checksum mismatch' }
    $cat = [Text.Encoding]::UTF8.GetString($catalogBytes) | ConvertFrom-Json -ErrorAction Stop
    $bundle = Read-BoundedFile (Join-Path $vendor 'vicehook-bundle.json') 1MB
    if ((Get-Sha256Bytes $bundle) -ne $script:BundleSha -or $m.dependency.bundle_evidence.sha256 -ne $script:BundleSha) { throw 'Pinned bundle checksum mismatch' }
    $sidecar = [Text.Encoding]::UTF8.GetString((Read-BoundedFile (Join-Path $vendor 'vicehook-bundle.json.sha256') 4096))
    if ($sidecar.Trim() -notmatch ('^'+$script:BundleSha+'\s+\*?vicehook-bundle\.json$')) { throw 'Pinned bundle checksum sidecar mismatch' }
    $binary = Read-BoundedFile (Join-Path $vendor 'ViceHook.dll')
    if ($m.schema -ne 1 -or $m.module -ne '9.3' -or $m.dependency.version -ne $script:BundledVersion -or $m.dependency.architecture -ne 'x64' -or $m.dependency.binary.sha256 -ne $script:DllSha -or $m.dependency.binary.path -ne 'third_party/vicehook/ViceHook.dll' -or $m.dependency.binary.target_name -ne 'ViceHook.dll' -or $m.dependency.binary.size -ne 2813704 -or ($binary.Length -ne 2813704) -or (Get-Sha256Bytes $binary) -ne $script:DllSha) { throw 'Pinned DLL or manifest mismatch' }
    if (($m.dependency.observed_native_bindings -join ',') -cne ($script:RequiredApis -join ',')) { throw 'Native API manifest mismatch' }
    foreach ($name in $script:LicenseHashes.Keys) {
        if ((Get-Sha256Bytes (Read-BoundedFile (Join-Path $vendor $name) 1MB)) -ne $script:LicenseHashes[$name]) { throw "License checksum mismatch: $name" }
    }
    if ($m.dependency.vice_menu.bundled -or (Test-Path -LiteralPath (Join-Path $vendor 'ViceMenu.asi'))) { throw 'Unexpected ViceMenu payload' }
    if ($cat.schema -ne 1) { throw 'Unknown catalog schema' }
    $lookup = @{}
    foreach ($e in $cat.entries) {
        if ($e.sha256 -cnotmatch '^[0-9a-f]{64}$' -or $e.version -notmatch '^\d{1,3}\.\d{1,3}\.\d{1,3}$' -or $e.name -notin @('ViceHook.dll','ViceMenu.asi') -or $lookup.ContainsKey($e.sha256)) { throw 'Invalid official catalog entry' }
        $lookup[$e.sha256]=$e
    }
    if (!$lookup.ContainsKey($script:DllSha) -or $lookup[$script:DllSha].name -ne 'ViceHook.dll' -or $lookup[$script:DllSha].version -ne $script:BundledVersion) { throw 'Bundled version not in catalog' }
    $pe = Get-PeExportInfo $binary
    if (-not $pe.Valid -or @($script:RequiredApis | Where-Object { $_ -cnotin $pe.Exports }).Count -ne 0) { throw 'Bundled DLL API check failed' }
    [pscustomobject]@{Lookup=$lookup;Version=$script:BundledVersion;GameBuild='1.0.2.1'}
}
function Test-OfficialBundleEvidence([byte[]]$Bundle,[byte[]]$Sidecar,[string]$Version,[string]$Hash,[long]$Size) {
    # Validates a response from the fixed, official HTTPS release endpoint, not attestation.
    try {
        if ($Version -notmatch '^\d{1,3}\.\d{1,3}\.\d{1,3}$' -or $Hash -notmatch '^[0-9a-f]{64}$') { throw 'Invalid version/hash hint' }
        $expected = Get-Sha256Bytes $Bundle
        $side = [Text.Encoding]::UTF8.GetString($Sidecar).Trim()
        if ($side -notmatch ('^'+$expected+'\s+\*?vicehook-bundle\.json$')) { throw 'Online manifest checksum mismatch' }
        $m = [Text.Encoding]::UTF8.GetString($Bundle) | ConvertFrom-Json -ErrorAction Stop
        if ($m.schema -ne 1 -or $m.name -cne 'ViceHook' -or $m.version -cne $Version) { throw 'Manifest identity mismatch' }
        $dll = @($m.files | Where-Object { $_.path -ceq 'bin/ViceHook.dll' -and $_.to -ceq 'mods/ViceHook.dll' })
        if ($dll.Count -ne 1 -or $dll[0].sha256 -cne $Hash -or $dll[0].size -ne $Size) { throw 'Existing DLL does not match official manifest' }
        [pscustomobject]@{Matched=$true;GameBuildListed=('1.0.2.1' -cin @($m.game_builds));Error=$null}
    } catch { [pscustomobject]@{Matched=$false;GameBuildListed=$false;Error=$_.Exception.Message} }
}
function Get-OfficialReleaseBytes([string]$Version,[string]$Asset) {
    if ($Version -notmatch '^\d{1,3}\.\d{1,3}\.\d{1,3}$' -or $Asset -notin @('vicehook-bundle.json','vicehook-bundle.json.sha256')) { throw 'Invalid official lookup request' }
    $uri = 'https://github.com/0x000NULL/vicehook/releases/download/v'+$Version+'/'+$Asset
    $response = Invoke-WebRequest -Uri $uri -UseBasicParsing -TimeoutSec 30 -MaximumRedirection 5 -ErrorAction Stop
    $base = $response.BaseResponse
    if ($PSVersionTable.PSVersion.Major -ge 6) { $finalUri = $base.RequestMessage.RequestUri } else { $finalUri = $base.ResponseUri }
    if ($finalUri.Scheme -ne 'https' -or $finalUri.Host -notin @('github.com','release-assets.githubusercontent.com','objects.githubusercontent.com')) { throw 'Unexpected official release response origin' }
    $stream = $response.RawContentStream
    if ($null -eq $stream -or $stream.Length -gt 1MB) { throw 'Online response exceeds metadata limit' }
    $stream.Position=0
    $buffer = New-Object IO.MemoryStream
    try { $stream.CopyTo($buffer); return ,$buffer.ToArray() } finally { $buffer.Dispose() }
}
function Get-OnlineIdentification([string]$Path,[string]$Hash,[long]$Size,[string]$VersionHint) {
    try {
        if ([string]::IsNullOrWhiteSpace($VersionHint)) {
            $hint = [Diagnostics.FileVersionInfo]::GetVersionInfo($Path).FileVersion
            if ($null -eq $hint -or $hint.Trim() -notmatch '^([0-9]{1,3}\.[0-9]{1,3}\.[0-9]{1,3})(?:\.0)?$') { throw 'No usable file version hint' }
            $VersionHint = $Matches[1]
        }
        if ($VersionHint -notmatch '^\d{1,3}\.\d{1,3}\.\d{1,3}$') { throw 'Invalid version hint' }
        $bundle = Get-OfficialReleaseBytes $VersionHint 'vicehook-bundle.json'
        $side = Get-OfficialReleaseBytes $VersionHint 'vicehook-bundle.json.sha256'
        $e = Test-OfficialBundleEvidence $bundle $side $VersionHint $Hash $Size
        [pscustomobject]@{Matched=$e.Matched;Version=$VersionHint;GameBuildListed=$e.GameBuildListed;Error=$e.Error}
    } catch { [pscustomobject]@{Matched=$false;Version=$null;GameBuildListed=$false;Error=$_.Exception.Message} }
}
function New-Plan($Decision,$Reason,$Dirs,$Candidates,$Warnings,$BundleVersion,$Existing,$OnlineStatus,$MissingApis) {
    $mayInstall = $Decision -in @('PlanInstallBundled','PlanReplaceBundled')
    $canProceed = $Decision -in @('PlanInstallBundled','PlanReplaceBundled','KeepOfficialSame','KeepOfficialNewer')
    [pscustomobject]@{
        Decision=$Decision; Reason=$Reason; ReadOnly=$true; CanProceedToInstallerPlanning=$canProceed; ProposeBundledInstall=$mayInstall
        RequiresUserConfirmation=($mayInstall -or $Decision -like 'Review*'); Blocked=(-not $canProceed); BundleVersion=$BundleVersion
        Existing=$Existing; MissingApis=@($MissingApis); OnlineStatus=$OnlineStatus; RuntimeCompatibility='NotVerified'
        CheckedDirectories=@($Dirs); Candidates=@($Candidates); Warnings=@($Warnings); ExistingPlugins=@(); MenuDisable=@()
    }
}
function Test-MenuCandidateName([string]$Name) {
    # Only a basename; exclude native maps, hook and localisation files.
    $Name -match '^[A-Za-z0-9][A-Za-z0-9 _.-]{0,115}\.(asi|dll)$' -and
    $Name -match '(menu|trainer)' -and
    $Name -notmatch '(viethoa|locali[sz]|translation|language|^Leonida|^ViceHook)'
}
function Complete-CompatibilityPlan($Plan,$Plugins,$Menus,[string]$Target,[string]$EffectiveVersion) {
    $Plan.ExistingPlugins=@($Plugins | Sort-Object Path)
    if(!$Plan.CanProceedToInstallerPlanning){return $Plan}
    $disable=@()
    foreach($menu in @($Menus | Sort-Object Path)){
        # A matching official ViceMenu is not an alternative hook/menu.
        if($menu.OfficialVersion -and $menu.OfficialVersion -eq $EffectiveVersion){continue}
        if($menu.Name -ieq 'ViceMenu.asi' -and [version]$EffectiveVersion -gt [version]$script:BundledVersion){
            $Plan.Decision='ReviewMenuMismatch';$Plan.Reason='ViceMenu for a newer hook is not verified; preserve both for review.'
            $Plan.CanProceedToInstallerPlanning=$false;$Plan.Blocked=$true;$Plan.ProposeBundledInstall=$false;$Plan.RequiresUserConfirmation=$true;return $Plan
        }
        if($menu.Directory -ine $Target){
            $Plan.Decision='ReviewMenuOutsideTarget';$Plan.Reason='A possible alternative menu is outside the selected mods folder; review its load path.'
            $Plan.CanProceedToInstallerPlanning=$false;$Plan.Blocked=$true;$Plan.ProposeBundledInstall=$false;$Plan.RequiresUserConfirmation=$true
            return $Plan
        }
        if(Test-Path -LiteralPath ($menu.Path+'.disabled') -ErrorAction Stop){
            $Plan.Decision='ReviewDisabledMenuCollision';$Plan.Reason='A disabled menu backup already exists; do not overwrite it.'
            $Plan.CanProceedToInstallerPlanning=$false;$Plan.Blocked=$true;$Plan.ProposeBundledInstall=$false;$Plan.RequiresUserConfirmation=$true
            return $Plan
        }
        $disable+=$menu
    }
    $Plan.MenuDisable=@($disable)
    if($disable.Count){$Plan.RequiresUserConfirmation=$true;$Plan.Warnings+= 'Possible alternative menu(s) by filename or mismatched ViceMenu: explicit approval required to disable. This is not proof of runtime conflict.'}
    if($Plugins.Count){$Plan.Warnings+= 'Other existing plugins are preserved; runtime compatibility is not verified.'}
    $Plan
}
function Get-LeonidaDependencyPlan {
    [CmdletBinding()]
    param([Parameter(Mandatory=$true)][string]$ModsFolder,[string[]]$OtherLoadDirectories=@(),[string[]]$HookProbeDirectories=@(),[switch]$AllowMissingModsFolder,[switch]$OnlineLookup,[string]$OnlineVersionHint)
    $ErrorActionPreference='Stop'
    $dirs=@(); $candidates=@(); $warnings=@(); $active=@(); $disabled=@(); $otherPlugins=@(); $menus=@(); $plugins=@(); $incomplete=$false; $onlineStatus='NotRequested'
    try { $ctx=Get-DependencyContext } catch { return New-Plan 'BlockInvalidPackage' $_.Exception.Message @() @() @() $script:BundledVersion $null $onlineStatus @() }
    try {
        $targetPath=[IO.Path]::GetFullPath($ModsFolder)
        $targetExists=Test-Path -LiteralPath $targetPath
        if (!$targetExists) {
            if (!$AllowMissingModsFolder) {throw "Mods folder does not exist: $targetPath"}
            $parent=Get-Item -LiteralPath (Split-Path -Parent $targetPath) -Force
            if (!$parent.PSIsContainer -or ($parent.Attributes -band [IO.FileAttributes]::ReparsePoint)) {throw 'Unsafe parent of missing mods directory'}
        }
        $normalDirs=@(); $probes=@()
        $loadDirs=@($OtherLoadDirectories); if ($targetExists) {$loadDirs=@($targetPath)+$loadDirs}
        foreach ($folder in $loadDirs) {
            $item=Get-Item -LiteralPath $folder -Force
            if (!$item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "Invalid or linked load directory: $folder" }
            if ($item.FullName -notin $normalDirs) { $normalDirs+= $item.FullName }
        }
        foreach ($folder in $HookProbeDirectories) {
            $item=Get-Item -LiteralPath $folder -Force
            if (!$item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {throw "Invalid or linked probe directory: $folder"}
            if ($item.FullName -notin $normalDirs -and $item.FullName -notin $probes) {$probes+=$item.FullName}
        }
        $dirs=@($normalDirs)+@($probes)
        foreach ($dir in $dirs) {
            foreach ($f in @(Get-ChildItem -LiteralPath $dir -Force)) {
                if ($f.PSIsContainer) {
                    if ($f.Name -match '^ViceHook.*\.(dll|asi)(\.(off|disabled))?$') { $incomplete=$true; $warnings+=('Unexpected hook-like directory: '+$f.FullName) }
                    continue
                }
                if ($f.Name -match '^ViceHook\.dll\.(off|disabled)$') { $disabled+= $f.FullName; continue }
                if ($f.Name -notmatch '\.(dll|asi)$') { continue }
                $exact=$f.Name -ieq 'ViceHook.dll'; $hookName=$f.Name -match '^ViceHook.*\.(dll|asi)$'; $isMenu=Test-MenuCandidateName $f.Name
                if ($f.Name -notin @('ViceHook.dll','LeonidaNativeMap.asi') -and ($dir -in $normalDirs -or $f.Name -match '\.asi$')) { $otherPlugins+=$f.FullName }
                if ($f.Name -ieq 'LeonidaMap.asi') { $warnings+='Standalone Map is active; installer must not install alongside it.' }
                try {
                    $b=Read-BoundedFile $f.FullName; $pe=Get-PeExportInfo $b
                    # Detect renamed copies without loading them; name-based suspicion is also preserved.
                    $hookApis=($pe.Valid -and ('getHookBuild' -cin $pe.Exports -or ('scriptRegister' -cin $pe.Exports -and 'scriptWait' -cin $pe.Exports -and 'nativeInit' -cin $pe.Exports -and 'nativeCall' -cin $pe.Exports)))
                    $hash=$null
                    if ($exact -or $hookName -or $hookApis -or $isMenu -or $f.FullName -in $otherPlugins) { $hash=Get-Sha256Bytes $b }
                    if ($f.FullName -in $otherPlugins) { $plugins+=[pscustomobject]@{Path=$f.FullName;Sha256=$hash} }
                    if ($isMenu -and !$hookApis -and !$hookName -and ($f.FullName -in $otherPlugins -or $f.Name -ieq 'ViceMenu.asi')) { $menus+=[pscustomobject]@{Path=$f.FullName;Directory=$dir;Name=$f.Name;Sha256=$hash;OfficialVersion=$(if ($f.Name -ieq 'ViceMenu.asi' -and $ctx.Lookup.ContainsKey($hash) -and $ctx.Lookup[$hash].name -eq 'ViceMenu.asi') {$ctx.Lookup[$hash].version} else {$null})} }
                    if ($exact -or $hookName -or $hookApis) {
                        $known=$null; if ($ctx.Lookup.ContainsKey($hash) -and $ctx.Lookup[$hash].name -eq 'ViceHook.dll') {$known=$ctx.Lookup[$hash]}
                        $c=[pscustomobject]@{Path=$f.FullName;ExactName=$exact;InTarget=($dir -eq $targetPath);Size=$b.Length;Sha256=$hash;PeValid=$pe.Valid;PeError=$pe.Error;MissingApis=@($script:RequiredApis | Where-Object { $_ -cnotin $pe.Exports });OfficialVersion=$(if ($null -ne $known) {$known.version} else {$null});Evidence=$(if ($null -ne $known) {'OfficialCatalog'} else {'Unknown'});GameBuildEvidence='NotVerified'}
                        $active+=$c; $candidates+=$c
                    }
                } catch {
                    $incomplete=$true; $warnings+=('Could not read '+$f.FullName+': '+$_.Exception.Message)
                }
            }
        }
    } catch { return New-Plan 'BlockInspectionFailed' $_.Exception.Message $dirs $candidates $warnings $ctx.Version $null $onlineStatus @() }
    if ($disabled.Count) { $warnings+=('Disabled ViceHook files left untouched: '+($disabled -join '; ')) }
    if ($incomplete) { return New-Plan 'BlockInspectionIncomplete' 'At least one plugin could not be inspected safely; no changes.' $dirs $candidates $warnings $ctx.Version $null $onlineStatus @() }
    if ($active.Count -gt 1) { return New-Plan 'BlockMultipleHooks' 'Multiple active or suspected hooks in the supplied load directories; no changes.' $dirs $candidates $warnings $ctx.Version $null $onlineStatus @() }
    if (@($otherPlugins | Where-Object { [IO.Path]::GetFileName($_) -ieq 'LeonidaMap.asi' }).Count -gt 0) {return New-Plan 'BlockStandaloneActive' 'Standalone Map must not be modified or coexist with Native Map.' $dirs $candidates $warnings $ctx.Version $null $onlineStatus @()}
    if ($active.Count -eq 0) {
        if ($disabled.Count) {return New-Plan 'BlockDisabledHook' 'Respect disabled ViceHook; do not reactivate.' $dirs $candidates $warnings $ctx.Version $null $onlineStatus @()}
        $plan=New-Plan 'PlanInstallBundled' 'No hook found; propose pinned payload while preserving existing plugins.' $dirs $candidates $warnings $ctx.Version $null $onlineStatus @()
        return Complete-CompatibilityPlan $plan $plugins $menus $targetPath $ctx.Version
    }
    $c=$active[0]
    if (!$c.ExactName -or !$c.InTarget) { return New-Plan 'BlockHookOutsideTarget' 'A suspected hook is renamed or outside selected mods folder; resolving loader path is required.' $dirs $candidates $warnings $ctx.Version $c $onlineStatus $c.MissingApis }
    if (!$c.PeValid) {
        $plan=New-Plan 'PlanReplaceBundled' 'Invalid exact-name ViceHook in selected mods; propose backup and replacement, only with explicit approval.' $dirs $candidates $warnings $ctx.Version $c $onlineStatus $c.MissingApis
        return Complete-CompatibilityPlan $plan $plugins $menus $targetPath $ctx.Version
    }
    if ($null -eq $c.OfficialVersion -and $OnlineLookup) {
        $onlineStatus='Attempted'; $o=Get-OnlineIdentification $c.Path $c.Sha256 $c.Size $OnlineVersionHint
        if ($o.Matched) { $onlineStatus='MatchedOfficialManifest'; $c.OfficialVersion=$o.Version; $c.Evidence='OfficialHttpsManifest'; $c.GameBuildEvidence=$(if($o.GameBuildListed){'ListedByRelease'}else{'NotListedByRelease'}) }
        else { $onlineStatus='Unconfirmed'; $warnings+=('Online identification did not establish provenance: '+$o.Error) }
    }
    if ($null -eq $c.OfficialVersion) {
        return New-Plan 'ReviewUnknownHook' 'Unverified valid x64 hook: preserve it; version may be newer. Obtain official hash evidence before installing.' $dirs $candidates $warnings $ctx.Version $c $onlineStatus $c.MissingApis
    }
    if ($c.GameBuildEvidence -eq 'NotListedByRelease') {return New-Plan 'ReviewGameBuild' 'Official manifest does not list the target game build; preserve existing DLL.' $dirs $candidates $warnings $ctx.Version $c $onlineStatus $c.MissingApis}
    if ([version]$c.OfficialVersion -lt [version]$ctx.Version) {
        $plan=New-Plan 'PlanReplaceBundled' 'Older official hook; propose backup and upgrade with explicit approval.' $dirs $candidates $warnings $ctx.Version $c $onlineStatus $c.MissingApis
        return Complete-CompatibilityPlan $plan $plugins $menus $targetPath $ctx.Version
    }
    if ($c.MissingApis.Count -gt 0) {return New-Plan 'ReviewMissingApis' 'Official hook lacks one or more observed Native Map API exports; preserve existing DLL.' $dirs $candidates $warnings $ctx.Version $c $onlineStatus $c.MissingApis}
    $decision='KeepOfficialSame'; if ([version]$c.OfficialVersion -gt [version]$ctx.Version) {$decision='KeepOfficialNewer'}
    $plan=New-Plan $decision 'Keep official hook; all 17 observed exports present. Runtime compatibility still requires testing.' $dirs $candidates $warnings $ctx.Version $c $onlineStatus @()
    return Complete-CompatibilityPlan $plan $plugins $menus $targetPath $c.OfficialVersion
}
Export-ModuleMember -Function Get-LeonidaDependencyPlan
