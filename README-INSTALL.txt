LEONIDA NATIVE MAP — VIETNAMESE EDITION v1.0.0
Bản Việt hóa và cải tiến cộng đồng dành cho GTA VI PC
Runtime 7.2V | Dữ liệu Việt hóa 7.3 Review

================================================================
CHỌN HƯỚNG DẪN PHÙ HỢP VỚI BẠN
================================================================

- Chưa từng cài LeonidaInteractiveMap: làm theo PHẦN 1.
- Đang dùng LeonidaInteractiveMap (bản gốc hoặc bản Việt hóa cũ):
  làm theo PHẦN 2 để giữ lại các điểm đã đánh dấu.

Yêu cầu chung: Windows x64, bàn phím và chuột, ViceHook và trình
nạp ASI đã được cài đặt và hoạt động trong game.

Môi trường đã thử nghiệm: VODKA 0.7.7, ViceHook 0.14.2,
game build 1794606036 (1.0.2.1). Các phiên bản khác chưa được
xác minh. Chỉ sử dụng trong chế độ chơi đơn.

Không cần cài Visual Studio, CMake hay chạy lệnh build.
Gói mod không bao gồm game, ViceHook hoặc trình nạp ASI.

================================================================
PHẦN 1 — DÀNH CHO NGƯỜI CHƯA CÀI INTERACTIVEMAP
================================================================

BƯỚC 1: TẢI MOD

Tải file LeonidaNativeMap-v1.0.0-VI-Release.zip.
Đây là bản đầy đủ, có sẵn ASI, dữ liệu bản đồ và biểu tượng.
Không tải bản Patch nếu chưa cài InteractiveMap.

BƯỚC 2: GIẢI NÉN VÀ CÀI ĐẶT

1. Thoát hoàn toàn GTA VI.
2. Giải nén file ZIP vừa tải.
3. Mở thư mục mods bên trong thư mục vừa giải nén.
4. Sao chép hai mục sau:
     LeonidaNativeMap.asi
     LeonidaMap (toàn bộ thư mục)
5. Dán vào thư mục mods của game đang sử dụng ViceHook.
   Ví dụ: [Thư mục VODKA]\mods

Cấu trúc đúng sau khi cài:

    mods/
    |-- ViceHook.dll                 (đã cài sẵn)
    |-- LeonidaNativeMap.asi
    |-- LeonidaMap/
        |-- data/
        |   |-- calibration.json
        |   |-- gamersky.json
        |   |-- mapgenie.json
        |   |-- native_vi.json
        |-- icons/
            |-- gamersky_atlas.png
            |-- mapgenie_atlas.png

Lưu ý: Không sao chép cả thư mục mods vào thư mục mods của game
để tránh tạo đường dẫn mods\mods. Không xóa hoặc thay thế mod khác.
File progress.json và LeonidaNativeMap.ini có thể được mod tạo
trong quá trình sử dụng.

BƯỚC 3: MỞ MOD TRONG GAME

1. Khởi động GTA VI.
2. Nhấn M (hoặc phím mở bản đồ của game) để mở bản đồ gốc.
3. Nhấn N để mở menu mod.
4. Chọn VI/Tiếng Việt tại nút ngôn ngữ hoặc trong Cài đặt.
5. Chọn nguồn bản đồ và các danh mục muốn hiển thị.

Nếu marker đang bị ẩn, nhấn O để bật lại.
Xem bảng phím tắt và cách sử dụng chung ở cuối tài liệu.

================================================================
PHẦN 2 — DÀNH CHO NGƯỜI ĐANG SỬ DỤNG INTERACTIVEMAP
================================================================

BƯỚC 1: CHỌN GÓI CẬP NHẬT

Tải LeonidaNativeMap-v1.0.0-VI-Patch.zip nếu bạn đã cài dữ liệu
và biểu tượng của LeonidaInteractiveMap gốc tương thích.

Patch chỉ thay hai file dùng để chạy mod:
    mods\LeonidaNativeMap.asi
    mods\LeonidaMap\data\native_vi.json

Nếu bạn không rõ bản đang dùng, thiếu dữ liệu hoặc bộ dữ liệu đã
bị thay đổi, nên dùng Release.zip (bản đầy đủ) với đúng dữ liệu
đi kèm. Vẫn thực hiện sao lưu và giữ tiến độ theo các bước dưới.

BƯỚC 2: SAO LƯU BẢN CŨ

1. Thoát hoàn toàn GTA VI.
2. Mở thư mục mods của game.
3. Sao chép file ASI Leonida đang dùng và toàn bộ thư mục
   LeonidaMap sang một thư mục dự phòng NẰM NGOÀI mods.
   Đặc biệt giữ lại:
     LeonidaMap\progress.json
     LeonidaMap\LeonidaNativeMap.ini (nếu có)
   progress.json là checklist các điểm đã đánh dấu thủ công.

   Nếu file ASI đang dùng là LeonidaMap.asi (Standalone),
   chuyển file ASI đó ra ngoài mods sau khi đã sao lưu.
   Không xóa thư mục LeonidaMap vì hai edition dùng chung
   dữ liệu và checklist.

   CHỈ ĐƯỢC NẠP MỘT EDITION:
   Không chạy LeonidaMap.asi (Standalone) và
   LeonidaNativeMap.asi (Native Map) cùng lúc.
   Bản Việt hóa này chỉ dành cho Native Map.

BƯỚC 3: CẬP NHẬT MOD

Cách A — sử dụng Patch.zip:

    Từ ZIP vừa giải nén                       Đến thư mục game
    mods\LeonidaNativeMap.asi                mods\LeonidaNativeMap.asi
    mods\LeonidaMap\data\native_vi.json     mods\LeonidaMap\data\native_vi.json

- Sao chép hai file trên vào đúng vị trí.
- Chọn thay thế nếu Windows hỏi file trùng tên.
- Không xóa thư mục LeonidaMap cũ.

Cách B — sử dụng Release.zip:

- Mở thư mục mods trong ZIP đã giải nén.
- Sao chép LeonidaNativeMap.asi và thư mục LeonidaMap
  vào thư mục mods của game; chọn gộp thư mục và thay thế
  chỉ các file cùng tên có trong ZIP (ASI, data, icons).
- KHÔNG xóa thư mục LeonidaMap trước khi sao chép.

Cả hai cách đều không chứa progress.json hoặc INI trong ZIP,
do đó không cần thay thế hai file này. Nếu đang chuyển giữa
edition hoặc nguồn dữ liệu khác, kiểm tra lại các điểm đã đánh dấu
sau khi cài; không cam kết tương thích checklist bị sửa đổi.

BƯỚC 4: KIỂM TRA SAU KHI NÂNG CẤP

1. Vào game, mở bản đồ bằng M và menu mod bằng N.
2. Chuyển ngôn ngữ sang VI/Tiếng Việt nếu cần.
3. Kiểm tra các điểm đã đánh dấu trước đó.
4. Thử tìm kiếm, cuộn zoom và kéo bản đồ.
5. Nếu có vấn đề, dùng bản sao lưu để khôi phục.

================================================================
SỬ DỤNG CHUNG — ÁP DỤNG CHO CẢ HAI PHẦN
================================================================

PHÍM TẮT MẶC ĐỊNH

  M               Mở bản đồ gốc của game
  N               Mở/đóng menu mod
  O               Hiện/ẩn marker
  Tab             Đổi nguồn MapGenie/Gamersky/cả hai
  / hoặc Ctrl+F   Tìm kiếm trong menu mod
  C               Đánh dấu/bỏ đánh dấu marker khi chọn/rê chuột
  G               Dịch chuyển đến marker đang chọn/rê chuột
  [ / ]           Giảm/tăng độ trễ đồng bộ từng 5 ms
  Esc/bấm map     Đóng menu, trả điều khiển về game

Rê chuột vào marker để xem thông tin và ID nguồn.
Có thể tùy chỉnh bộ lọc, kích thước icon, độ mờ, độ lệch tọa độ.
Thận trọng khi dịch chuyển, đặc biệt trong nhiệm vụ hoặc dưới nước.

ĐỒNG BỘ TIẾN ĐỘ TỪ GAME (THỬ NGHIỆM)

1. Mở bản đồ, nhấn N > Cài đặt.
2. Bật "Đồng bộ game 7.2V (thử)".
3. Bật "Tất cả nhóm hỗ trợ (thử)" hoặc chọn nhóm riêng.
4. Đóng bản đồ, chơi khoảng 60–90 giây hoặc lâu hơn để mod đọc
   tiến độ. Mở lại bản đồ và bật "Ẩn địa điểm đã thu thập".

- Đồng bộ chỉ đọc dữ liệu game, không viết vào save game và không
  tự ghi đè checklist thủ công. Mặc định tắt khi khởi động game.
- 1.260 bản ghi có ánh xạ theo ID (635 MapGenie, 625 Gamersky),
  gồm điểm trùng giữa hai nguồn và ánh xạ thử nghiệm.
- Hỗ trợ một phần thẻ, địa điểm, kho báu Kenton và hồng hạc.
  Hồng hạc mới ánh xạ 15 điểm mỗi nguồn; các hash dò thử không
  tự đánh dấu.
- Sách/đổi sách và một số nhóm khám phá mới hỗ trợ đếm tổng;
  không thể suy ra từng marker đã thu thập từ số tổng.
- Điểm chưa được hỗ trợ vẫn đánh dấu thủ công bằng C.

NẾU GẶP LỖI

- Không thấy marker: kiểm tra ViceHook, đúng thư mục cài, chỉ một
  ASI Leonida, nhấn O và kiểm tra bộ lọc/nguồn bản đồ.
- Không có tiếng Việt: chọn VI, kiểm tra file native_vi.json
  trong mods\LeonidaMap\data.
- Vật phẩm đã nhặt vẫn hiện: kiểm tra tùy chọn ẩn, chờ đồng bộ;
  các điểm chưa ánh xạ cần đánh dấu thủ công.
- Game crash: thoát game, chuyển ASI mới ra ngoài mods, khôi phục
  ASI và dữ liệu cũ nếu đã sao lưu. Không xóa save hay mod khác.
- Gỡ mod: thoát game rồi chuyển ASI LeonidaNativeMap.asi ra ngoài
  mods. Giữ thư mục LeonidaMap nếu muốn lưu tiến độ.

Khi báo lỗi, gửi ảnh, ID marker (nếu có), phiên bản game/ViceHook
và các bước tái hiện. Có thể gửi ViceHook.log hoặc crashes.log
đã che thông tin cá nhân. Không gửi save hoặc thông tin đăng nhập.

================================================================
THÔNG TIN PHIÊN BẢN & GHI CÔNG
================================================================

8.908 bản ghi marker từ MapGenie (4.256) và Gamersky (4.652);
6.864 mô tả có nội dung được đưa vào dữ liệu Việt hóa; 258 danh mục,
148 khu vực. Hai nguồn có điểm trùng nhau; không phải 8.908 vật
phẩm riêng biệt. Tên riêng được ưu tiên giữ nguyên, các mục không
có mô tả nguồn không được tự tạo nội dung.
Bản dịch có AI hỗ trợ và hiệu đính chọn lọc; vẫn có thể còn sai sót.

Mod gốc: SuperReshui / LeonidaInteractiveMap
https://github.com/SuperReshui/LeonidaInteractiveMap
https://github.com/SuperReshui/LeonidaInteractiveMap/releases/

Dữ liệu/biểu tượng: MapGenie, Gamersky.
Mã nguồn gốc theo MIT License (xem LICENSE). Quyền đối với dữ liệu,
biểu tượng và các tài nguyên bên thứ ba thuộc chủ sở hữu tương ứng.
Bản fork cộng đồng, không liên kết chính thức với Rockstar Games,
SuperReshui, MapGenie, Gamersky, ViceHook hoặc VODKA/LARP.

Xem CHANGELOG-VI.md để biết các cải tiến, BUILD-INFO.txt về nguồn
gốc bản ASI và SHA256SUMS.txt để kiểm tra toàn vẹn file trong gói.
