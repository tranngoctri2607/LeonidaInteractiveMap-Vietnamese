#requires -Version 5.1
# Compile only Native Map and its 13 tests; do not install or edit the game.
$ErrorActionPreference='Stop'
if([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT){throw 'Windows MSVC x64 required. No payload has been generated.'}
$root=Split-Path -Parent $PSScriptRoot
Import-Module (Join-Path $PSScriptRoot 'PayloadBuilder.psm1') -Force
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
if(!(Test-Path -LiteralPath $vswhere -PathType Leaf)){throw 'Visual Studio 2022 Build Tools (vswhere) required'}
$vs=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if(!$vs){throw 'MSVC x64 required'}
$null=Get-Command cmake -ErrorAction Stop;$null=Get-Command ctest -ErrorAction Stop
$before=Get-LeonidaNativeFingerprint
$tag=[guid]::NewGuid().ToString('N')
$build=Join-Path $root ('build-native-9.5-'+$tag)
$payload=Join-Path $root ('payload-native-9.5-'+$tag)
$tests=@(Get-LeonidaNativeTests)
Write-Host '[1/4] Build Native Map x64 Release'
& cmake -S $root -B $build -G 'Visual Studio 17 2022' -A x64
if($LASTEXITCODE -ne 0){throw 'CMake configure failed'}
& cmake --build $build --config Release --target @tests LeonidaNativeMap --parallel
if($LASTEXITCODE -ne 0){throw 'Native build failed'}
Write-Host '[2/4] CTest – 13 Native tests'
$report=Join-Path $build 'native-ctest.xml'
& ctest --test-dir $build -C Release --output-on-failure --no-tests=error --output-junit $report
if($LASTEXITCODE -ne 0){throw 'CTest failed'}
$ctestEvidence=Get-LeonidaCTestEvidence $report
$names=@($ctestEvidence.Names)
if((Get-LeonidaNativeFingerprint) -cne $before){throw 'Native source changed while building'}
Write-Host '[3/4] Verify Native ASI'
$e=Get-LeonidaAsiEvidence (Join-Path $build 'Release/LeonidaNativeMap.asi')
$null=[IO.Directory]::CreateDirectory($payload)
[IO.File]::Copy($e.Path,(Join-Path $payload 'LeonidaNativeMap.asi'),$false)
[IO.File]::Copy($report,(Join-Path $payload 'native-ctest.xml'),$false)
$receipt=[ordered]@{schema=1;stage='9.5';platform='Windows';architecture='x64';configuration='Release';ctest_passed=$true;ctest_count=13;tests=$names;ctest_report_sha256=$ctestEvidence.Sha256;source_fingerprint=$before;asi_sha256=$e.Sha256;asi_size=$e.Size;created_utc=[DateTime]::UtcNow.ToString('o')}
[IO.File]::WriteAllText((Join-Path $payload 'build-receipt.json'),($receipt|ConvertTo-Json -Depth 5),(New-Object Text.UTF8Encoding($false)))
$null=Get-LeonidaVerifiedPayload $payload
Write-Host '[4/4] Payload ready (no game files changed)'
Write-Host "PayloadFolder: $payload"
