# Nối nút bật/tắt AdBlock và thống kê vào Qt UI

Nút **AdBlock on/off** đổi trạng thái của SDK rồi tải lại trang đang mở. Thanh trạng thái hiển thị số request `Blocked` và `Allowed` của phiên. UI và callback request của CEF cùng dùng một `sdk::AdBlock` do `sdk::Session` sở hữu. [Luồng tích hợp CEF và SDK](cef-sdk-intergration-bridge.md)

## 1. Chuẩn bị nút trong Qt Designer

1. Trong Qt Creator, mở `secure-browser-app/ui/mainwindow.ui` ở chế độ **Design** và chọn `adblockButton` trong thanh điều hướng.
2. Đặt `checkable = true` để nút lưu trạng thái bật/tắt và phát `toggled(bool)` khi trạng thái đổi. Đặt `checked = true` và text **AdBlock on** cho trạng thái khởi động, tương ứng với cấu hình mặc định từ `sb_sdk_create(nullptr, &handle)`.
3. Giữ `enabled = false` trong form. Sau khi `MainWindow::startBrowser()` tạo browser thành công, App bật nút để người dùng có thể đổi trạng thái và reload trang. Khi browser đang đóng, App vô hiệu hóa nút.

[Form Qt Designer](../secure-browser-app/ui/mainwindow.ui) · [Vòng đời browser](../secure-browser-app/ui/mainwindow.cpp)

## 2. Nối nút tới cùng SDK instance với CEF

1. Trong adapter phía App, `sdk::AdBlock::setEnabled()` gọi `sb_adblock_set_enabled(m_handle, isEnabled)` và kiểm tra kết quả `SB_OK`. `sdk::AdBlock::getStats()` gọi `sb_adblock_get_stats()` và trả `std::optional<sb_adblock_stats_t>` để UI nhận diện lần đọc thành công.
2. Trong `runBrowser()`, dùng `sdkSession.getAdBlock()` rồi truyền cùng tham chiếu vào constructor của `MainWindow` và `BrowserSession`. `BrowserSession` chuyển adapter đó tới `BrowserClient`, nơi tạo `RequestBridge` cho callback tài nguyên.
3. Trong constructor của `MainWindow`, kết nối `QPushButton::toggled(bool)` với lambda gọi `setEnabled()`. Khi SDK cập nhật thành công, lambda đổi nhãn thành **AdBlock on** hoặc **AdBlock off** rồi gọi `BrowserSession::reload()`. Lệnh này dùng `ReloadIgnoreCache()` để Chromium đánh giá lại các request của trang.
4. Nếu SDK trả lỗi, lambda dùng `QSignalBlocker` khi khôi phục trạng thái checked trước đó. Việc này tránh phát lại `toggled()` trong lúc khôi phục. Thanh trạng thái hiển thị thông báo lỗi và trang tiếp tục ở trạng thái hiện tại.

[Adapter SDK phía App](../secure-browser-app/cef/sdk/adblock/adblock.cpp) · [Khởi tạo SDK session](../secure-browser-app/ui/main.cpp) · [Kết nối signal Qt](../secure-browser-app/ui/mainwindow.cpp) · [Public C API](../secure-browser-sdk/include/secure_browser/adblock.h)

```plantuml
@startuml
title Bật hoặc tắt AdBlock từ Qt
actor "Người dùng" as User
participant adblockButton as Button
participant MainWindow as Window
participant "sdk::AdBlock" as Adapter
participant "Public C API" as API
participant AdBlockEngine as Engine
participant BrowserSession as Browser
participant Chromium as CEF

User -> Button : Bấm AdBlock
Button -> Window : toggled(isEnabled)
Window -> Adapter : setEnabled(isEnabled)
Adapter -> API : sb_adblock_set_enabled(handle, isEnabled)
alt SDK cập nhật thành công
    API -> Engine : setEnabled(isEnabled)
    API --> Adapter : SB_OK
    Adapter --> Window : true
    Window -> Button : Hiện AdBlock on hoặc AdBlock off
    Window -> Browser : reload()
    Browser -> CEF : ReloadIgnoreCache()
    note over CEF, Engine
      Request mới đi qua RequestBridge và cùng SDK instance.
    end note
else SDK trả lỗi
    API --> Adapter : Mã lỗi
    Adapter --> Window : false
    Window -> Button : Khôi phục checked với QSignalBlocker
    Window -> Window : Hiện lỗi qua QStatusBar
end
@enduml
```

## 3. Hiển thị thống kê trên thanh trạng thái

1. `MainWindow` tạo `QLabel` tên `adblockStatsLabel` và thêm bằng `statusBar->addPermanentWidget()`. Qt đặt nhãn ở bên phải thanh trạng thái và giữ nhãn hiển thị khi có thông báo tạm, chẳng hạn lỗi URL.
2. Gọi `updateAdBlockStats()` lần đầu để hiện bộ đếm ban đầu. Sau đó `QTimer` do `MainWindow` sở hữu gọi lại hàm mỗi **200 ms**. Nhãn giữ giá trị trước đó nếu một lần đọc thất bại.
3. SDK tăng bộ đếm khi đánh giá request. Luồng I/O của CEF có thể cập nhật bộ đếm trong lúc luồng Qt đọc qua C API. SDK dùng hai bộ đếm atomic và đọc từng giá trị độc lập. Số liệu cộng dồn theo SDK session qua nhiều lần điều hướng và đổi trạng thái. Khi AdBlock tắt, request đi qua được tính vào `Allowed`.

[Hiển thị thống kê trên Qt](../secure-browser-app/ui/mainwindow.cpp) · [Bộ đếm trong SDK](../secure-browser-sdk/src/adblock/engine.cpp)

```plantuml
@startuml
title Cập nhật thống kê AdBlock trên Qt
participant "QTimer của MainWindow" as Timer
participant MainWindow as Window
participant "sdk::AdBlock" as Adapter
participant "Public C API" as API
participant AdBlockEngine as Engine
participant adblockStatsLabel as Label

loop Mỗi 200 ms
    Timer -> Window : timeout() → updateAdBlockStats()
    Window -> Adapter : getStats()
    Adapter -> API : sb_adblock_get_stats(handle, &stats)
    API -> Engine : getStats()
    Engine --> API : blocked và allowed
    API --> Adapter : SB_OK và stats
    Adapter --> Window : Giá trị thống kê
    Window -> Label : setText(Blocked, Allowed)
end
@enduml
```

## 4. Build và kiểm tra

```bash
./scripts/build.sh app
ctest --test-dir build/sdk --output-on-failure
./build/app/bin/secure_browser_demo --url http://127.0.0.1:8765/
```

Khởi động trang kiểm thử ở mục HTTP loopback trước khi mở URL. Nếu chưa build test SDK trong workspace, chạy `./scripts/build.sh sdk` trước `ctest`. [Trang kiểm thử loopback](cef-sdk-intergration-bridge.md#4-kiểm-tra-bằng-http-loopback)

| Thao tác | Kết quả mong đợi |
|---|---|
| Mở trang với **AdBlock on** | `essential.js` chạy nhờ ngoại lệ, `ad.js` bị chặn và bộ đếm `Blocked` tăng. |
| Bấm nút chuyển sang **AdBlock off** | Trang tự tải lại. `ad.js` chạy, `Allowed` tăng và giá trị `Blocked` được giữ. |
| Bấm nút để bật lại | Trang tự tải lại. `ad.js` bị chặn trở lại và `Blocked` tăng tiếp. |
| Mở `http://127.0.0.2:8765/` khi AdBlock bật rồi bấm để tắt | Trang chặn `403` được thay bằng trang thật sau khi reload. |
| Nhập URL sai vào thanh địa chỉ | `QStatusBar` hiện lỗi tạm và vẫn hiển thị nhãn thống kê. |
| Đóng App rồi mở lại | App tạo session mới với AdBlock bật và các bộ đếm bắt đầu lại. |

Kiểm thử trên Xvfb đã xác nhận các lần chuyển **bật → tắt → bật**, bộ đếm hiển thị theo request thực tế và nhãn vẫn hiện khi thanh trạng thái báo lỗi. Trường hợp tắt AdBlock từ trang chặn cũng đã mở lại được tài liệu gốc.
