#requires -Version 5.1
# Only tests validation helpers against inert temporary inputs. Does not fabricate or install a valid Native build.
$ErrorActionPreference='Stop'
$root=Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Import-Module (Join-Path $root 'installer/PayloadBuilder.psm1') -Force
$tmp=Join-Path ([IO.Path]::GetTempPath()) ('Leonida95-payload-'+[guid]::NewGuid().ToString('N'))
$null=[IO.Directory]::CreateDirectory($tmp)
$script:passed=0
function Pass($name){$script:passed++;Write-Host "PASS $name"}
function MustFail($name,[scriptblock]$run,$pattern){
    $err=$null;try{& $run|Out-Null}catch{$err=$_.Exception.Message}
    if(!$err -or $err -notmatch $pattern){throw "Unexpected result: $name | $err"}
    Pass $name
}
function Put($path,$text){[IO.File]::WriteAllText($path,$text,(New-Object Text.UTF8Encoding($false)))}
try {
    $tests=@(Get-LeonidaNativeTests);$fingerprint=Get-LeonidaNativeFingerprint
    if($tests.Count -ne 13 -or $fingerprint -cnotmatch '^[0-9a-f]{64}$' -or (Get-LeonidaNativeFingerprint) -cne $fingerprint){throw 'Fingerprint or tests invalid'}
    Pass 'deterministic source fingerprint and 13 native test names'
    MustFail 'no receipt' {Get-LeonidaVerifiedPayload $tmp} 'receipt missing'
    $xml=Join-Path $tmp 'native-ctest.xml'
    $good='<testsuite>'+ (($tests|ForEach-Object {'<testcase name="'+$_+'" status="run"/>'}) -join '')+'</testsuite>'
    Put $xml $good
    $ev=Get-LeonidaCTestEvidence $xml
    if($ev.Names.Count -ne 13){throw 'Unexpected report evidence'}
    Pass '13 synthetic test report names accepted by report parser only'
    Put $xml $good.Replace('status="run"/>','status="run"><failure/></testcase>')
    MustFail 'failed CTest report rejected' {Get-LeonidaCTestEvidence $xml} 'CTest successes'
    Put $xml ($good.Replace($tests[0],'wrong-test'))
    MustFail 'wrong CTest names rejected' {Get-LeonidaCTestEvidence $xml} 'Unexpected CTest report names'
    Put $xml '<!DOCTYPE x [<!ENTITY sample SYSTEM "file:///no-such-file">]><x>&sample;</x>'
    MustFail 'DTD/external entity rejected' {Get-LeonidaCTestEvidence $xml} 'DTD'
    Put $xml $good
    # Genuine bundled ViceHook is used solely as a PE parser example, NOT as a Native ASI payload.
    $pe=Get-LeonidaAsiEvidence (Join-Path $root 'third_party/vicehook/ViceHook.dll')
    if($pe.Sha256 -cne '46392d8109bb86ebf2135725b2ad0a5aefc13c855d362841b74a8f68cbeb6db0'){throw 'PE parser reference hash mismatch'}
    Pass 'verified genuine x64 DLL format parser'
    $asi=Join-Path $tmp 'LeonidaNativeMap.asi'
    $bytes=[IO.File]::ReadAllBytes((Join-Path $root 'third_party/vicehook/ViceHook.dll'));$o=[BitConverter]::ToInt32($bytes,60);$bytes[$o+4]=0x4c;$bytes[$o+5]=0x01
    [IO.File]::WriteAllBytes($asi,$bytes)
    MustFail 'x86/wrong architecture rejected' {Get-LeonidaAsiEvidence $asi} 'x64'
    $receipt=Join-Path $tmp 'build-receipt.json'
    $r=[ordered]@{schema=1;stage='9.5';platform='Windows';architecture='x64';configuration='Release';ctest_passed=$true;ctest_count=13;tests=$tests;ctest_report_sha256=$ev.Sha256;source_fingerprint=('0'*64);asi_sha256=('0'*64);asi_size=12}
    Put $receipt ($r|ConvertTo-Json -Depth 5)
    MustFail 'wrong source receipt blocked' {Get-LeonidaVerifiedPayload $tmp} 'source'
    $r.source_fingerprint=$fingerprint;$r.ctest_report_sha256=('0'*64);Put $receipt ($r|ConvertTo-Json -Depth 5)
    MustFail 'CTest report hash mismatch blocked' {Get-LeonidaVerifiedPayload $tmp} 'CTest report does not match'
    $r.ctest_report_sha256=$ev.Sha256;Put $receipt ($r|ConvertTo-Json -Depth 5)
    MustFail 'wrong architecture even with matching report blocked' {Get-LeonidaVerifiedPayload $tmp} 'x64'
    # A genuine x64 DLL used as a parser sample, with deliberately incorrect receipt hash.
    [IO.File]::Copy((Join-Path $root 'third_party/vicehook/ViceHook.dll'),$asi,$true)
    MustFail 'ASI byte/hash mismatch blocked' {Get-LeonidaVerifiedPayload $tmp} 'ASI does not match'
    Write-Host "RESULT: $script:passed PASS; 0 SKIP; zero failures."
}finally{Remove-Item -LiteralPath $tmp -Recurse -Force}
