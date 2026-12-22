#requires -Version 5.1
# Module 9.4 PREVIEW ONLY. No execution/copy/apply switch exists.
[CmdletBinding()]
param([string]$LauncherPath,[string[]]$SearchRoot=@(),[string]$ModsFolder,[ValidateRange(0,5)][int]$Depth=3,[ValidateRange(1,5000)][int]$MaxDirectories=2500,[switch]$OnlineLookup,[string]$OnlineVersionHint,[switch]$Interactive,[switch]$Json)
$ErrorActionPreference='Stop'
Import-Module (Join-Path $PSScriptRoot 'InstallerPlanner.psm1') -Force
$argsForPlan=@{LauncherPath=$LauncherPath;SearchRoot=$SearchRoot;ModsFolder=$ModsFolder;Depth=$Depth;MaxDirectories=$MaxDirectories;OnlineLookup=$OnlineLookup;OnlineVersionHint=$OnlineVersionHint}
$p=Get-LeonidaInstallerPlan @argsForPlan
if($Interactive -and !$Json){
    if($p.Status -in @('NeedsLauncherPath','NeedsExplicitLauncher','NeedsLauncherSelection')){
        Write-Host 'Chọn trình khởi chạy VODKA/LARP (chỉ kiểm tra, không cài đặt):'
        $list=@($p.Discovery.Launchers)
        for($i=0;$i -lt $list.Count;$i++){Write-Host ('  '+($i+1)+'. '+$list[$i].Executable)}
        $answer=Read-Host 'Nhập số hoặc đường dẫn vodka.exe/larp.exe, để trống để hủy'
        if($answer){if($answer -match '^\d{1,5}$' -and [int64]$answer -ge 1 -and [int64]$answer -le $list.Count){$argsForPlan.LauncherPath=$list[[int]$answer-1].Executable}else{$argsForPlan.LauncherPath=$answer.Trim('"')};$p=Get-LeonidaInstallerPlan @argsForPlan}
    }
    if($p.Status -eq 'NeedsModsSelection'){
        Write-Host 'Chọn đúng thư mục mods đang được trình khởi chạy sử dụng:'
        for($i=0;$i -lt $p.ModsCandidates.Count;$i++){Write-Host ('  '+($i+1)+'. '+$p.ModsCandidates[$i].Path+' ['+($p.ModsCandidates[$i].Sources -join ', ')+']')}
        $answer=Read-Host 'Nhập số, để trống để hủy'
        if($answer -match '^\d{1,5}$' -and [int64]$answer -ge 1 -and [int64]$answer -le $p.ModsCandidates.Count){$argsForPlan.LauncherPath=$p.Launcher.Executable;$argsForPlan.ModsFolder=$p.ModsCandidates[[int]$answer-1].Path;$p=Get-LeonidaInstallerPlan @argsForPlan}
    }
}
if($Json){$p|ConvertTo-Json -Depth 14}
else {
    Write-Host '[Leonida Native Map – Module 9.4] XEM TRƯỚC BỘ CÀI (CHỈ ĐỌC)' -ForegroundColor Cyan
    if($p.Launcher){Write-Host ('Trình khởi chạy: '+$p.Launcher.Type+' | '+$p.Launcher.Executable)}
    if($p.SelectedMods){Write-Host ('Thư mục mods được đề xuất: '+$p.SelectedMods.Path)}
    if($p.Dependency){Write-Host ('Quyết định ViceHook: '+$p.Dependency.Decision);if($p.Dependency.Existing -and $p.Dependency.Existing.OfficialVersion){Write-Host ('ViceHook đã xác minh: '+$p.Dependency.Existing.OfficialVersion)}}
    Write-Host ('Kết quả: '+$p.Status)
    $actionVi=@{AwaitWindowsBuild='Chờ build ASI Windows';Create='Dự kiến thêm';KeepSame='Giữ nguyên (trùng hash)';PreserveExisting='Bảo toàn bản hiện có';BackupThenReplace='Cần sao lưu trước khi cập nhật';ReviewConflict='Xung đột, không ghi';DisableMenu='Dự kiến sao lưu và vô hiệu hóa menu (.disabled)'}
    foreach($a in $p.Actions){Write-Host ('  '+$actionVi[$a.Action]+' | '+$a.Target)}
    if($p.Status -eq 'PreviewReady'){Write-Host 'Kế hoạch hợp lệ để xem xét. CHƯA cài đặt: còn chờ ASI và cơ chế giao dịch 9.5.' -ForegroundColor Green}
    else {
        $statusVi=@{
            BlockGameRunning='Hãy thoát game và cả launcher rồi chạy lại.'
            NeedsExplicitLauncher='Chưa dò được đầy đủ. Hãy chỉ định chính xác vodka.exe hoặc larp.exe.'
            NeedsLauncherPath='Không tìm thấy launcher. Hãy chỉ định đường dẫn.'
            NeedsLauncherSelection='Tìm thấy nhiều launcher. Hãy chọn đúng một bản game.'
            NeedsModsSelection='Có nhiều thư mục mods khả dĩ. Hãy xác nhận thư mục launcher đang nạp.'
            ReviewConfiguredModsPath='Thư mục mods đã cấu hình không tồn tại. Kiểm tra cấu hình launcher.'
            BlockMultipleHookCandidates='Phát hiện nhiều ViceHook; không chọn hoặc ghi đè tự động.'
            ReviewManualModsPath='Đường dẫn nhập tay không khớp vị trí nạp mod đã phát hiện.'
            BlockOtherNativeMap='Có Native Map trong thư mục nạp khác; giữ nguyên và kiểm tra.'
            BlockDependencyReview='Dependency chưa đủ điều kiện lập kế hoạch. Giữ nguyên mọi DLL.'
            ReviewPayloadConflict='Đích cài có xung đột; không ghi.'
            BlockUnsafeOrUnreadablePath='Đường dẫn hoặc dữ liệu không thể kiểm tra an toàn; không tiếp tục.'
        }
        if($statusVi.ContainsKey($p.Status)){Write-Host ('Cần xử lý trước: '+$statusVi[$p.Status]) -ForegroundColor Yellow}
        Write-Host ('Chi tiết kỹ thuật: '+$p.Reason) -ForegroundColor Yellow
    }
    if($p.RunningProcesses.Count){Write-Host ('Tiến trình game: '+($p.RunningProcesses -join ', ')) -ForegroundColor Yellow}
    foreach($w in $p.Warnings){
        switch -Exact ($w) {
            'Native ASI has not been built for this package; no claim of install readiness.' {$w='Chưa build Native ASI cho gói này; chưa thể cài đặt.'}
            'Standard mods folder is missing. Its creation is only proposed; 9.5 must validate and journal it.' {$w='Chưa có thư mục mods chuẩn. Chỉ đề xuất tạo; Module 9.5 sẽ xác minh và ghi nhật ký.'}
            'LARP variants differ; user must confirm that local DLL/ASI mods are enabled and supported. No proxy loader will be installed.' {$w='Các bản LARP có thể khác nhau. Cần xác nhận hỗ trợ nạp mod DLL/ASI cục bộ; không cài proxy loader.'}
        }
        Write-Host ('Lưu ý: '+$w) -ForegroundColor Yellow
    }
    if($p.Dependency){foreach($w in $p.Dependency.Warnings){Write-Host ('Lưu ý dependency: '+$w) -ForegroundColor Yellow}}
    Write-Host 'Không có file nào trong game được tạo, sửa, xóa hoặc đổi tên.'
}
if($p.Status -eq 'PreviewReady'){exit 0}else{exit 2}
