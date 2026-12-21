# Leonida Native Map Vietnamese Edition – Changelog

## v1.0.1 (Module 9.7) — 21/12/2026

### Cài đặt và nâng cấp
- Một gói All-in-One cho người dùng mới và người đang dùng Native Map.
- ViceHook chính thức 0.14.2 tích hợp sẵn, giữ nguyên giấy phép MIT, NOTICE và checksum upstream.
- Dò launcher VODKA/LARP và thư mục mods; xem trước chỉ đọc.
- Giữ nguyên ViceHook chính thức cùng bản hoặc bản mới hơn đã được xác minh và đủ API, nếu không có xung đột. Bản cũ/không rõ nguồn hoặc không đáp ứng điều kiện: dừng để kiểm tra, không tự hạ cấp.
- Cài đặt giao dịch có xác nhận, hash, nhật ký, sao lưu, rollback/recover. Không ghi đè progress.json, INI, calibration hiện có hay mod khác. Tài sản khác hash cần xác nhận riêng.
- INSTALL.bat / PREVIEW.bat / ROLLBACK.bat và hướng dẫn tiếng Việt; không cần cài CMake hay Visual Studio để sử dụng.

### Phạm vi
- Giữ nguyên Native Map đã duyệt Module 7.3 và mọi chức năng hiện có. Không tích hợp Module 8.1.
- Standalone Map không được sửa đổi; không có trong gói All-in-One.
- ASI Windows x64 Release đã build tại Module 9.5, giữ nguyên byte trong 9.6 và v1.0.1.
- LARP: dò launcher và luồng cài thử có xác nhận riêng, chưa nghiệm thu runtime.
- Không chứa game, launcher, ViceMenu, SDK hay proxy loader; cần port có hỗ trợ ASI/DLL.
- Đã nghiệm thu runtime VODKA 0.7.7/ ViceHook 0.14.2, 13/13 CTest Native, runtime 8/8 và Module 9.6 Windows 21 PASS / 2 SKIP fixture DLL tùy chọn, cài và rollback thực tế thành công theo báo cáo người dùng.
- Module 9.7 chỉ chuẩn hóa phát hành và tài liệu, không thay đổi C++/cơ chế cài đặt.
- Ứng viên Module 9.7 trước đây mang tên v1.1.0 đã đạt 21 PASS / 2 SKIP trên Windows; tên phát hành cuối là v1.0.1.
- Giữ riêng tư kho Việt hóa và full source; ZIP All-in-One chứa dữ liệu runtime cần thiết.
- Dữ liệu và icon bên thứ ba vẫn cần xác minh quyền phân phối công khai.

- Final v1.0.1 Windows: 21 PASS / 2 SKIP / 0 FAIL.

---

# Leonida Native Map — Vietnamese Edition v1.0.0

Bản phát hành cộng đồng đầu tiên của nhánh Native Map, tổng hợp runtime Module 7.2V và dữ liệu 7.3 Review. Phiên bản nền so sánh là Native Overlay thuộc v1.0.0 của SuperReshui (https://github.com/SuperReshui/LeonidaInteractiveMap/releases/).

| Hạng mục | Native Overlay gốc | Vietnamese Edition |
| --- | --- | --- |
| Bản đồ gốc trong game | Có overlay lên native map | Kế thừa, giữ nguyên cách hoạt động |
| Dữ liệu | MapGenie + Gamersky (~8.900 bản ghi) | Cùng 8.908 bản ghi, giữ ID và tọa độ |
| Ngôn ngữ | Tiếng Anh / Trung giản thể | Bổ sung giao diện, danh mục, tên vùng, tiêu đề và mô tả VI; vẫn giữ EN/ZH |
| Tìm kiếm | Tìm marker | Bổ sung chuẩn hóa dấu tiếng Việt; hiển thị ID nguồn trong thẻ chi tiết |
| Tiến độ | Checklist đánh dấu tay | Giữ checklist, thêm đọc tiến độ game theo nhóm hỗ trợ |
| Chuột | Native Map có click-through, cơ chế đồng bộ chuyển động | Sửa chuyển tiếp sự kiện cuộn và kéo, thêm chẩn đoán có thể bật/tắt |
| Dịch chuyển, bộ lọc | Có | Kế thừa; không phải chức năng mới |
| Phạm vi | Hai edition riêng | Gói chạy chỉ chứa Native Map, không thay đổi Standalone |

## Điểm mới
- 4.256 tiêu đề MapGenie + 4.652 tiêu đề Gamersky; 3.155 + 3.709 mô tả được xử lý. 258 danh mục, 148 khu vực. Tên riêng được ưu tiên giữ nguyên.
- Hỗ trợ tiếng Việt độc lập qua native_vi.json, không đổi tiến độ theo ID và không ghi đè dữ liệu nguồn.
- Cuộn/zoom và kéo/nhả trên bản đồ game đã được người phát triển xác nhận chạy trong môi trường cá nhân. Không có đo FPS hay benchmark so với bản gốc.
- 1.260 bản ghi có ánh xạ theo ID (635 MG, 625 GS; gồm ánh xạ thử nghiệm và trùng giữa hai nguồn). Chỉ các kết quả đọc hợp lệ mới được dùng để xác định điểm đã thu thập.
- Đọc tổng sách/đổi sách riêng biệt, hồng hạc và nhóm khám phá; nhóm chỉ có tổng không tự ẩn marker.
- Mặc định tắt đồng bộ khi vào game. Không tự ghi vào save, không tự ghi checklist tay từ đồng bộ.
- Bản Việt hóa có AI hỗ trợ và hiệu đính chọn lọc. Chưa đánh giá chất lượng thủ công toàn bộ 8.908 marker.

## Kiểm thử
- Môi trường người phát triển đã xác nhận các mốc 7.1–7.2V và bản 7.3 Review hoạt động trong game.
- Kiểm thử 7.3 Review trước phát hành: 10/10 bài C++ portable và tích hợp map_data.cpp với dữ liệu thực qua Linux shim đều qua.
- Windows CTest cho binary mới chỉ được ghi nhận sau khi tạo gói từ source bằng script build_release.ps1.
- Chưa kiểm thử trên nhiều máy hoặc các build game khác. Không hứa tương thích mọi cấu hình.

## Credits
SuperReshui / LeonidaInteractiveMap (MIT); MapGenie, Gamersky, Kerosene, ViceHook và cộng đồng VODKA/LARP. Các tài nguyên bên thứ ba thuộc chủ sở hữu tương ứng. Đây là fork cộng đồng, không phải release chính thức từ upstream.
