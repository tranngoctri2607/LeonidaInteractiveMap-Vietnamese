# Module 9.5/9.6 – local build receipt or pinned release payload (integrity only, no signature claim).
Set-StrictMode -Version Latest
$script:Root=Split-Path -Parent $PSScriptRoot
$script:Planner=Import-Module (Join-Path $PSScriptRoot 'InstallerPlanner.psm1') -PassThru
$script:Tests=@('leonida_native_verify','leonida_wheel_diag_policy_test','leonida_wheel_forward_policy_test','leonida_wheel_diag_win32_test','leonida_mouse_drag_policy_test','leonida_mouse_drag_win32_test','leonida_collectible_pilot_test','leonida_location_sync_test','leonida_treasure_sync_test','leonida_book_count_test','leonida_flamingo_sync_test','leonida_exploration_counts_test','leonida_ahol_count_test')
function Get-LeonidaNativeTests { $script:Tests }
function Get-LeonidaNativeFingerprint {
    $paths=@('CMakeLists.txt')+@(Get-ChildItem -LiteralPath (Join-Path $script:Root 'native-overlay') -File -Recurse | ForEach-Object {$_.FullName.Substring($script:Root.Length+1).Replace('\','/')})
    $lines=@()
    foreach($rel in ($paths|Sort-Object)){
        $path=Join-Path $script:Root $rel
        $fact=& $script:Planner {param($p) Get-SafePathFact $p} $path
        if(!$fact.Exists -or $fact.IsDirectory){throw "Native source unavailable: $rel"}
        $lines+=($rel+':'+(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant())
    }
    $sha=[Security.Cryptography.SHA256]::Create()
    try { [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes(($lines -join "`n")))).Replace('-','').ToLowerInvariant() }finally{$sha.Dispose()}
}
function Get-LeonidaAsiEvidence([string]$Path) {
    $f=& $script:Planner {param($p) Get-SafePathFact $p} $Path
    if(!$f.Exists -or $f.IsDirectory -or $f.Item.Length -lt 256 -or $f.Item.Length -gt 64MB){throw 'Invalid or absent ASI'}
    $b=[IO.File]::ReadAllBytes($f.Path)
    if($b[0] -ne 77 -or $b[1] -ne 90){throw 'ASI is not an MZ/PE binary'}
    $off=[BitConverter]::ToInt32($b,60)
    if($off -lt 64 -or $off -gt ($b.Length-26) -or [BitConverter]::ToUInt32($b,$off) -ne 0x4550 -or [BitConverter]::ToUInt16($b,$off+4) -ne 0x8664 -or ([BitConverter]::ToUInt16($b,$off+22) -band 0x2000) -eq 0 -or [BitConverter]::ToUInt16($b,$off+24) -ne 0x20b){throw 'ASI must be an x64 PE32+ DLL'}
    $sectionCount=[BitConverter]::ToUInt16($b,$off+6)
    $optSize=[BitConverter]::ToUInt16($b,$off+20)
    $secStart=[long]$off+24+$optSize
    if($sectionCount -lt 1 -or $sectionCount -gt 96 -or $optSize -lt 120 -or $secStart+40*$sectionCount -gt $b.Length){throw 'Invalid ASI section/optional header'}
    for($i=0;$i -lt $sectionCount;$i++){
        $section=[int]($secStart+40*$i)
        $rawSize=[long][BitConverter]::ToUInt32($b,$section+16);$rawStart=[long][BitConverter]::ToUInt32($b,$section+20)
        if($rawSize -gt 0 -and ($rawStart -lt $secStart+40*$sectionCount -or $rawStart+$rawSize -gt $b.Length)){throw 'ASI section outside file'}
    }
    $sha=[Security.Cryptography.SHA256]::Create()
    try{$h=[BitConverter]::ToString($sha.ComputeHash($b)).Replace('-','').ToLowerInvariant()}finally{$sha.Dispose()}
    [pscustomobject]@{Path=$f.Path;Size=$b.Length;Sha256=$h}
}
function Get-LeonidaCTestEvidence([string]$Path){
    $f=& $script:Planner {param($p) Get-SafePathFact $p} $Path
    if(!$f.Exists -or $f.IsDirectory -or $f.Item.Length -gt 4MB){throw 'CTest JUnit report missing or invalid'}
    $bytes=[IO.File]::ReadAllBytes($f.Path)
    if($bytes.Length -gt 4MB){throw 'CTest report exceeds size limit'}
    $settings=New-Object Xml.XmlReaderSettings
    $settings.DtdProcessing=[Xml.DtdProcessing]::Prohibit;$settings.XmlResolver=$null;$settings.MaxCharactersInDocument=4MB
    $stream=[IO.MemoryStream]::new($bytes)
    $reader=[Xml.XmlReader]::Create($stream,$settings)
    try{$doc=New-Object Xml.XmlDocument;$doc.XmlResolver=$null;$doc.Load($reader)}finally{$reader.Dispose();$stream.Dispose()}
    $cases=@($doc.SelectNodes('//testcase'))
    if($cases.Count -ne 13 -or @($cases|Where-Object {$_.SelectNodes('failure|error|skipped').Count -gt 0 -or $_.GetAttribute('status') -notin @('','run')}).Count){throw 'Required 13/13 CTest successes not confirmed'}
    $names=@($cases|ForEach-Object {$_.GetAttribute('name')})
    if(@($names|Sort-Object -Unique).Count -ne 13 -or @($script:Tests|Where-Object {$_ -cnotin $names}).Count){throw 'Unexpected CTest report names'}
    $sha=[Security.Cryptography.SHA256]::Create()
    try{$hash=[BitConverter]::ToString($sha.ComputeHash($bytes)).Replace('-','').ToLowerInvariant()}finally{$sha.Dispose()}
    [pscustomobject]@{Names=$names;Sha256=$hash}
}
# Release mode is explicit, fixed to the release root and the three approved payload bytes.
# Source mode remains unchanged when the root manifest is absent.
function Get-LeonidaReleasePin([string]$PayloadFolder){
    $f=& $script:Planner {param($p) Get-SafePathFact $p} (Join-Path $script:Root 'release-manifest.json')
    if(!$f.Exists){return $null}
    if($f.IsDirectory -or $f.Item.Length -gt 16KB -or (Get-FileHash -LiteralPath $f.Path -Algorithm SHA256).Hash.ToLowerInvariant() -cne 'b05e5f6dd771342240e759a1b32de76ff6af63011e47f6db85d9d3197f1c6d27'){throw 'Pinned 9.6 release manifest missing or modified'}
    $m=[IO.File]::ReadAllText($f.Path)|ConvertFrom-Json -ErrorAction Stop
    $expected=& $script:Planner {param($p) Get-SafePathFact $p} (Join-Path $script:Root 'payload')
    $selected=& $script:Planner {param($p) Get-SafePathFact $p} $PayloadFolder
    if(!$expected.Exists -or !$expected.IsDirectory -or $selected.Path -ine $expected.Path){throw 'Release mode only accepts its bundled payload folder'}
    if($m.schema -ne 1 -or $m.stage -ne '9.6' -or $m.edition -cne 'Native Map' -or $m.platform -ne 'Windows' -or $m.architecture -ne 'x64' -or $m.configuration -ne 'Release'){throw 'Invalid pinned release header'}
    foreach($name in @('LeonidaNativeMap.asi','native-ctest.xml','build-receipt.json')){
        $item=& $script:Planner {param($p) Get-SafePathFact $p} (Join-Path $expected.Path $name)
        $pin=$m.payload.PSObject.Properties[$name].Value
        if(!$item.Exists -or $item.IsDirectory -or $item.Item.Length -ne $pin.size -or (Get-FileHash -LiteralPath $item.Path -Algorithm SHA256).Hash.ToLowerInvariant() -cne $pin.sha256){throw "Pinned release payload mismatch: $name"}
    }
    $m
}
function Get-LeonidaVerifiedPayload([string]$PayloadFolder) {
    if([string]::IsNullOrWhiteSpace($PayloadFolder)){throw 'Build receipt required: run Build-InstallerPayload.ps1 first'}
    $folder=& $script:Planner {param($p) Get-SafePathFact $p} $PayloadFolder
    if(!$folder.Exists -or !$folder.IsDirectory){throw 'Payload folder not found'}
    $releasePin=Get-LeonidaReleasePin $folder.Path
    $receipt=& $script:Planner {param($p) Get-SafePathFact $p} (Join-Path $folder.Path 'build-receipt.json')
    if(!$receipt.Exists -or $receipt.IsDirectory -or $receipt.Item.Length -gt 16KB){throw 'Build receipt missing or invalid'}
    $r=[IO.File]::ReadAllText($receipt.Path)|ConvertFrom-Json -ErrorAction Stop
    if($r.schema -ne 1 -or $r.stage -ne '9.5' -or $r.platform -ne 'Windows' -or $r.architecture -ne 'x64' -or $r.configuration -ne 'Release' -or $r.ctest_passed -isnot [bool] -or !$r.ctest_passed -or $r.ctest_count -ne 13){throw 'Local Windows Release build and 13 passing CTests required'}
    if(@($r.tests).Count -ne 13 -or @($r.tests|Sort-Object -Unique).Count -ne 13 -or @($script:Tests|Where-Object {$_ -cnotin $r.tests}).Count){throw 'Unexpected CTest set'}
    $sourceFingerprint=if($null -ne $releasePin){$releasePin.native_source_fingerprint}else{Get-LeonidaNativeFingerprint}
    if($r.source_fingerprint -cne $sourceFingerprint){throw 'Build receipt does not match approved native source'}
    $ctest=Get-LeonidaCTestEvidence (Join-Path $folder.Path 'native-ctest.xml')
    if($r.ctest_report_sha256 -cne $ctest.Sha256){throw 'CTest report does not match build receipt'}
    $asi=Get-LeonidaAsiEvidence (Join-Path $folder.Path 'LeonidaNativeMap.asi')
    if($r.asi_sha256 -cne $asi.Sha256 -or $r.asi_size -ne $asi.Size){throw 'ASI does not match build receipt'}
    if($null -ne $releasePin -and ($asi.Sha256 -cne $releasePin.payload.'LeonidaNativeMap.asi'.sha256 -or $ctest.Sha256 -cne $releasePin.payload.'native-ctest.xml'.sha256)){throw 'Payload evidence does not match approved release pins'}
    $asi
}
Export-ModuleMember -Function Get-LeonidaNativeTests,Get-LeonidaNativeFingerprint,Get-LeonidaAsiEvidence,Get-LeonidaCTestEvidence,Get-LeonidaVerifiedPayload
