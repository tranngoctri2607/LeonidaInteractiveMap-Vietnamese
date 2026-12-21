# Publisher tool. Run from a clean copy of the full source. Does not modify the game.
[CmdletBinding()]
param(
    [string]$TestedAsi = '',
    [string]$OutputDir = '',
    [switch]$PatchOnly
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2.0
$Root = $PSScriptRoot
if (!$OutputDir) { $OutputDir = Join-Path $Root 'release-output' }
$OutputDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDir)
$Version = 'v1.0.0-VI'
$DataFiles = @('calibration.json','gamersky.json','mapgenie.json','native_vi.json')
$IconFiles = @('gamersky_atlas.png','mapgenie_atlas.png')
$Utf8 = New-Object System.Text.UTF8Encoding($true)
$expectedLocale = '1A8FED1DA0923A7C5F557A8ACECBBE797717A759885CB387C126B0946BA4044F'
$locale = Join-Path $Root 'assets\data\native_vi.json'
if ((Get-FileHash -LiteralPath $locale -Algorithm SHA256).Hash -ne $expectedLocale) {
    throw 'Unexpected native_vi.json. Use this exact 7.3 Review source archive.'
}
New-Item -ItemType Directory -Path $OutputDir -Force -ErrorAction Stop | Out-Null
$Run = Join-Path $OutputDir ('build-' + (Get-Date -Format 'yyyyMMdd-HHmmss') + '-' + [guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Path $Run -ErrorAction Stop | Out-Null
$TestNames = @(
    'leonida_native_verify',
    'leonida_wheel_diag_policy_test',
    'leonida_wheel_forward_policy_test',
    'leonida_wheel_diag_win32_test',
    'leonida_mouse_drag_policy_test',
    'leonida_mouse_drag_win32_test',
    'leonida_collectible_pilot_test',
    'leonida_location_sync_test',
    'leonida_treasure_sync_test',
    'leonida_book_count_test',
    'leonida_flamingo_sync_test',
    'leonida_exploration_counts_test',
    'leonida_ahol_count_test'
)
if ($TestedAsi) {
    $Asi = (Resolve-Path -LiteralPath $TestedAsi).Path
    $BuildInfo = @('Binary: publisher-supplied, previously game-tested ASI.',
        'This packaging run did not rebuild or run Windows CTest.',
        'Publisher is responsible for confirming it is the accepted Module 7.2V binary.')
} else {
    # The existing Windows toolchain used for the project is sufficient.
    $CMake = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if (!$CMake) {
        $known = 'E:\VSBuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin'
        if (Test-Path -LiteralPath (Join-Path $known 'cmake.exe')) {
            $env:Path = "$known;$env:Path"
            $CMake = Get-Command cmake.exe -ErrorAction SilentlyContinue
        }
    }
    if (!$CMake) { throw 'CMake not found. Use Visual Studio 2022 Build Tools and CMake.' }
    $CTest = Get-Command ctest.exe -ErrorAction Stop
    $Build = Join-Path $Run 'cmake-build'
    Write-Host '[1/4] Configuring fresh Windows x64 build'
    & $CMake.Source -S $Root -B $Build -G 'Visual Studio 17 2022' -A x64
    if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed' }
    Write-Host '[2/4] Building ASI and 13 test executables'
    $targets = $TestNames + @('LeonidaNativeMap')
    & $CMake.Source --build $Build --config Release --target @targets --parallel
    if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
    Write-Host '[3/4] Running Windows CTest'
    # Confirm exactly the expected Native test suite is registered.
    $listed = & $CTest.Source --test-dir $Build -C Release --show-only=json-v1
    if ($LASTEXITCODE -ne 0) { throw 'Cannot list CTest tests' }
    $tests = ($listed -join "`n") | ConvertFrom-Json
    $actualNames = @($tests.tests | ForEach-Object { $_.name })
    if ($actualNames.Count -ne 13 -or @(Compare-Object $TestNames $actualNames).Count -ne 0) {
        throw 'Unexpected CTest list'
    }
    $log = Join-Path $Run 'windows-ctest.txt'
    & $CTest.Source --test-dir $Build -C Release --output-on-failure --no-tests=error --output-log $log
    if ($LASTEXITCODE -ne 0) { throw 'CTest failed; no release ZIP will be produced' }
    if (!(Select-String -LiteralPath $log -Pattern '100% tests passed, 0 tests failed out of 13' -Quiet)) {
        throw 'Could not confirm 13/13 tests from CTest log'
    }
    $Asi = Join-Path $Build 'Release\LeonidaNativeMap.asi'
    $BuildInfo = @('Binary: MSVC 2022 x64 Release, fresh build from this source archive.',
        'Windows CTest: 13/13 PASS in this packaging run.',
        'Game runtime smoke test of this exact newly built binary is still recommended.')
}
if (!(Test-Path -LiteralPath $Asi -PathType Leaf)) { throw 'Missing ASI' }
# Verify Windows PE x64 DLL format and expected runtime strings, rejecting the supplied old Module 6 ASI.
$bytes = [System.IO.File]::ReadAllBytes($Asi)
if ($bytes.Length -lt 256 -or $bytes[0] -ne 77 -or $bytes[1] -ne 90) { throw 'Not a PE file' }
$pe = [BitConverter]::ToInt32($bytes,60)
if ($pe -lt 64 -or $pe -gt ($bytes.Length - 256)) { throw 'Invalid PE offset' }
if ([BitConverter]::ToUInt32($bytes,$pe) -ne 0x4550 -or
    [BitConverter]::ToUInt16($bytes,$pe+4) -ne 0x8664 -or
    [BitConverter]::ToUInt16($bytes,$pe+24) -ne 0x20b -or
    (([BitConverter]::ToUInt16($bytes,$pe+22) -band 0x2000) -eq 0)) { throw 'ASI must be a Windows x64 PE32+ DLL' }
$binaryText = [System.Text.Encoding]::ASCII.GetString($bytes)
if (!$binaryText.Contains('Initializing LeonidaNativeMap Module 7.2V') -or
    !$binaryText.Contains('FlamingoProbe 7.2V')) {
    throw 'ASI version mismatch. Use the accepted 7.2V runtime or build fresh.'
}
$AsiHash = (Get-FileHash -LiteralPath $Asi -Algorithm SHA256).Hash
$BuildInfo += ('ASI SHA256: ' + $AsiHash)
$BuildInfo += ('Locale SHA256: ' + $expectedLocale)
$BuildInfo += 'PE and version-string checking is not a proof of binary equivalence.'
$BuildInfo += 'Release content: native runtime 7.2V + localization 7.3 Review.'
Write-Host '[4/4] Staging and verifying clean release archive'
Add-Type -AssemblyName System.IO.Compression.FileSystem
function New-NativeReleaseArchive {
    param([bool]$Patch)
    $kind = if ($Patch) { 'Patch' } else { 'Release' }
    $stage = Join-Path $Run ('stage-' + $kind)
    $dataDir = Join-Path $stage 'mods\LeonidaMap\data'
    New-Item -ItemType Directory -Path $dataDir -Force | Out-Null
    Copy-Item -LiteralPath $Asi -Destination (Join-Path $stage 'mods\LeonidaNativeMap.asi')
    $data = if ($Patch) { @('native_vi.json') } else { $DataFiles }
    foreach ($file in $data) {
        Copy-Item -LiteralPath (Join-Path $Root ('assets\data\' + $file)) -Destination $dataDir
    }
    if (!$Patch) {
        $icons = Join-Path $stage 'mods\LeonidaMap\icons'
        New-Item -ItemType Directory -Path $icons | Out-Null
        foreach ($file in $IconFiles) {
            Copy-Item -LiteralPath (Join-Path $Root ('assets\icons\' + $file)) -Destination $icons
        }
    }
    foreach ($file in @('README-INSTALL.txt','CHANGELOG-VI.md','LICENSE')) {
        Copy-Item -LiteralPath (Join-Path $Root $file) -Destination $stage
    }
    $variant = if ($Patch) { 'PATCH: requires matching upstream Native data/icons already installed.' } else { 'FULL: includes the matching base map data/icons.' }
    [IO.File]::WriteAllLines((Join-Path $stage 'BUILD-INFO.txt'),[string[]](@($variant)+$BuildInfo),$Utf8)
    $hashes = @{}
    $manifest = @()
    foreach ($f in (Get-ChildItem -LiteralPath $stage -File -Recurse | Sort-Object FullName)) {
        $relative = $f.FullName.Substring($stage.Length+1).Replace('\','/')
        $hash = (Get-FileHash -LiteralPath $f.FullName -Algorithm SHA256).Hash
        $hashes[$relative] = $hash
        $manifest += "$hash  $relative"
    }
    $manifestPath = Join-Path $stage 'SHA256SUMS.txt'
    [IO.File]::WriteAllLines($manifestPath,[string[]]$manifest,$Utf8)
    $hashes['SHA256SUMS.txt'] = (Get-FileHash -LiteralPath $manifestPath -Algorithm SHA256).Hash
    $zip = Join-Path $Run ("LeonidaNativeMap-$Version-$kind.zip")
    # Expected allow-list only (no config, save, progress, private logs, Standalone, tools, or game files).
    $expected = @('mods/LeonidaNativeMap.asi','README-INSTALL.txt','CHANGELOG-VI.md','LICENSE','BUILD-INFO.txt','SHA256SUMS.txt')
    $expected += @($data | ForEach-Object { 'mods/LeonidaMap/data/' + $_ })
    if (!$Patch) { $expected += @($IconFiles | ForEach-Object { 'mods/LeonidaMap/icons/' + $_ }) }
    if (@(Compare-Object $expected @($hashes.Keys)).Count -ne 0) { throw 'Unexpected staged files' }
    [IO.Compression.ZipFile]::CreateFromDirectory($stage,$zip,[IO.Compression.CompressionLevel]::Optimal,$false)
    $archive = [IO.Compression.ZipFile]::OpenRead($zip)
    try {
        $seen = @{}
        foreach ($entry in $archive.Entries) {
            $key = $entry.FullName.Replace('\','/')
            if (!$hashes.ContainsKey($key) -or $seen.ContainsKey($key)) { throw "Unexpected ZIP entry: $key" }
            $stream = $entry.Open()
            try { $actual = (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash }
            finally { $stream.Dispose() }
            if ($actual -ne $hashes[$key]) { throw "ZIP hash mismatch: $key" }
            $seen[$key] = $true
        }
        if ($seen.Count -ne $expected.Count) { throw 'ZIP missing files' }
    } finally { $archive.Dispose() }
    $zipHash = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash
    [IO.File]::WriteAllText("$zip.sha256.txt","$zipHash  $([IO.Path]::GetFileName($zip))`r`n",$Utf8)
    Write-Host "SUCCESS: $zip" -ForegroundColor Green
    Write-Host "SHA256: $zipHash"
}
# A patch can reuse the assets distributed by upstream, useful for existing installations.
if (!$PatchOnly) { New-NativeReleaseArchive -Patch $false }
New-NativeReleaseArchive -Patch $true
Write-Host "Output folder: $Run"
Write-Host 'No game files were accessed for writing. Upload the ZIP(s) only, not the build/stage folders.'
