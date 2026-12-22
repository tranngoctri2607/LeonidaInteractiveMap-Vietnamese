#requires -Version 5.1
[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$ModsFolder,[string[]]$OtherLoadDirectories=@(),[switch]$OnlineLookup,[string]$OnlineVersionHint,[switch]$Json)
$ErrorActionPreference='Stop'
Import-Module (Join-Path $PSScriptRoot 'DependencyManager.psm1') -Force
$p=Get-LeonidaDependencyPlan -ModsFolder $ModsFolder -OtherLoadDirectories $OtherLoadDirectories -OnlineLookup:$OnlineLookup -OnlineVersionHint $OnlineVersionHint
$messages=@{
    PlanReplaceBundled='Đề xuất sao lưu và thay ViceHook cũ hoặc không hợp lệ sau xác nhận riêng.'
    ReviewMenuOutsideTarget='Menu nghi ngờ nằm ngoài thư mục mods đã chọn. Dừng.'
    ReviewDisabledMenuCollision='Đã có file .disabled cùng tên. Không ghi đè.'
    PlanInstallBundled='Chưa thấy ViceHook. Đề xuất cài bản 0.29.2 đi kèm sau khi xác nhận.'
    KeepOfficialSame='Đã có đúng ViceHook chính thức. Giữ nguyên DLL.'
    KeepOfficialNewer='Đã có ViceHook chính thức mới hơn. Giữ nguyên DLL, tuyệt đối không hạ cấp.'
    ReviewOlderOfficial='ViceHook chính thức cũ hơn. Cần xác nhận và phương án sao lưu trước khi nâng cấp.'
    ReviewUnknownHook='Chưa xác định được nguồn gốc ViceHook. Giữ nguyên, không ghi đè.'
    ReviewMissingWithPlugins='Chưa thấy ViceHook nhưng có plugin khác. Cần xem xét trước khi cài.'
    ReviewMissingApis='DLL thiếu API quan sát được của Native Map. Giữ nguyên, cần kiểm tra.'
    ReviewGameBuild='Manifest không liệt kê game build mục tiêu. Giữ nguyên DLL.'
    ReviewMenuMismatch='ViceMenu không rõ phiên bản hoặc khác phiên bản ViceHook. Không thay thế.'
    BlockInvalidPackage='Gói dependency không đúng checksum hoặc metadata. Dừng.'
    BlockInspectionFailed='Không thể kiểm tra thư mục được chỉ định. Dừng.'
    BlockInspectionIncomplete='Không đọc được đầy đủ file cần kiểm tra. Dừng.'
    BlockMultipleHooks='Có nhiều ViceHook hoặc DLL nghi là hook. Dừng để tránh xung đột.'
    BlockStandaloneActive='Phát hiện Standalone Map đang bật. Dừng, không can thiệp.'
    BlockDisabledHook='ViceHook đã bị tắt. Không tự kích hoạt.'
    BlockHookOutsideTarget='ViceHook nằm ngoài mods đã chọn hoặc đã đổi tên. Cần xác định đúng thư mục nạp.'
    BlockInvalidExistingHook='DLL hiện có không hợp lệ hoặc không phải x64. Giữ nguyên.'
}
if ($Json) { $p | ConvertTo-Json -Depth 10 }
else {
    Write-Host "[Leonida Native Map – Module 9.3] KIỂM TRA CHỈ ĐỌC" -ForegroundColor Cyan
    Write-Host $messages[$p.Decision]
    Write-Host ('Mã kết quả: '+$p.Decision)
    Write-Host ('ViceHook đi kèm: '+$p.BundleVersion)
    foreach ($dir in $p.CheckedDirectories) { Write-Host ('Đã kiểm tra: '+$dir) }
    if ($null -ne $p.Existing) {
        if ($p.Existing.OfficialVersion) {Write-Host ('Phiên bản xác minh: '+$p.Existing.OfficialVersion)} else {Write-Host 'Phiên bản: chưa xác minh'}
        Write-Host ('SHA-256: '+$p.Existing.Sha256)
        Write-Host ('API quan sát được: '+(17-$p.MissingApis.Count)+'/17')
    }
    foreach($plugin in $p.ExistingPlugins){Write-Host ('Plugin có sẵn: '+$plugin.Path)}
    foreach($menu in $p.MenuDisable){Write-Host ('Đề xuất vô hiệu hóa (cần xác nhận): '+$menu.Path)}
    foreach ($w in $p.Warnings) { Write-Host ('Cảnh báo: '+$w) -ForegroundColor Yellow }
    Write-Host 'Chưa xác minh tương thích trong game. Không có file nào bị cài, sửa, xóa hoặc đổi tên.'
}
if ($p.CanProceedToInstallerPlanning) { exit 0 } else { exit 2 }
