LEONIDA NATIVE MAP v1.0.1 – VIETNAMESE EDITION
ALL-IN-ONE – Windows x64 • 21/12/2026
========================================================

ĐIỀU KIỆN TRƯỚC KHI CÀI

- Bạn cần môi trường game/port đã có VODKA hoặc LARP hỗ trợ mod DLL/ASI.
- Không cần Visual Studio, CMake, Python hay biên dịch source.
- Đã nghiệm thu trên VODKA 0.7.7 với ViceHook 0.14.2: Module 9.5,
  ASI có trong gói này, 13 CTest, runtime 8/8 và rollback khớp hash.
- Module 9.6: bộ kiểm thử Windows 21 PASS, 2 fixture tùy chọn SKIP;
  người dùng xác nhận cài đặt, runtime và rollback trên VODKA thành công.
- LARP: nhận diện dựa trên thư mục/launcher; chưa nghiệm thu runtime.
  Chỉ tiếp tục nếu phiên bản của bạn thực sự hỗ trợ DLL/ASI cục bộ.
- v1.0.1 giữ nguyên ASI đã nghiệm thu. Không cam kết tương thích
  mọi port/build; chỉ dùng trong chế độ chơi đơn.
- Đóng hoàn toàn game và launcher, không chạy chúng trong lúc cài hoặc
  khôi phục. Không cần quyền admin nếu thư mục game có quyền ghi bình thường.

CÀI ĐẶT

1. Giải nén TOÀN BỘ ZIP vào thư mục riêng ngoài game, ví dụ
   Downloads\LeonidaNativeMap-v1.0.1-VI-All-in-One.
   Đừng chạy trực tiếp trong trình xem ZIP, không copy cả gói vào mods.
2. Nhấp đúp PREVIEW.bat để xem trước. Không tạo giao dịch, không ghi game.
3. Nhấp đúp INSTALL.bat. Bộ cài dò VODKA/LARP trong các thư mục phổ biến.
   Nếu không tìm thấy hoặc có nhiều bản game, chọn đúng đường dẫn
   vodka.exe/larp.exe hoặc nhập đường dẫn đầy đủ. Chọn một thư mục mods
   đang được launcher nạp nếu có nhiều lựa chọn.
4. Kiểm tra đường dẫn launcher, thư mục mods, ViceHook và danh sách file.
   Gõ CAI DAT (chữ hoa, không dấu) để xác nhận.
   Nếu dữ liệu/icon cũ khác hash, bộ cài hỏi riêng CAP NHAT DU LIEU.
   Nếu chưa muốn thay dữ liệu hiện có, nhấn Enter để hủy toàn bộ cài đặt.
   Với LARP, cần xác nhận TIEP TUC LARP trước do chưa thử runtime.
5. Chỉ mở game sau thông báo InstalledVerifiedByHash hoặc AlreadyCurrent.
   InstalledVerifiedByHash chỉ xác nhận toàn vẹn file sau cài, không phải
   chứng nhận tương thích runtime. Kiểm tra map, tiến độ, các mod đang dùng.
6. Vào game, nhấn M mở bản đồ, N mở menu, chọn VI/Tiếng Việt.
   Nếu marker bị ẩn, nhấn O để bật.

VICEHOOK

Gói chứa ViceHook 0.14.2 chính thức, nguyên byte, license/NOTICE đầy đủ.
Nếu máy đã có đúng bản chính thức cùng phiên bản hoặc bản mới hơn được
catalog xác minh, đủ API quan sát và không có xung đột, giữ nguyên DLL.
Nếu chưa có và môi trường phù hợp, cài bản ghim 0.14.2. Hook cũ, chưa
xác minh, thiếu API, nhiều hook hay xung đột mod: dừng để kiểm tra, không
ép hạ cấp hay tự sửa. Bản ghim không phải bản mới nhất và không phải
phiên bản tối thiểu tuyệt đối. Không kèm ViceMenu, proxy loader, SDK hay
game; không tự tải hay cập nhật qua Internet. Nếu phiên bản mới không có
trong catalog, cần kiểm tra thêm (không thay DLL thủ công để ép cài).

DỮ LIỆU ĐƯỢC BẢO TOÀN

Không ghi đè progress.json, INI, calibration hiện có, ViceMenu hoặc mod
khác. File trùng hash giữ nguyên. Chỉ cập nhật ASI hoặc dữ liệu/icon
đã đồng ý sau sao lưu. Không cài hay thay Standalone Map. Nếu đang chạy
Standalone Map, bộ cài chặn thay vì tự gỡ.

KHÔI PHỤC

- Nhấp đúp ROLLBACK.bat. Chọn đúng ID giao dịch; xem launcher, mods, backup.
  Gõ KHOI PHUC (chữ hoa) để xác nhận. Giao dịch đã commit sẽ rollback;
  giao dịch dang dở sẽ recover.
- Nhật ký và backup nằm ngoài game:
  %LOCALAPPDATA%\LeonidaNativeMap\Installer\Transactions\<ID>
- Nếu cài thất bại thông thường, bộ cài tự rollback khi an toàn. Nếu máy
  hoặc tiến trình bị tắt, lần sau dùng ROLLBACK.bat sau khi đóng các phiên
  bộ cài khác. Không tự xóa backup/nhật ký hoặc sửa file giao dịch.
- Nếu file đã đổi bởi chương trình/người dùng khác, backup hỏng, có mod
  mới phụ thuộc hook, hoặc thứ tự giao dịch không an toàn, dừng để kiểm tra.
  Tạo một bản backup độc lập trước lần cài đầu tiên. Journal không đảm bảo
  phục hồi nếu thiết bị lưu trữ hỏng; không cam kết mọi ACL/timestamp.
- Rollback chỉ khôi phục thay đổi của giao dịch, không phải gỡ toàn bộ
  Native Map hay xóa progress.

KHI CÓ LỖI

Giữ lại log cửa sổ và ID giao dịch, gửi cho người phát triển.
Không bỏ qua cảnh báo bảo mật hoặc ép cài khi hash sai.
Windows PowerShell 5.1 được dùng với ExecutionPolicy Bypass chỉ cho tiến
trình chạy bộ cài; không đổi cài đặt chính sách hệ thống hoặc tắt bảo vệ.
SHA256SUMS.txt cung cấp checksum gói; manifest ràng buộc payload đã
nghiệm thu. Đây là xác minh toàn vẹn, không phải chữ ký số.

GIẤY PHÉP VÀ NGUỒN

Xem LICENSE, CREDITS-VI.txt và third_party/vicehook/LICENSE, NOTICE.md.
Trang dự án: https://github.com/tranngoctri2607/LeonidaInteractiveMap-Vietnamese
Không cung cấp game hoặc launcher; dự án độc lập, không liên kết với
Rockstar Games, MapGenie, Gamersky, VODKA, LARP hoặc ViceHook upstream.
