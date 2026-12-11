# Đồng bộ thanh địa chỉ Qt với Chromium

Khi người dùng mở trang A rồi trang B, hai nút **Back** và **Forward** chuyển trang qua lịch sử của Chromium. Trước khi sửa, Qt chỉ cập nhật thanh địa chỉ khi người dùng nhập URL. Vì vậy, Chromium đã quay về A nhưng ô địa chỉ vẫn hiện B. Hiện tại, Qt nhận URL trang chính qua callback của SDK 2.3. [Qt MainWindow](../secure-browser-client-qt/ui/mainwindow.cpp) · [C API browser](../secure-browser-sdk/include/secure_browser/browser.h)

## 1. Đăng ký callback khi tạo browser

1. Khi CEF sẵn sàng, `MainWindow::createBrowser()` gọi `sb_browser_create_child()` để nhúng Chromium và nhận handle `m_browser`.
2. Qt gọi `sb_browser_set_address_callback(m_sdk, m_browser, onAddressChange, this)`. C API dùng `withBrowser()` để kiểm tra thread, quyền sở hữu handle và browser còn hoạt động. `CefAdapter::setAddressCallback()` lưu hàm callback và con trỏ `this` của cửa sổ. Nếu CEF đã báo một URL, adapter gửi lại URL đó ngay khi đăng ký.
3. Qt bật thanh điều hướng sau khi đăng ký thành công. Nếu đăng ký lỗi, app báo lỗi và đóng browser theo quy trình shutdown hiện có. [Tạo browser](../secure-browser-client-qt/ui/mainwindow.cpp#L235) · [C API đăng ký callback](../secure-browser-sdk/src/api/browser_api.cpp#L199) · [Lưu và gửi callback](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L44)

```mermaid
sequenceDiagram
    participant Qt as Qt MainWindow
    participant API as Public C API
    participant Adapter as CefAdapter

    Qt->>API: sb_browser_create_child(..., &m_browser)
    API-->>Qt: SB_OK và browser handle
    Qt->>API: sb_browser_set_address_callback(..., onAddressChange, this)
    API->>API: withBrowser() kiểm tra thread và handle
    API->>Adapter: setAddressCallback(callback, userData)
    opt Adapter đã nhận URL trang chính
        Adapter->>Qt: onAddressChange(URL, userData)
    end
    Adapter-->>API: Hoàn tất đăng ký
    API-->>Qt: SB_OK
    Qt->>Qt: Bật thanh điều hướng
```

## 2. Back và Forward cập nhật URL như thế nào?

Khi nhập A rồi B, Qt xử lý `QLineEdit::returnPressed`, chuẩn hóa URL và gọi `sb_browser_navigate()`. SDK gọi `CefFrame::LoadURL()` trên frame chính. Khi bấm **Back** hoặc **Forward**, Qt gọi C API tương ứng và Chromium chọn mục trước hoặc sau trong lịch sử của chính nó. Nếu lịch sử hết mục theo hướng đó, C API hoàn thành mà không ra lệnh chuyển trang. Giá trị `SB_OK` báo lời gọi đã được xử lý. URL được cập nhật khi Chromium báo địa chỉ mới. [Điểm nối nút điều hướng và ô địa chỉ](../secure-browser-client-qt/ui/mainwindow.cpp#L71) · [C API điều hướng](../secure-browser-sdk/src/api/browser_api.cpp#L176)

```mermaid
sequenceDiagram
    actor User as Người dùng
    participant Qt as Qt MainWindow
    participant API as Public C API
    participant CEF as CEF / Chromium
    participant Adapter as CefAdapter
    participant Edit as QLineEdit addressEdit

    Note over User,CEF: Đã mở A rồi B. Trang B đang hiển thị
    User->>Qt: Bấm Back
    Qt->>API: sb_browser_go_back(m_sdk, m_browser)
    API->>CEF: CanGoBack() rồi GoBack()
    API-->>Qt: SB_OK
    Qt->>API: sb_runtime_poll()
    API->>CEF: CefDoMessageLoopWork()
    CEF->>Adapter: OnAddressChange(browser, mainFrame, URL A)
    Adapter->>Adapter: Lưu URL A và gọi emitAddressChange()
    Adapter->>Qt: onAddressChange(URL A, userData)
    Qt->>Edit: setText(URL A)

    User->>Qt: Bấm Forward
    Qt->>API: sb_browser_go_forward(m_sdk, m_browser)
    API->>CEF: CanGoForward() rồi GoForward()
    API-->>Qt: SB_OK
    Qt->>API: sb_runtime_poll()
    API->>CEF: CefDoMessageLoopWork()
    CEF->>Adapter: OnAddressChange(browser, mainFrame, URL B)
    Adapter->>Adapter: Lưu URL B và gọi emitAddressChange()
    Adapter->>Qt: onAddressChange(URL B, userData)
    Qt->>Edit: setText(URL B)
```

Sơ đồ minh họa hai lần điều hướng thành công khi ô địa chỉ không có bản nháp. Qt gọi `sb_runtime_poll()` định kỳ, và CEF có thể phát sự kiện ở một lượt poll sau đó. Mở liên kết trong trang hay chuyển hướng sang URL khác cũng đi qua `OnAddressChange()` khi URL của frame chính đổi. [Timer và hàm poll Qt](../secure-browser-client-qt/ui/mainwindow.cpp#L211) · [Vòng lặp CEF](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L89) · [Callback đổi địa chỉ](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L32)

## 3. Xử lý URL trước khi hiển thị

- `CefAdapter::OnAddressChange()` chỉ chuyển tiếp sự kiện của frame chính khi browser đang hoạt động. Vì vậy, một iframe bên trong trang B có thể đổi URL mà thanh địa chỉ vẫn hiển thị B.
- `MainWindow::onAddressChange()` đọc URL UTF-8 do SDK cho mượn trong thời gian gọi callback và chuyển thành chuỗi hiển thị trong `m_pageAddress`. Với `about:blank`, Qt để ô địa chỉ trống.
- Nếu ô địa chỉ đang có focus và người dùng đã sửa nội dung, Qt giữ bản nháp và cập nhật `m_pageAddress` ở hậu trường. Khi người dùng rời ô mà chưa gửi bản nháp bằng Enter, `editingFinished` khôi phục URL hiện tại từ `m_pageAddress`. [Điều kiện cập nhật tại adapter](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L32) · [Xử lý bản nháp trong Qt](../secure-browser-client-qt/ui/mainwindow.cpp#L71)

## 4. Cách kiểm tra

1. Mở hai trang khác URL theo thứ tự A → B và đợi mỗi trang hiển thị.
2. Bấm **Back**. Nội dung trang và ô địa chỉ cùng trở về A.
3. Bấm **Forward**. Nội dung trang và ô địa chỉ cùng trở về B.
4. Mở một địa chỉ có chuyển hướng. Sau khi Chromium chuyển trang, ô địa chỉ hiển thị URL đích.

Bộ test SDK 2.3 đã đạt 6/6. Bài test Qt offscreen dùng callback mô phỏng để kiểm tra A → B → Back → A → Forward → B và bảo toàn bản nháp khi có chuyển hướng. Vẫn cần chạy lại các bước trên với cửa sổ Chromium thật vì môi trường kiểm thử không kết nối được X11. [Kết quả kiểm thử](task_status.md)
