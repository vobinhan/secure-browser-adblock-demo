# Nhật ký lỗi Secure Browser

## CEF dừng khi khởi động do quyền của chrome-sandbox

### Hiện tượng

Chạy `./build/app/bin/secure_browser_demo` từ gốc repo. App dừng trước khi mở cửa sổ và terminal báo lỗi `FATAL` trong `setuid_sandbox_host.cc`.

```text
The SUID sandbox helper binary was found, but is not configured correctly.
... chrome-sandbox is owned by root and has mode 4755.
Trace/breakpoint trap (core dumped)
```

### Nguyên nhân

Chromium tìm được `build/app/bin/chrome-sandbox` và từ chối khởi động khi kiểm tra quyền của helper. CMake tạo đường dẫn này dưới dạng symlink tới `Release/chrome-sandbox` trong gói CEF. Chromium kiểm tra quyền của **file đích**. File đã kiểm tra thuộc `vobinhan:vobinhan` và có mode `755`, trong khi helper cần thuộc UID `0` và có bit setuid. Cấu hình dùng ở đây là `root:root` và mode `4755`. [Mã CMake của App](../secure-browser-app/cmake/cef.cmake#L17) · [Kiểm tra helper trong Chromium](https://chromium.googlesource.com/chromium/src/+/464aa0583bd49069e60cec7f24b2f78cb5b19212/sandbox/linux/suid/client/setuid_sandbox_host.cc#171)

Để kiểm tra từ terminal dùng để chạy App, thực hiện các lệnh sau tại gốc repo.

```bash
sandboxLink="$PWD/build/app/bin/chrome-sandbox"
helper="$(readlink -e -- "$sandboxLink")"
printf '%s\n' "$helper"
stat -c 'owner=%U:%G mode=%a' -- "$helper"
findmnt -no TARGET,OPTIONS -T "$helper"
```

Khi kiểm tra trên máy phát triển, file đích nằm trên mount `/home` với tùy chọn `rw,relatime`. Shell có `NoNewPrivs=0`. Kết quả này tương ứng với cách xử lý đầu tiên bên dưới.

### Cách xử lý

**Khi filesystem của helper cho phép setuid**, xác nhận `helper` trỏ tới file `Release/chrome-sandbox` của đúng gói CEF đã tải và xác minh. Sau đó đổi owner trước, đặt mode sau.

```bash
sudo chown root:root -- "$helper" &&
    sudo chmod 4755 -- "$helper"
```

**Khi filesystem của helper có `nosuid`**, kernel bỏ qua bit setuid. Cài helper đã xác minh của cùng bản CEF vào một thư mục do root quản lý trên filesystem cho phép setuid, rồi cập nhật symlink cạnh executable. Ví dụ dưới đây dùng gói đang ghim trong repo. [Quy tắc thực thi setuid trên Linux](https://man7.org/linux/man-pages/man2/execve.2.html)

```bash
findmnt -no TARGET,OPTIONS -T /usr/local
installedHelper=/usr/local/lib/secure-browser-demo/cef-158.0.8127.89/chrome-sandbox
sudo install -D -o root -g root -m 4755 -- "$helper" "$installedHelper" &&
    ln -sfn -- "$installedHelper" "$sandboxLink"
```

Nếu dùng cách thứ hai, kiểm tra lại symlink sau khi clean hoặc chạy lại CMake. CMake có thể tạo lại link về gói CEF. Khi đổi phiên bản CEF, dùng helper đi kèm bản mới.

### Xác minh

```bash
stat -Lc 'owner=%U:%G mode=%a' -- "$sandboxLink"
findmnt -no TARGET,OPTIONS -T "$(readlink -e -- "$sandboxLink")"
./build/app/bin/secure_browser_demo
```

Kết quả mong đợi là `owner=root:root mode=4755`, filesystem cho phép setuid và App mở dưới tài khoản thường với sandbox Chromium bật. Nếu quyền đã đúng mà helper vẫn gặp lỗi nâng quyền, kiểm tra `NoNewPrivs` của môi trường chạy App bằng `grep '^NoNewPrivs:' /proc/self/status`. Linux cũng bỏ qua setuid khi giá trị này là `1`. [Quy tắc thực thi setuid trên Linux](https://man7.org/linux/man-pages/man2/execve.2.html)

Sau khi sửa trên máy phát triển, helper có owner `root:root` và mode `4755`. App chạy dưới tài khoản thường trên Xvfb, tải trang HTTP loopback, điều hướng và thoát với mã `0`. Log chạy đã qua kiểm tra lỗi khởi tạo sandbox.
