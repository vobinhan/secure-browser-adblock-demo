# Nhúng Chromium và nối điều hướng vào UI Qt 6

App nhúng Chromium theo chế độ **cửa sổ con native** của CEF. Qt 6 Widgets tạo thanh điều hướng và vùng `browserView`. Chromium tự vẽ nội dung trang vào cửa sổ X11 con đặt trong vùng đó. Trên desktop Wayland, Qt dùng plugin `xcb` và cả Qt lẫn CEF kết nối tới XWayland, nơi cung cấp server X11 cho App. [Thiết kế form](designUI.md) · [Tài liệu XWayland](https://wayland.freedesktop.org/docs/book/Xwayland.html)

## 1. Chuẩn bị build CEF

1. Chạy `./scripts/build.sh app` từ gốc repo. Script tự build và cài SDK nếu thiếu package cục bộ. Script dùng `CEF_ROOT` nếu đã đặt. Nếu chưa đặt, script lấy bản CEF Linux x86_64 được ghim trong `fetch-cef-linux64.sh` và tái sử dụng bản đã giải nén trong `third_party/`. [Kết nối App và SDK](cef-sdk-intergration-bridge.md)
2. CMake bật C và C++ vì gói CEF chạy kiểm tra compiler C. CMake tìm Qt Widgets, X11 và CEF. Target App liên kết `libcef_dll_wrapper` và `libcef.so`.
3. CMake tạo symlink cho các tài nguyên CEF cạnh executable, gồm các file runtime, ICU, `.pak` và `locales/`. App tìm chúng từ thư mục chứa executable. Giữ thư mục CEF đã giải nén ở vị trí mà symlink trỏ tới. [Script build](../scripts/build.sh) · [Module CMake CEF](../secure-browser-app/cmake/cef.cmake)

Trong Qt Creator, mở `secure-browser-app/CMakeLists.txt`, chọn kit Desktop Qt 6 và cấu hình **Release**. Trong cấu hình CMake, đặt `CMAKE_PREFIX_PATH` tới thư mục SDK đã cài và `CEF_ROOT` thành đường dẫn tuyệt đối mà lệnh dưới đây in ra.

```bash
./scripts/fetch-cef-linux64.sh
```

## 2. Khởi tạo và quản lý vòng đời Chromium

### 2.1. Khởi động và xử lý vòng lặp

1. `main()` tạo `CefRuntime` rồi gọi `CefExecuteProcess()` trước khi tạo `QApplication`. Tiến trình con như renderer kết thúc với mã CEF trả về. Tiến trình browser nhận `-1` và đi tiếp vào `runBrowser()`. [main.cpp](../secure-browser-app/ui/main.cpp) · [Vòng đời CEF](https://github.com/chromiumembedded/cef/blob/master/docs/general_usage.md)
2. `runBrowser()` chọn `xcb` mặc định nếu `QT_QPA_PLATFORM` chưa được đặt. Sau khi tạo `QApplication` và kiểm tra URL đầu vào, hàm lấy kết nối `Display*` qua `QNativeInterface::QX11Application`. Kết nối này thuộc Qt và được `BrowserSession` dùng khi resize. App tạo profile tạm cho phiên browser. [main.cpp](../secure-browser-app/ui/main.cpp#L18) · [browser_session.cpp](../secure-browser-app/cef/browser/browser_session.cpp#L7)
3. `CefRuntime::initialize()` thiết lập `root_cache_path`, thư mục tài nguyên và `locales`, rồi gọi `CefInitialize()`. Trong quá trình khởi tạo, `OnBeforeCommandLineProcessing()` đặt `ozone-platform=x11` cho tiến trình browser. Nếu khởi tạo thất bại, `runBrowser()` trả mã từ `CefGetExitCode()`. [cef_runtime.cpp](../secure-browser-app/cef/runtime/cef_runtime.cpp#L3) · [main.cpp](../secure-browser-app/ui/main.cpp#L46)
4. App tạo `BrowserSession` và `MainWindow`, rồi chạy `QApplication::exec()`. Timer Qt gọi `CefDoMessageLoopWork()` theo chu kỳ 10 ms để CEF xử lý công việc trên cùng thread UI. Khi `OnContextInitialized()` đã đánh dấu runtime sẵn sàng, callback timer dùng `hasStarted` để gọi `show()` và `startBrowser()` đúng một lần. Nếu sau 15 giây App chưa bắt đầu tạo browser, App thoát với mã `1`. [main.cpp](../secure-browser-app/ui/main.cpp#L56) · [cef_runtime.cpp](../secure-browser-app/cef/runtime/cef_runtime.cpp#L17)

```plantuml
@startuml
title Khởi động Qt và CEF
participant "main() / runBrowser()" as App
participant QApplication as Qt
participant CefRuntime as Runtime
participant "CEF" as CEF
participant MainWindow as Window

App -> Runtime : Tạo CefRuntime
App -> CEF : CefExecuteProcess(args, runtime, nullptr)
alt Tiến trình con
    CEF --> App : Mã thoát >= 0
    App -> App : Trả mã thoát
else Tiến trình browser
    CEF --> App : -1
    App -> Qt : Tạo QApplication với xcb mặc định
    App -> Qt : Lấy Display* qua QX11Application
    App -> App : Chuẩn bị profile tạm và đường dẫn tài nguyên
    App -> Runtime : initialize(...)
    Runtime -> CEF : CefInitialize(...)
    CEF -> Runtime : OnBeforeCommandLineProcessing()
    Runtime --> CEF : Thêm ozone-platform=x11
    CEF --> Runtime : Kết quả khởi tạo
    alt Khởi tạo thành công
        App -> App : Tạo BrowserSession(Display*)
        App -> Window : Tạo MainWindow(browser)
        App -> Qt : Đặt timeout 15 giây, bật QTimer 10 ms, gọi exec()
        loop Khi event loop Qt đang chạy
            Qt -> App : QTimer::timeout
            App -> CEF : CefDoMessageLoopWork()
            opt Context browser đã sẵn sàng
                CEF -> Runtime : OnContextInitialized()
                Runtime -> Runtime : m_isReady = true
            end
            App -> Runtime : isReady()
            opt isReady() và chưa tạo browser
                App -> App : hasStarted = true
                App -> Window : show()
                App -> Window : startBrowser(initialUrl)
                ref over Window, CEF : Tạo cửa sổ Chromium con trong browserView
            end
        end
    else Khởi tạo thất bại
        App -> CEF : CefGetExitCode()
        App -> App : Trả mã thoát
    end
end
@enduml
```

### 2.2. Đóng browser và giải phóng tài nguyên

1. Lần đầu `MainWindow::closeEvent()` gọi `BrowserSession::requestClose()`, session đặt `m_isClosing = true` rồi yêu cầu `CloseBrowser(true)`. Trong thời gian còn giữ `CefBrowser`, `requestClose()` trả `true` để Qt giữ cửa sổ. `isActive()` giúp dừng các lệnh resize và điều hướng trong giai đoạn này. [mainwindow.cpp](../secure-browser-app/ui/mainwindow.cpp#L74) · [browser_session.cpp](../secure-browser-app/cef/browser/browser_session.cpp#L65)
2. `BrowserClient::OnBeforeClose()` gọi callback đã đăng ký trong `BrowserSession`. Callback bỏ tham chiếu `m_browser` và yêu cầu Qt lên lịch `close()` bằng `QTimer::singleShot(0, ...)`, sau khi callback CEF kết thúc. [browser_client.cpp](../secure-browser-app/cef/client/browser_client.cpp#L3) · [browser_session.cpp](../secure-browser-app/cef/browser/browser_session.cpp#L19) · [mainwindow.cpp](../secure-browser-app/ui/mainwindow.cpp#L29)
3. Khi Qt xử lý `close()` lần tiếp theo, `requestClose()` trả `false`. Qt chấp nhận sự kiện và gọi `QApplication::quit()`. Khi `exec()` trả về, `runBrowser()` hủy timer, `MainWindow` và `BrowserSession` theo thứ tự ngược lúc tạo, sau đó gọi `CefShutdown()`. [mainwindow.cpp](../secure-browser-app/ui/mainwindow.cpp#L74) · [main.cpp](../secure-browser-app/ui/main.cpp#L56)

```plantuml
@startuml
title Đóng browser và dừng CEF
actor "Người dùng" as User
participant MainWindow as Window
participant BrowserSession as Session
participant "CEF / CefBrowserHost" as CEF
participant BrowserClient as Client
participant "Vòng lặp Qt" as Qt
participant "runBrowser()" as App

User -> Window : Đóng cửa sổ
Window -> Session : requestClose()
Session -> Session : m_isClosing = true
Session -> CEF : CloseBrowser(true)
Session --> Window : true
Window -> Window : QCloseEvent::ignore()
CEF -> Client : OnBeforeClose(browser)
Client -> Session : m_onClosed()
Session -> Session : m_browser = nullptr
Session -> Window : onClosed()
Window -> Qt : QTimer::singleShot(0, ...)
Qt -> Window : close() → closeEvent()
Window -> Session : requestClose()
Session --> Window : false
Window -> Window : QCloseEvent::accept()
Window -> Qt : QApplication::quit()
Qt --> App : exec() trả về
App -> App : Hủy timer, MainWindow và BrowserSession
App -> CEF : CefShutdown()
@enduml
```

## 3. Nhúng vùng hiển thị Chromium vào Qt

1. Qt tạo `MainWindow`, một `QMainWindow`. `m_ui->setupUi(this)` dựng form từ `mainwindow.ui`, trong đó `browserView` là `QFrame` (một lớp con của `QWidget`). Layout của Qt cấp kích thước cho vùng này. [mainwindow.ui](../secure-browser-app/ui/mainwindow.ui#L90) · [mainwindow.cpp](../secure-browser-app/ui/mainwindow.cpp#L10)
2. Constructor đặt `Qt::WA_NativeWindow` cho `browserView` để vùng này có cửa sổ native. `startBrowser()` ẩn `browserPlaceholder`, gọi `browserView->winId()` lấy XID của cửa sổ Qt, đồng thời tính chiều rộng và chiều cao theo pixel bằng các hàm `getPixelWidth()` và `getPixelHeight()`. [mainwindow.cpp](../secure-browser-app/ui/mainwindow.cpp#L59) · [Native widgets trong Qt](https://doc.qt.io/qt-6/qwidget.html#native-widgets-vs-alien-widgets)
3. `BrowserSession::start()` gọi `SetAsChild(parentXid, CefRect(0, 0, width, height))`. `CefRect` đặt cửa sổ con tại gốc `(0, 0)` bên trong cửa sổ cha. Session chọn `CEF_RUNTIME_STYLE_ALLOY` và gọi `CefBrowserHost::CreateBrowserSync()` với `BrowserClient` và URL ban đầu. [browser_session.cpp](../secure-browser-app/cef/browser/browser_session.cpp#L30)
4. CEF tạo cửa sổ Chromium con dưới cửa sổ native của `browserView`. `BrowserSession` giữ `CefRefPtr<CefBrowser>` để điều hướng, lấy handle của cửa sổ con khi resize và đóng browser. Khi tạo thành công, `MainWindow` bật nút Reload. `BrowserClient::OnBeforePopup()` hủy yêu cầu mở thêm browser popup để App giữ một vùng hiển thị. [browser_session.cpp](../secure-browser-app/cef/browser/browser_session.cpp#L30) · [mainwindow.cpp](../secure-browser-app/ui/mainwindow.cpp#L59) · [browser_client.cpp](../secure-browser-app/cef/client/browser_client.cpp#L27)

```plantuml
@startuml
title Tạo cửa sổ Chromium bên trong browserView
participant "runBrowser()" as App
participant MainWindow as Window
participant "Ui::MainWindow / browserView" as View
participant BrowserSession as Session
participant "CEF" as CEF
participant "X11 / XWayland" as Display

App -> Window : Tạo MainWindow(browser)
Window -> View : setupUi(this) tạo QFrame browserView
Window -> View : setAttribute(Qt::WA_NativeWindow)
Window -> View : installEventFilter(this)
... CEF đã sẵn sàng ...
App -> Window : show()
App -> Window : startBrowser(initialUrl)
Window -> View : Ẩn browserPlaceholder
Window -> View : browserView->winId()
View --> Window : XID của cửa sổ cha
Window -> Window : getPixelWidth() và getPixelHeight()
Window -> Session : start(parentXid, widthPx, heightPx, url)
Session -> Session : CefWindowInfo::SetAsChild(parentXid, bounds)
Session -> Session : Chọn CEF_RUNTIME_STYLE_ALLOY
Session -> CEF : CefBrowserHost::CreateBrowserSync(...)
alt Tạo browser thành công
    CEF -> Display : Tạo cửa sổ Chromium con dưới parentXid
    CEF --> Session : CefRefPtr<CefBrowser>
    Session --> Window : true
    Window -> View : Bật nút Reload
else Tạo browser thất bại
    CEF --> Session : nullptr
    Session --> Window : false
    Window --> App : startBrowser() trả false
    App -> App : Báo lỗi và gọi QApplication::exit(1)
end
@enduml
```

## 4. Đồng bộ sự kiện giữa Qt và Chromium

### 4.1. Chuột, bàn phím và focus

1. Khi người dùng di chuột, bấm hoặc cuộn trong vùng trang web, hệ thống cửa sổ phân phối sự kiện tới cửa sổ Chromium con. Chromium xử lý hover, click, scroll và các sự kiện DOM tương ứng. Luồng input của trang bắt đầu ở cửa sổ native của Chromium. [Đặc tả sự kiện X11](https://www.x.org/releases/X11R7.6/doc/libX11/specs/libX11/libX11.html)
2. Khi cửa sổ Chromium có focus bàn phím, Chromium nhận phím và chuyển chúng tới nội dung trang. Nếu một ô nhập trên trang đang có focus, Chromium nhập chữ vào ô đó. Focus của cửa sổ X11 và focus của phần tử HTML là hai lớp trạng thái. Việc chuyển focus giữa thanh điều hướng và vùng web dựa trên xử lý mặc định của Qt, Chromium và hệ thống cửa sổ. [Đặc tả focus X11](https://www.x.org/docs/X11/xlib.pdf#page=247)
3. Khi người dùng bấm một nút Qt hoặc đưa focus vào `addressEdit`, Qt xử lý sự kiện bằng widget tương ứng. App kết nối các signal `clicked` và `returnPressed` tới lệnh điều hướng ở mục 4.3. Event filter của `MainWindow` theo dõi riêng `QEvent::Resize` của `browserView`. [mainwindow.cpp](../secure-browser-app/ui/mainwindow.cpp#L10) · [mainwindow.cpp](../secure-browser-app/ui/mainwindow.cpp#L67)

```plantuml
@startuml
title Phân phối input và focus giữa trang web và thanh điều hướng
actor "Người dùng" as User
participant "X11 / XWayland" as Display
participant "Cửa sổ Chromium con" as Chromium
participant "Trang web / DOM" as Page
participant "Qt Widgets" as Qt
participant MainWindow as Window

alt Thao tác trong vùng web
    User -> Display : Di chuột, bấm hoặc cuộn
    Display -> Chromium : Sự kiện con trỏ tại cửa sổ con
    Chromium -> Page : Xử lý hover, click, scroll theo nội dung
    opt Cửa sổ Chromium có focus bàn phím
        User -> Display : Nhấn hoặc nhả phím
        Display -> Chromium : Sự kiện bàn phím native
        Chromium -> Page : Xử lý phím tại phần tử đang focus
    end
else Thao tác trên thanh điều hướng
    User -> Display : Bấm nút hoặc gõ vào ô địa chỉ đang focus
    Display -> Qt : Sự kiện native của vùng Qt
    Qt -> Qt : Xử lý widget và focus Qt
    opt Bấm nút điều hướng hoặc Enter trong ô địa chỉ
        Qt -> Window : clicked() hoặc returnPressed()
        ref over Qt, Window : App gọi lệnh điều hướng ở mục 4.3
    end
end
@enduml
```

### 4.2. Resize vùng hiển thị

1. Sau khi kích thước cửa sổ thay đổi, layout Qt tính lại vùng `browserView`. `MainWindow::eventFilter()` nhận `QEvent::Resize` của frame này. [mainwindow.cpp](../secure-browser-app/ui/mainwindow.cpp#L67)
2. Qt trả chiều rộng và chiều cao theo đơn vị logic. App nhân từng chiều với `devicePixelRatioF()`, làm tròn bằng `qRound()` và giới hạn tối thiểu `1` pixel. Ví dụ, `800 × 500` ở hệ số `1,5` trở thành `1200 × 750` pixel để truyền cho X11. [mainwindow.cpp](../secure-browser-app/ui/mainwindow.cpp#L83) · [High DPI trong Qt](https://doc.qt.io/qt-6/highdpi.html)
3. Nếu browser đang hoạt động và có handle cửa sổ con, `BrowserSession::resize()` gọi `XResizeWindow()` với **XID của Chromium**, rồi `XFlush()` để gửi yêu cầu đang chờ tới server X11. Chromium nhận thay đổi kích thước và vẽ lại nội dung theo vùng hiển thị mới. [browser_session.cpp](../secure-browser-app/cef/browser/browser_session.cpp#L40) · [Tài liệu Xlib](https://www.x.org/releases/X11R7.6/doc/libX11/specs/libX11/libX11.html)

```plantuml
@startuml
title Đồng bộ kích thước Qt với cửa sổ Chromium
actor "Người dùng" as User
participant "Qt layout / browserView" as Qt
participant MainWindow as Window
participant BrowserSession as Session
participant "CEF / CefBrowserHost" as CEF
participant "X11 / XWayland" as Display

User -> Qt : Đổi kích thước cửa sổ
Qt -> Qt : Layout tính kích thước mới của browserView
Qt -> Window : eventFilter(browserView, QEvent::Resize)
Window -> Window : Tính widthPx và heightPx theo devicePixelRatioF()
Window -> Session : resize(widthPx, heightPx)
opt Browser đang hoạt động
    Session -> CEF : GetHost()->GetWindowHandle()
    CEF --> Session : Handle cửa sổ Chromium con
    opt Handle hợp lệ
        Session -> Display : XResizeWindow(display, childXid, widthPx, heightPx)
        Session -> Display : XFlush(display)
        Display -> CEF : Thông báo kích thước cửa sổ thay đổi
        CEF -> CEF : Cập nhật vùng hiển thị và vẽ nội dung
    end
end
@enduml
```

### 4.3. Điều hướng và cập nhật UI

1. **Nhập địa chỉ.** Kết nối `QLineEdit::returnPressed` với `MainWindow::parseAddress()`. Hàm bỏ khoảng trắng ở hai đầu, thêm `https://` nếu thiếu scheme và kiểm tra URL HTTP(S) có hostname hợp lệ. UI đưa URL đã encode tới `BrowserSession::navigate()`, rồi session gọi `GetMainFrame()->LoadURL()`. Khi nhập URL sai, status bar báo lỗi.
2. **Nối ba nút.** Back và Forward lần lượt gọi `GoBack()` và `GoForward()` khi lịch sử cho phép. Reload gọi `ReloadIgnoreCache()` để tải lại từ mạng khi cần. Nút Reload được bật sau khi browser tạo thành công.
3. **Đồng bộ thanh địa chỉ.** `BrowserClient::OnAddressChange()` cập nhật ô địa chỉ cho main frame. Luồng này áp dụng cả khi bấm link trong trang hoặc khi trang redirect. Địa chỉ của iframe giữ ở phạm vi frame.
4. **Cập nhật Back và Forward.** Callback `OnLoadingStateChange()` và thay đổi địa chỉ của main frame chuyển trạng thái lịch sử về `MainWindow`. UI gọi `setEnabled()` dựa trên hai cờ CEF trả về.
5. **Hiển thị lỗi tải.** `OnLoadError()` chuyển lỗi của main frame về `QStatusBar`. Trường hợp CEF hủy một lượt tải, chẳng hạn khi đổi hướng điều hướng trong lúc đang tải, dùng `ERR_ABORTED` và được bỏ qua.

[Signal/slot Qt](../secure-browser-app/ui/mainwindow.cpp) · [Lệnh điều hướng CEF](../secure-browser-app/cef/browser/browser_session.cpp) · [Callback từ Chromium](../secure-browser-app/cef/client/browser_client.cpp)

```plantuml
@startuml
title Điều hướng từ Qt và đồng bộ trạng thái do CEF trả về
actor "Người dùng" as User
participant "Widget Qt" as Controls
participant MainWindow as Window
participant BrowserSession as Session
participant "CEF / Chromium" as CEF
participant BrowserClient as Client

alt Nhập địa chỉ vào Qt
    User -> Controls : Nhập URL và nhấn Enter
    Controls -> Window : addressEdit.returnPressed()
    Window -> Window : parseAddress(text)
    alt URL HTTP(S) hợp lệ
        Window -> Session : navigate(url)
        Session -> CEF : GetMainFrame()->LoadURL(url)
    else URL không hợp lệ
        Window -> Controls : Hiện thông báo qua QStatusBar
    end
else Dùng các nút điều hướng
    User -> Controls : Bấm Back, Forward hoặc Reload
    Controls -> Window : clicked()
    Window -> Session : goBack(), goForward() hoặc reload()
    Session -> CEF : Gọi thao tác tương ứng khi đủ điều kiện
else Bấm link trong trang
    User -> CEF : Bấm link qua cửa sổ Chromium con
    CEF -> CEF : Điều hướng và theo redirect nếu có
end
opt Địa chỉ của main frame thay đổi
    CEF -> Client : OnAddressChange() với frame chính
    Client -> Window : onAddressChange(url) và onHistoryChange(...)
    Window -> Controls : Cập nhật addressEdit và trạng thái Back/Forward
end
opt Trạng thái tải thay đổi
    CEF -> Client : OnLoadingStateChange(...)
    Client -> Window : onHistoryChange(canGoBack, canGoForward)
    Window -> Controls : Cập nhật trạng thái Back/Forward
end
opt Main frame gặp lỗi tải khác ERR_ABORTED
    CEF -> Client : OnLoadError(...)
    Client -> Window : onLoadError(message)
    Window -> Controls : Hiện thông báo qua QStatusBar
end
@enduml
```

## 5. Build và kiểm tra

```bash
./scripts/build.sh all
./build/app/bin/secure_browser_demo --url https://example.com/
```

Chạy executable trực tiếp để mở `about:blank`. Có thể dùng một URL HTTP(S) loopback để kiểm tra bằng trang do bạn kiểm soát.

| Kiểm tra | Kết quả mong đợi |
|---|---|
| Mở trang | Chromium hiển thị nội dung trong frame. Form gốc vẫn mở và chỉnh được trong Qt Creator Designer. |
| Điều hướng | Mở hai trang sau khi nhấn Enter. Bấm Back rồi Forward và đối chiếu nội dung cùng thanh địa chỉ. |
| Link và redirect | Bấm link có redirect. Sau khi tải xong, thanh địa chỉ hiển thị URL đích. |
| Reload | Trang hiện tại được yêu cầu tải lại. |
| URL lỗi | Nhập `file:///tmp/page.html` để thấy thông báo yêu cầu URL HTTP(S). |
| Chuột, phím và focus | Bấm và cuộn trong trang có nội dung dài. Bấm một ô nhập trong trang và gõ chữ. Bấm thanh địa chỉ rồi gõ để kiểm tra focus quay về `addressEdit`. |
| Resize và đóng | Chromium co giãn theo cửa sổ. Đóng cửa sổ và kiểm tra tiến trình thoát. |

Đã kiểm tra trên Xvfb với HTTP loopback. App nhận click và cuộn trong trang, nhập chữ, xử lý `Ctrl+A` và `Tab` giữa hai ô nhập web, rồi chuyển về ô địa chỉ khi người dùng bấm thanh điều hướng. Link có redirect, Back, Forward và Reload hoạt động. Cửa sổ Chromium con đổi kích thước theo Qt và App thoát với mã `0` khi đóng.

Nếu App báo lỗi `The SUID sandbox helper binary was found` khi chạy trên máy phát triển, xem [chẩn đoán và sửa quyền chrome-sandbox](issue.md#cef-dừng-khi-khởi-động-do-quyền-của-chrome-sandbox).
