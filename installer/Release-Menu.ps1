#requires -Version 5.1
# Module 9.6 – Native-only end-user release entry point.
[CmdletBinding()]
param(
    [ValidateSet('Install','Preview','Rollback')][string]$Mode='Preview',
    [string]$LauncherPath,[string]$ModsFolder,[string[]]$SearchRoot=@(),
    [ValidatePattern('^[0-9a-f]{32}$')][string]$TransactionId,
    [switch]$Json
)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
Import-Module (Join-Path $PSScriptRoot 'InstallerTransaction.psm1') -Force
function Choose-Number($prompt,[int]$count){
    $answer=Read-Host $prompt
    if($answer -match '^\d{1,5}$' -and [int]$answer -ge 1 -and [int]$answer -le $count){return ([int]$answer-1)}
    return -1
}
function Show-Result($r){
    Write-Host ('Kết quả: '+$r.Status)
    Write-Host ('Chi tiết: '+$r.Reason)
    if($r.TransactionId){Write-Host ('Mã giao dịch: '+$r.TransactionId)}
    if($r.Storage){Write-Host ('Nhật ký/backup: '+$r.Storage)}
    Write-Host 'Tương thích runtime của giao dịch này: chưa kiểm tra trong game.'
}
function Show-Plan($p){
    Write-Host '[Leonida Native Map v1.0.2] KẾ HOẠCH CÀI ĐẶT (CHƯA GHI FILE)' -ForegroundColor Cyan
    if($p.Base.Launcher){Write-Host ('Launcher: '+$p.Base.Launcher.Type+' | '+$p.Base.Launcher.Executable)}
    if($p.Base.SelectedMods){Write-Host ('Thư mục mods: '+$p.Base.SelectedMods.Path)}
    if($p.Base.Dependency){Write-Host ('ViceHook: '+$p.Base.Dependency.Decision)}
    if($p.Base.Dependency -and $p.Base.Dependency.Existing -and $p.Base.Dependency.Existing.OfficialVersion){Write-Host ('ViceHook hiện tại: '+$p.Base.Dependency.Existing.OfficialVersion)}
    if($p.Base.Dependency -and $p.Base.Dependency.Decision -eq 'PlanReplaceBundled'){Write-Host 'Sẽ thay ViceHook.dll bằng 0.29.2 chỉ nếu đồng ý; bản hiện tại cũ hoặc không hợp lệ.' -ForegroundColor Yellow}
    Write-Host ('Kết quả: '+$p.Status)
    $actions=@{AwaitWindowsBuild='Chờ ASI';Create='Thêm mới';KeepSame='Giữ nguyên (trùng hash)';PreserveExisting='Bảo toàn';BackupThenReplace='Sao lưu rồi thay thế';ReviewConflict='Xung đột';DisableMenu='Sao lưu và tắt menu (đổi đuôi .disabled)'}
    foreach($e in $p.Entries){
        $name=if($e.Action -eq 'DisableMenu'){$e.Target+' -> '+$e.Target+'.disabled'}else{$e.Target}
        Write-Host ('  '+$actions[$e.Action]+' | '+$name)
        if($e.Action -eq 'DisableMenu' -or ($e.Target -eq 'ViceHook.dll' -and $e.Action -eq 'BackupThenReplace')){Write-Host ('    SHA256 cũ: '+$e.OldHash)}
    }
    if($p.Base.Dependency){foreach($plugin in $p.Base.Dependency.ExistingPlugins){if($plugin.Path -notin @($p.Base.Dependency.MenuDisable|ForEach-Object {$_.Path})){Write-Host ('  Giữ nguyên plugin | '+$plugin.Path)}}}
    $states=@{
        NeedsLauncherPath='Chưa tìm thấy VODKA/LARP.'
        NeedsExplicitLauncher='Dò tìm chưa đầy đủ. Cần chỉ định launcher.'
        NeedsLauncherSelection='Có nhiều launcher. Hãy chọn đúng game.'
        NeedsModsSelection='Có nhiều thư mục mods. Hãy chọn nơi launcher đang nạp.'
        BlockGameRunning='Hãy đóng game và launcher.'
        BlockDependencyReview='ViceHook hoặc plugin chưa đủ điều kiện an toàn. Không tự đổi DLL.'
        BlockMultipleHookCandidates='Có nhiều bản ViceHook. Không tự chọn hoặc ghi đè.'
        BlockOtherNativeMap='Có bản Native Map ở thư mục khác. Cần kiểm tra.'
        BlockInvalidPayload='Payload không khớp gói phát hành. Hãy giải nén lại ZIP chính thức.'
        AwaitWindowsBuild='Thiếu payload phát hành.'
        ReviewConfiguredModsPath='Thư mục mods đã cấu hình chưa hợp lệ.'
        ReviewManualModsPath='Đường dẫn mods không khớp vị trí launcher.'
        ReviewPayloadConflict='Xung đột file đích.'
        BlockUnsafeOrUnreadablePath='Không kiểm tra an toàn được đường dẫn.'
    }
    if($states.ContainsKey($p.Status)){Write-Host $states[$p.Status] -ForegroundColor Yellow}
    if(!$p.CanApply){Write-Host ('Chi tiết: '+$p.Reason) -ForegroundColor Yellow}
    if($p.RequiresCompatibilityApproval){Write-Host 'Cần xác nhận DONG Y TUONG THICH trước khi cài.' -ForegroundColor Yellow}
    foreach($w in $p.Base.Warnings){
        if($w -notmatch 'Native ASI has not been built|Stage|not built for this package'){Write-Host ('Lưu ý: '+$w) -ForegroundColor Yellow}
    }
    if($p.Base.Dependency){foreach($w in $p.Base.Dependency.Warnings){Write-Host ('Lưu ý dependency: '+$w) -ForegroundColor Yellow}}
}
try{
    if($Mode -eq 'Rollback'){
        $records=@(Get-LeonidaTransactionSummaries)
        if($Json){ConvertTo-Json -InputObject $records -Depth 6;exit 0}
        Write-Host '[Leonida Native Map v1.0.2] KHÔI PHỤC GIAO DỊCH' -ForegroundColor Cyan
        if(!$records.Count){Write-Host 'Chưa có giao dịch.';exit 0}
        foreach($r in $records){Write-Host ($r.Id+' | '+$r.State+' | '+$r.Mods)}
        $eligible=@($records|Where-Object {$_.State -in @('Committed','RecoveryRequiredOrActive')})
        if(!$eligible.Count){Write-Host 'Không có giao dịch có thể khôi phục tự động.';exit 0}
        if($TransactionId){$choice=@($eligible|Where-Object {$_.Id -ceq $TransactionId});if($choice.Count -ne 1){throw 'Mã giao dịch không đủ điều kiện khôi phục'};$chosen=$choice[0]}
        else{
            for($i=0;$i -lt $eligible.Count;$i++){Write-Host ('  '+($i+1)+'. '+$eligible[$i].Id+' | '+$eligible[$i].State+' | '+$eligible[$i].Mods)}
            $i=Choose-Number 'Chọn giao dịch (hoặc Enter để hủy)' $eligible.Count
            if($i -lt 0){Write-Host 'Đã hủy. Không ghi file.';exit 2}
            $chosen=$eligible[$i]
        }
        $modeName=if($chosen.State -eq 'Committed'){'Rollback'}else{'Recover'}
        Write-Host ('Mã: '+$chosen.Id+' | '+$modeName) -ForegroundColor Yellow
        Write-Host ('Launcher: '+$chosen.Launcher)
        Write-Host ('Mods: '+$chosen.Mods)
        Write-Host ('Backup: '+$chosen.Storage)
        Write-Host 'Đóng game, launcher và các instance bộ cài khác. Không gỡ mod bằng tay khi có giao dịch dang dở.'
        if((Read-Host 'Gõ KHOI PHUC để xác nhận') -cne 'KHOI PHUC'){Write-Host 'Đã hủy. Không ghi file.';exit 2}
        $r=Invoke-LeonidaTransactionRecovery -TransactionId $chosen.Id -LauncherPath $chosen.Launcher -ModsFolder $chosen.Mods -Mode $modeName -Confirmed
        Show-Result $r
        if($r.Status -in @('RolledBack','AlreadyRolledBack')){exit 0};exit 2
    }
    if($Mode -eq 'Install' -and $Json){throw 'Chỉ -Mode Preview hỗ trợ JSON cho cài đặt; cần xác nhận tương tác.'}
    if(!(Test-Path -LiteralPath (Join-Path $root 'release-manifest.json') -PathType Leaf)){throw 'Thiếu release-manifest.json. Hãy chạy từ ZIP All-in-One đã giải nén.'}
    $payload=Join-Path $root 'payload'
    $argsPlan=@{LauncherPath=$LauncherPath;ModsFolder=$ModsFolder;SearchRoot=$SearchRoot;PayloadFolder=$payload}
    $p=Get-LeonidaTransactionPreview @argsPlan
    if($Json){$p|ConvertTo-Json -Depth 15;if($p.CanApply){exit 0};exit 2}
    # Bounded interactive selection; explicit executable required if discovery is incomplete.
    for($attempt=0;$attempt -lt 4;$attempt++){
        if($p.Status -in @('NeedsLauncherPath','NeedsExplicitLauncher','NeedsLauncherSelection')){
            Write-Host 'Chọn đúng trình khởi chạy game. Không cài vào nhiều bản game.'
            $list=@($p.Base.Discovery.Launchers)
            for($i=0;$i -lt $list.Count;$i++){Write-Host ('  '+($i+1)+'. '+$list[$i].Executable)}
            $answer=Read-Host 'Nhập số hoặc đường dẫn vodka.exe/larp.exe (Enter để hủy)'
            if(!$answer){Write-Host 'Đã hủy. Không ghi file.';exit 2}
            if($answer -match '^\d{1,5}$' -and [int]$answer -ge 1 -and [int]$answer -le $list.Count){$argsPlan.LauncherPath=$list[[int]$answer-1].Executable}else{$argsPlan.LauncherPath=$answer.Trim('"')}
            $argsPlan.ModsFolder=''
            $p=Get-LeonidaTransactionPreview @argsPlan
        }elseif($p.Status -eq 'NeedsModsSelection'){
            $list=@($p.Base.ModsCandidates)
            for($i=0;$i -lt $list.Count;$i++){Write-Host ('  '+($i+1)+'. '+$list[$i].Path+' | '+($list[$i].Sources -join ', '))}
            $i=Choose-Number 'Chọn đúng thư mục mods (Enter để hủy)' $list.Count
            if($i -lt 0){Write-Host 'Đã hủy. Không ghi file.';exit 2}
            $argsPlan.LauncherPath=$p.Base.Launcher.Executable;$argsPlan.ModsFolder=$list[$i].Path
            $p=Get-LeonidaTransactionPreview @argsPlan
        }else{break}
    }
    Show-Plan $p
    if($Mode -eq 'Preview'){Write-Host 'CHỈ XEM TRƯỚC. Không tạo giao dịch hoặc ghi file game.';if($p.CanApply){exit 0};exit 2}
    if(!$p.CanApply){Write-Host 'Không đủ điều kiện cài đặt. Không ghi file game.';exit 2}
    if($p.Base.Launcher.Type -eq 'LARP'){
        Write-Host 'LARP chưa được nghiệm thu runtime. Hãy xác nhận bản LARP của bạn hỗ trợ nạp DLL/ASI cục bộ.' -ForegroundColor Yellow
        if((Read-Host 'Gõ TIEP TUC LARP nếu đồng ý thử nghiệm') -cne 'TIEP TUC LARP'){Write-Host 'Đã hủy. Không ghi file.';exit 2}
    }
    $approveCompat=$false
    if($p.RequiresCompatibilityApproval){
        Write-Host 'CẢNH BÁO TƯƠNG THÍCH: giữ nguyên mod thông thường. Chỉ các menu được liệt kê sẽ đổi tên thành .disabled; không xóa chúng.' -ForegroundColor Yellow
        Write-Host 'Tên menu/trainer chỉ là dấu hiệu nhận diện, không chứng minh xung đột. Kiểm tra đúng từng file. Hook cũ hoặc không hợp lệ sẽ được sao lưu nếu có trong kế hoạch; hook x64 chưa xác minh sẽ được giữ nguyên và chặn cài. Thay hook có thể ảnh hưởng mod phụ thuộc hook đó.' -ForegroundColor Yellow
        Write-Host 'Chưa thử các tổ hợp mod này trong game. Có thể dùng ROLLBACK.bat để khôi phục nếu không có thay đổi bên ngoài.'
        if((Read-Host 'Gõ DONG Y TUONG THICH để chấp nhận đúng danh sách hoặc Enter để hủy') -cne 'DONG Y TUONG THICH'){Write-Host 'Đã hủy. Không ghi file.';exit 2}
        $approveCompat=$true
    }
    $approveAssets=$false
    if($p.RequiresAssetApproval){
        Write-Host 'Một số dữ liệu/icon hiện có khác hash. Cập nhật sẽ sao lưu trước khi thay thế; calibration, progress và INI luôn bảo toàn.' -ForegroundColor Yellow
        if((Read-Host 'Gõ CAP NHAT DU LIEU nếu đồng ý thay các file dữ liệu/icon được liệt kê') -cne 'CAP NHAT DU LIEU'){Write-Host 'Đã hủy. Không ghi file.';exit 2}
        $approveAssets=$true
    }
    Write-Host 'Đóng game và launcher trong suốt quá trình cài. Backup nằm ngoài thư mục mods.'
    Write-Host 'Backup: %LOCALAPPDATA%\LeonidaNativeMap\Installer\Transactions\'
    if((Read-Host 'Gõ CAI DAT để xác nhận') -cne 'CAI DAT'){Write-Host 'Đã hủy. Không ghi file.';exit 2}
    $r=Invoke-LeonidaInstallTransaction -LauncherPath $p.Base.Launcher.Executable -ModsFolder $p.Base.SelectedMods.Path -PayloadFolder $payload -PlanKey $p.PlanKey -Confirmed -ApproveAssetUpdates:$approveAssets -ApproveCompatibility:$approveCompat
    Show-Result $r
    if($r.Status -in @('InstalledVerifiedByHash','AlreadyCurrent')){exit 0}
    exit 2
}catch{Write-Host ('Đã dừng: '+$_.Exception.Message) -ForegroundColor Red;Write-Host 'Nếu có giao dịch dang dở, đóng game và dùng ROLLBACK.bat để kiểm tra nhật ký. Không tự xóa backup.';exit 2}
