# Thiết kế giao diện Secure Browser bằng Qt 6

Tài liệu này ghi lại bước thiết kế form. Checkout hiện tại dùng cùng form cho [bước nhúng Chromium và nối điều hướng](embeddedUI.md).

## Phạm vi bước 1

App hiển thị một cửa sổ Qt Widgets để kiểm tra bố cục và resize. Ô địa chỉ nhận văn bản. Các nút điều hướng và AdBlock xuất hiện ở trạng thái vô hiệu hóa cho tới bước nối chức năng. Vùng hiển thị trang dùng một nhãn giữ chỗ. [Form Qt Designer](../secure-browser-app/ui/mainwindow.ui)

## Thành phần trên giao diện

| Thành phần | Widget và object name | Vai trò |
|---|---|---|
| Cửa sổ chính | `QMainWindow` · `MainWindow` | Chứa thanh điều hướng, vùng hiển thị và thanh trạng thái. |
| Thanh điều hướng | `QWidget` · `navigationBar` | Xếp hàng ngang. Ô địa chỉ nhận phần chiều rộng còn lại. |
| Các nút điều hướng | `QPushButton` · `backButton`, `forwardButton`, `reloadButton` | Vị trí cho Back, Forward và Reload khi nối browser engine. |
| Ô địa chỉ | `QLineEdit` · `addressEdit` | Cho nhập địa chỉ. Placeholder hiện `Enter a URL`. |
| Nút AdBlock | `QPushButton` · `adblockButton` | Dành vị trí cho điều khiển bộ lọc ở bước tích hợp SDK. |
| Vùng hiển thị trang | `QFrame` · `browserView` | Chiếm phần còn lại của cửa sổ. `browserPlaceholder` là `QLabel` căn giữa để nhận diện vùng này khi preview. |
| Thanh trạng thái | `QStatusBar` · `statusBar` | Nằm dưới vùng trang. Dành để hiển thị trạng thái hoặc lỗi tải khi có browser engine. |

## Dựng form bằng kéo thả trong Qt Creator

1. Mở `secure-browser-app/CMakeLists.txt` trong Qt Creator và chọn kit **Desktop Qt 6**. Mở `ui/mainwindow.ui` ở chế độ **Design**. Khi dựng mới, chọn form **Main Window** để có cửa sổ chính và central widget.
2. Từ **Widget Box**, kéo một **Widget** và một **Frame** vào central widget. Trong **Object Inspector** và **Property Editor**, đặt `objectName` lần lượt là `navigationBar` và `browserView`. Đặt thanh điều hướng ở trên rồi áp dụng **Lay Out Vertically** cho central widget. Đặt stretch của hai phần là `0,1` để vùng trang nhận thêm chiều cao khi resize.
3. Kéo ba **Push Button**, một **Line Edit** và một **Push Button** vào `navigationBar`. Áp dụng **Lay Out Horizontally**. Sắp theo thứ tự **Back**, **Forward**, **Reload**, ô địa chỉ và **AdBlock**. Đặt `objectName` như trong bảng. Đặt `enabled = false` cho bốn nút và đặt `placeholderText` cho ô địa chỉ.
4. Kéo một **Label** vào `browserView`, áp dụng layout dọc cho frame và đặt `alignment = AlignCenter`. Đặt `objectName = browserPlaceholder` và text `Browser view — UI preview`. Dùng `frameShape = StyledPanel` để thấy ranh giới vùng trang.
5. Dùng `QStatusBar` của Main Window và đặt `objectName = statusBar`. Lưu form. Preview hoặc chạy App ở hai kích thước cửa sổ để kiểm tra ô địa chỉ giãn theo chiều ngang và browser view giãn theo cả hai chiều.

Các widget và layout nằm trong `mainwindow.ui`. `main.cpp` tạo `QApplication` và hiển thị cửa sổ. Constructor của `MainWindow` chỉ gọi `setupUi()` từ header mà CMake sinh bằng `AUTOUIC`. [Điểm vào App](../secure-browser-app/ui/main.cpp) · [MainWindow](../secure-browser-app/ui/mainwindow.cpp) · [CMake của UI](../secure-browser-app/ui/CMakeLists.txt)

## Build và kiểm tra bước 1

Từ thư mục gốc repo, chạy các lệnh sau.

```bash
./scripts/build.sh app
./build/app/bin/secure_browser_demo
```

Cũng có thể chọn target `secure_browser_demo` và bấm **Run** trong Qt Creator.

- Cửa sổ mở với thanh điều hướng ở trên, vùng trang ở giữa và thanh trạng thái ở dưới.
- Có thể nhập văn bản vào ô địa chỉ. Các nút điều hướng và AdBlock hiển thị mờ.
- Khi thu nhỏ hoặc kéo rộng cửa sổ, ô địa chỉ và vùng trang đổi kích thước theo layout.
- Ở bước tích hợp tiếp theo, browser engine sẽ dùng `browserView` làm vùng chứa. Các tên widget là điểm nối signal và cập nhật trạng thái.
