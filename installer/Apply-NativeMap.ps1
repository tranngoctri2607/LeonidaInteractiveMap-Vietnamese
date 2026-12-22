#requires -Version 5.1
# Module 9.5 – preview by default. No unconditional apply / force switch.
[CmdletBinding(DefaultParameterSetName='Install')]
param(
    [string]$LauncherPath,[string]$ModsFolder,
    [Parameter(ParameterSetName='Install')][string[]]$SearchRoot=@(),
    [Parameter(ParameterSetName='Install')][string]$PayloadFolder,
    [Parameter(ParameterSetName='Install')][switch]$Apply,
    [Parameter(ParameterSetName='Install')][switch]$ApproveAssetUpdates,
    [Parameter(ParameterSetName='Install')][switch]$ApproveCompatibility,
    [Parameter(ParameterSetName='Install')][switch]$OnlineLookup,
    [Parameter(ParameterSetName='Install')][string]$OnlineVersionHint,
    [Parameter(Mandatory=$true,ParameterSetName='Recover')][ValidatePattern('^[0-9a-f]{32}$')][string]$Recover,
    [Parameter(Mandatory=$true,ParameterSetName='Rollback')][ValidatePattern('^[0-9a-f]{32}$')][string]$Rollback,
    [Parameter(Mandatory=$true,ParameterSetName='List')][switch]$ListTransactions,
    [switch]$Json
)
$ErrorActionPreference='Stop'
Import-Module (Join-Path $PSScriptRoot 'InstallerTransaction.psm1') -Force
if($PSCmdlet.ParameterSetName -eq 'List'){
    $items=@(Get-LeonidaTransactionSummaries)
    if($Json){ConvertTo-Json -InputObject $items -Depth 5}
    elseif(!$items.Count){Write-Host 'Chưa có giao dịch.'}
    else{foreach($item in $items){Write-Host ('Mã: '+$item.Id+' | '+$item.State);Write-Host ('  Launcher: '+$item.Launcher);Write-Host ('  Mods: '+$item.Mods);Write-Host ('  Backup: '+$item.Storage);if($item.Reason){Write-Host ('  Chi tiết: '+$item.Reason)}}}
    exit 0
}
if($PSCmdlet.ParameterSetName -in @('Recover','Rollback')){
    if(!$LauncherPath -or !$ModsFolder){throw 'Cần chỉ định chính xác -LauncherPath và -ModsFolder đã được ghi trong giao dịch.'}
    if($Json){throw '-Json chỉ hỗ trợ xem trước; khôi phục cần xác nhận tương tác.'}
    $id=if($Recover){$Recover}else{$Rollback}
    Write-Host "[Module 9.5] XÁC NHẬN KHÔI PHỤC: $id" -ForegroundColor Yellow
    Write-Host "Launcher: $LauncherPath | Mods: $ModsFolder"
    if((Read-Host 'Đóng game/launcher. Gõ KHOI PHUC để xác nhận') -cne 'KHOI PHUC'){Write-Host 'Đã hủy. Không ghi file.';exit 2}
    $mode=if($Recover){'Recover'}else{'Rollback'}
    $r=Invoke-LeonidaTransactionRecovery -TransactionId $id -LauncherPath $LauncherPath -ModsFolder $ModsFolder -Mode $mode -Confirmed
}else{
    if($Apply -and $Json){throw 'Không cho phép -Apply cùng -Json; cần xác nhận tương tác.'}
    $p=Get-LeonidaTransactionPreview -LauncherPath $LauncherPath -SearchRoot $SearchRoot -ModsFolder $ModsFolder -PayloadFolder $PayloadFolder -OnlineLookup:$OnlineLookup -OnlineVersionHint $OnlineVersionHint
    if($Json){$p|ConvertTo-Json -Depth 15;if($p.Status -in @('ReadyForConfirmation','AwaitWindowsBuild')){exit 0}else{exit 2}}
    Write-Host '[Leonida Native Map – Module 9.5] XEM TRƯỚC GIAO DỊCH' -ForegroundColor Cyan
    if($p.Base.Launcher){Write-Host ('Launcher: '+$p.Base.Launcher.Executable)}
    if($p.Base.SelectedMods){Write-Host ('Thư mục mods: '+$p.Base.SelectedMods.Path)}
    if($p.Base.Dependency){Write-Host ('ViceHook: '+$p.Base.Dependency.Decision)}
    Write-Host ('Kết quả: '+$p.Status+' | '+$p.Reason)
    $vi=@{AwaitWindowsBuild='Chờ build ASI';Create='Thêm mới';KeepSame='Giữ nguyên (trùng hash)';PreserveExisting='Bảo toàn';BackupThenReplace='Sao lưu rồi thay thế';ReviewConflict='Xung đột';DisableMenu='Sao lưu và tắt menu (.disabled)'}
    foreach($e in $p.Entries){Write-Host ('  '+$vi[$e.Action]+' | '+$e.Target)}
    if($p.Base.Dependency){foreach($plugin in $p.Base.Dependency.ExistingPlugins){if($plugin.Path -notin @($p.Base.Dependency.MenuDisable|ForEach-Object {$_.Path})){Write-Host ('  Giữ nguyên plugin | '+$plugin.Path)}}}
    if(!$Apply){Write-Host 'CHỈ XEM TRƯỚC. Không ghi file game hoặc tạo giao dịch.';if($p.Status -in @('ReadyForConfirmation','AwaitWindowsBuild')){exit 0}else{exit 2}}
    if(!$p.CanApply){Write-Host 'Không đủ điều kiện cài đặt. Không ghi file.' -ForegroundColor Yellow;exit 2}
    if($p.RequiresAssetApproval -and !$ApproveAssetUpdates){Write-Host 'Có dữ liệu/icon khác hash. Chỉ thêm -ApproveAssetUpdates nếu bạn đồng ý cập nhật sau backup.' -ForegroundColor Yellow;exit 2}
    if($p.RequiresCompatibilityApproval){
        if(!$ApproveCompatibility){Write-Host 'Cần -ApproveCompatibility để chấp nhận đúng danh sách hook/menu và các plugin đã có.' -ForegroundColor Yellow;exit 2}
        if((Read-Host 'Chưa kiểm thử runtime với các mod này. Gõ DONG Y TUONG THICH để xác nhận') -cne 'DONG Y TUONG THICH'){Write-Host 'Đã hủy. Không ghi file.';exit 2}
    }
    Write-Host 'Backup: %LOCALAPPDATA%\LeonidaNativeMap\Installer\Transactions\'
    Write-Host 'Đảm bảo đã đóng game, launcher, và không mở chúng trong lúc cài.' -ForegroundColor Yellow
    if((Read-Host 'Gõ CAI DAT để xác nhận đúng thư mục và danh sách ở trên') -cne 'CAI DAT'){Write-Host 'Đã hủy. Không ghi file.';exit 2}
    $r=Invoke-LeonidaInstallTransaction -LauncherPath $p.Base.Launcher.Executable -ModsFolder $p.Base.SelectedMods.Path -PayloadFolder $PayloadFolder -PlanKey $p.PlanKey -Confirmed -ApproveAssetUpdates:$ApproveAssetUpdates -ApproveCompatibility:$ApproveCompatibility -OnlineLookup:$OnlineLookup -OnlineVersionHint $OnlineVersionHint
}
Write-Host ('Kết quả: '+$r.Status)
Write-Host ('Chi tiết: '+$r.Reason)
if($r.TransactionId){Write-Host ('Mã giao dịch: '+$r.TransactionId)}
if($r.Storage){Write-Host ('Nhật ký/backup: '+$r.Storage)}
Write-Host 'Tương thích trong game: chưa xác minh.'
if($PSCmdlet.ParameterSetName -eq 'Install'){if($r.Status -in @('InstalledVerifiedByHash','AlreadyCurrent')){exit 0}}
elseif($r.Status -in @('RolledBack','AlreadyRolledBack')){exit 0}
exit 2
