## Leonida Native Map v1.0.2-VI

Released: 2026-12-22

### What's new

- Bundled official ViceHook 0.29.2.
- Preserves compatible official ViceMenu installations.
- Improved compatibility with existing translation mods and plugins.
- Prevents automatic ViceHook downgrades.
- Separate confirmation for conflicting mod menus.
- Transactional installation, backup, rollback and recovery.
- Backward compatibility with previous installer journals.
- Preserves existing progress, configuration and localization data.
- No changes to Standalone Map.

### Validation

- Final installer regression: 116 PASS, 11 SKIP, 0 FAIL.
- Candidate 2 VODKA runtime: 12/12 PASS.
- Candidate 2 real-machine rollback: PASS.
- LARP runtime compatibility remains unverified.
- Skipped optional test cases remain unverified.

Vietnamese localization development data is maintained privately.

---

# Leonida Native Map – Vietnamese Edition v1.0.1

Bản fork cộng đồng của [SuperReshui/LeonidaInteractiveMap](https://github.com/SuperReshui/LeonidaInteractiveMap), phát triển **Native Map** và Việt hóa giao diện/dữ liệu.

## Tải và cài đặt / Download & install

[Tải tại GitHub Releases](https://github.com/tranngoctri2607/LeonidaInteractiveMap-Vietnamese/releases) — chọn `LeonidaNativeMap-v1.0.1-VI-All-in-One.zip` khi bản v1.0.1 được công bố.

- Windows x64; đã thử trên **VODKA 0.7.7 + ViceHook 0.14.2**. LARP có dò launcher, nhưng chưa nghiệm thu trong game.
- Bộ cài đã chứa ASI và ViceHook 0.14.2 chính thức; không cần tự biên dịch hoặc tải ViceHook nếu chưa có. Vẫn cần game/port hỗ trợ DLL/ASI.
- Giải nén **toàn bộ** ZIP vào thư mục riêng ngoài game. Đóng game và launcher.
- Chạy `PREVIEW.bat` để xem trước. Chạy `INSTALL.bat`, kiểm tra đúng launcher/mods, rồi gõ `CAI DAT` (chữ hoa, không dấu). Đọc README-INSTALL-VI.txt trong gói nếu có cảnh báo.
- Vào game: M mở bản đồ, N mở menu, chọn VI/Tiếng Việt; O bật/tắt marker.
- Khi cần hoàn tác giao dịch, đóng game/launcher, chạy `ROLLBACK.bat`, chọn giao dịch và gõ `KHOI PHUC`.
- Giữ nguyên progress.json, INI, calibration hiện có và các mod khác. ViceHook cùng phiên bản chính thức hoặc bản mới hơn đã được xác minh được giữ nguyên theo chính sách của bộ cài; bản chưa xác minh/không tương thích sẽ yêu cầu kiểm tra thay vì ghi đè.
- Chỉ cài một edition. Bộ cài v1.0.1 không cài, thay thế hoặc gỡ Standalone Map.

**Kiểm thử đã nghiệm thu:** Windows MSVC x64 13/13 CTest; runtime Module 9.5 đầy đủ 8/8; bộ cài Module 9.6 Windows 21 PASS, 2 SKIP (fixture DLL cũ/mới tùy chọn); preview, cài đặt, runtime và rollback VODKA thực tế thành công. Ứng viên Module 9.7 tên cũ v1.1.0 đã đạt 21 PASS / 2 SKIP trên Windows; bản v1.0.1 tái sử dụng ASI đó, không thay đổi chức năng Native Map. LARP chưa được chứng nhận runtime.

**English:** Native Map Vietnamese community fork. Download the All-in-One ZIP, extract outside the game, close the game and launcher, run PREVIEW.bat then INSTALL.bat. Confirm with CAI DAT; rollback with ROLLBACK.bat and KHOI PHUC. A compatible game/port and local ASI loading are still required. VODKA tested; LARP runtime unverified.

## Ghi công / Credits
- Upstream: SuperReshui / LeonidaInteractiveMap (MIT). ViceHook: [0x000NULL](https://github.com/0x000NULL/vicehook), bundled original 0.14.2 with LICENSE and NOTICE.
- Dữ liệu và icon: MapGenie, Gamersky và các chủ sở hữu tương ứng. MIT của mã không tự động cấp quyền phân phối tài sản bên thứ ba. Phải xác minh quyền riêng trước khi công bố.
- Không liên kết chính thức với Rockstar Games hoặc các bên nêu trên. Không chứa game/launcher. Chỉ dùng trong chế độ chơi đơn.

Xem [changelog](CHANGELOG-VI.md) và LICENSE. Full source và kho dịch nội bộ được lưu riêng tư; bản mã nguồn công khai không đủ dữ liệu riêng tư và payload để tái tạo bộ cài đầy đủ. Dữ liệu chạy mod trong ZIP All-in-One có thể đọc khi giải nén.

---

**Windows v1.0.1: 21 PASS / 2 SKIP / 0 FAIL.**

## Tài liệu trước đây / Previous documentation


# Leonida Interactive Map – Vietnamese Edition

![Banner](docs/banner.png)

![Version](https://img.shields.io/badge/Version-v1.0.0--VI-blue)
![Platform](https://img.shields.io/badge/Platform-Windows%20x64-blue)
![Language](https://img.shields.io/badge/Language-Tiếng%20Việt-red)
![License](https://img.shields.io/badge/License-MIT-green)

## 🇻🇳 Giới thiệu

Leonida Interactive Map – Vietnamese Edition là phiên bản Việt hóa và cải tiến Native Map dành cho cộng đồng GTA VI PC, được phát triển dựa trên dự án LeonidaInteractiveMap của SuperReshui.

Mục tiêu của dự án là giúp người chơi Việt Nam dễ dàng khám phá Leonida, tìm kiếm địa điểm, thu thập vật phẩm và theo dõi tiến độ trong game.

## ✨ Tính năng

- Việt hóa giao diện Native Map.
- Việt hóa tên, danh mục, khu vực và mô tả địa điểm.
- Hỗ trợ dữ liệu bản đồ MapGenie và Gamersky.
- Tìm kiếm và lọc các địa điểm trên bản đồ.
- Cải thiện thao tác cuộn chuột, thu phóng và kéo bản đồ.
- Đánh dấu và quản lý tiến độ thu thập.
- Bổ sung đồng bộ tiến độ từ game ở chế độ chỉ đọc.
- Giữ nguyên tiến độ đánh dấu thủ công của người chơi.
- Không chỉnh sửa Standalone Map.

## 📸 Hình ảnh

![Native Map](docs/screenshots/native_overlay.png)

*Ảnh minh họa Native Map từ dự án gốc.*

## 📥 Tải xuống

Truy cập trang phát hành:

[**GitHub Releases**](https://github.com/tranngoctri2607/LeonidaInteractiveMap-Vietnamese/releases)

| Gói cài đặt | Đối tượng sử dụng |
|---|---|
| Release.zip | Người chơi chưa cài Interactive Map |
| Patch.zip | Người chơi đã cài Native Map và muốn cập nhật |

Đọc kỹ file README-INSTALL.txt bên trong gói tải xuống trước khi cài đặt.

## ⚙️ Yêu cầu hệ thống

- Windows x64.
- GTA VI PC.
- VODKA/LARP và trình nạp ASI tương thích.
- ViceHook.

### Môi trường đã kiểm thử

| Thành phần | Phiên bản |
|---|---|
| Hệ điều hành | Windows 11 IoT Enterprise LTSC 24H2 |
| VODKA | 0.7.7 |
| ViceHook | 0.14.2 |
| CPU | AMD Ryzen 5 7500F |
| GPU | AMD Radeon RX 9060 XT 16GB |
| RAM | 16GB |

## 📖 Hướng dẫn

- [Hướng dẫn cài đặt](README-INSTALL.txt)
- [Hướng dẫn build mã nguồn](BUILD_NATIVE_VI.md)
- [Lịch sử thay đổi](CHANGELOG-VI.md)

## ⚠️ Lưu ý

- Đồng bộ tiến độ từ game vẫn là tính năng thử nghiệm.
- Chưa hỗ trợ tự động đồng bộ toàn bộ địa điểm và vật phẩm.
- Một số nội dung Việt hóa có thể cần hiệu chỉnh thêm.
- Nên sao lưu tiến độ và cấu hình trước khi cập nhật.
- Dự án chỉ tập trung phát triển Native Map.
- Đây là dự án cộng đồng, không phải sản phẩm chính thức của Rockstar Games.

## 🐛 Báo cáo lỗi

Nếu gặp lỗi trong quá trình sử dụng, vui lòng tạo báo cáo tại:

[GitHub Issues](https://github.com/tranngoctri2607/LeonidaInteractiveMap-Vietnamese/issues)

Vui lòng cung cấp phiên bản mod, phiên bản VODKA/ViceHook, mô tả lỗi và hình ảnh minh họa nếu có.

## ❤️ Credits

- **SuperReshui** – Tác giả dự án LeonidaInteractiveMap gốc.
- **MapGenie** – Nguồn dữ liệu bản đồ.
- **Gamersky** – Nguồn dữ liệu bản đồ.
- **ViceHook / VODKA / LARP** – Nền tảng hỗ trợ mod.
- **Trần Ngọc Trí (tranngoctri2607)** – Phiên bản Việt hóa và cải tiến Native Map.

[Dự án gốc – LeonidaInteractiveMap](https://github.com/SuperReshui/LeonidaInteractiveMap)

## 📄 License

Mã nguồn tuân theo giấy phép MIT của dự án gốc.

Dữ liệu bản đồ, hình ảnh, biểu tượng và các tài nguyên bên thứ ba thuộc quyền của chủ sở hữu tương ứng. Giấy phép mã nguồn không mặc nhiên cấp quyền phân phối lại các tài nguyên này.

---

Made for the Vietnamese GTA VI community 🇻🇳
