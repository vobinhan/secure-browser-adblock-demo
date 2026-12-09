# Lệnh build Secure Browser SDK và Qt client

Chạy các lệnh từ thư mục gốc repo. Quy trình chính là **build SDK kèm CEF → cài SDK → build Qt client**. Nếu đã có SDK 1.1.0 kèm CEF trong `stage/`, bắt đầu từ mục 2. Từ mục 4 trở đi là các lệnh cho từng nhu cầu riêng.

## 1. Build và cài SDK kèm CEF

Cần CMake 3.24 trở lên, Ninja, compiler hỗ trợ C++20 và thư viện phát triển X11 trên Linux x86_64. CMake tìm bản CEF 158 minimal đã giải nén trong `third_party/`. Nếu đặt CEF ở nơi khác, truyền thêm `-DCEF_ROOT=/duong-dan-tuyet-doi/cef`. [Thiết lập CEF](../secure-browser-sdk/cmake/cef.cmake)

```bash
sdk_prefix="$PWD/stage/secure-browser-sdk-browser-1.1.0-linux-x86_64"

cmake -S secure-browser-sdk -B build/sdk -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DSB_BUILD_BROWSER=ON \
  -DSB_BUNDLE_CEF=ON

cmake --build build/sdk --parallel
cmake --install build/sdk --prefix "$sdk_prefix"
```

Để dọn các output build, biên dịch lại và cài SDK, chạy hai script theo thứ tự.

```bash
./scripts/rebuild-sdk.sh
./scripts/install-sdk.sh
```

`rebuild-sdk.sh` ghi kết quả vào `build/sdk/`. `install-sdk.sh` lấy phiên bản từ bản build và cài vào `stage/secure-browser-sdk-browser-<version>-linux-x86_64/`. Khi cài lại, script giữ helper `chrome-sandbox` đã được đặt quyền SUID hoặc cấu hình bằng symlink. Có thể chọn nơi cài khác bằng `./scripts/install-sdk.sh /duong-dan/cai-sdk` và dùng đường dẫn đó làm `CMAKE_PREFIX_PATH` khi build client.

CMake build cả `libsecure_browser_static.a` và `libsecure_browser.so`. Thư mục cài đặt chứa public header, CEF runtime trong `bin/` và `lib/cmake/SecureBrowser/SecureBrowserConfig.cmake` để client tìm SDK.

## 2. Build Qt client

Client cần Qt 6 Widgets từ 6.2 trở lên. Preset `desktop` chọn Ninja, cấu hình Debug và dùng đường dẫn SDK ở mục 1. [CMakePresets.json](../secure-browser-client-qt/CMakePresets.json)

```bash
(
  cd secure-browser-client-qt
  cmake --preset desktop
  cmake --build --preset desktop --parallel
)
```

Nếu cài SDK ở đường dẫn khác hoặc cấu hình thủ công, chỉ định prefix đã cài SDK. Đổi giá trị `sdk_prefix` theo máy của bạn.

```bash
sdk_prefix="$PWD/stage/secure-browser-sdk-browser-1.1.0-linux-x86_64"

cmake -S secure-browser-client-qt -B secure-browser-client-qt/build/manual -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH="$sdk_prefix"

cmake --build secure-browser-client-qt/build/manual --parallel
```

Trong **Qt Creator**, mở `secure-browser-client-qt/CMakeLists.txt`, chọn **Desktop Qt 6 (CMake preset)** và bấm **Configure Project**. Dùng **Ctrl+B** để build và **Ctrl+R** để chạy.

## 3. Chạy và kiểm tra AdBlock

```bash
./secure-browser-client-qt/build/desktop/bin/secure_browser_qt_client
```

Với cấu hình thủ công ở mục 2, executable nằm trong `secure-browser-client-qt/build/manual/bin/`. Phiên đồ họa cần X11 hoặc XWayland. Nếu CEF báo lỗi `chrome-sandbox`, xem hướng dẫn cấu hình helper. [README của Qt client](../secure-browser-client-qt/README.md#sửa-lỗi-the-suid-sandbox-helper-binary-was-found-but-is-not-configured-correctly)

Để thử trang chặn với bộ rule mẫu của repo, chọn file dùng cho lần chạy bằng `--rules`.

```bash
./secure-browser-client-qt/build/desktop/bin/secure_browser_qt_client \
  --rules "$PWD/secure-browser-client-qt/adblock.rules" \
  --url https://ads.example.test/
```

## 4. Tạo hoặc cập nhật EasyList

Lần build đầu tạo `easylist.rules` cạnh executable. Để nhập lại danh sách mới, build target `update_easylist` rồi mở lại client.

```bash
cmake --build secure-browser-client-qt/build/desktop --target update_easylist
```

Để build từ file EasyList đã tải về, đặt đường dẫn tuyệt đối trong `SB_EASYLIST_SOURCE`.

```bash
(
  cd secure-browser-client-qt
  cmake --preset desktop -DSB_EASYLIST_SOURCE=/duong-dan-tuyet-doi/easylist.txt
  cmake --build --preset desktop --parallel
)
```

Đặt lại `-DSB_EASYLIST_SOURCE=` ở lần configure tiếp theo để target cập nhật lấy lại dữ liệu từ nguồn trực tuyến.

## 5. Build SDK chỉ có AdBlock

Dùng cấu hình này để kiểm thử C API AdBlock độc lập. Hai thư viện được build trong `build/sdk-core/`.

```bash
cmake -S secure-browser-sdk -B build/sdk-core -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DSB_BUILD_BROWSER=OFF \
  -DSB_BUNDLE_CEF=OFF

cmake --build build/sdk-core --parallel
```

## 6. Tạo archive SDK kèm CEF

Dùng kết quả build từ mục 1. Cài vào thư mục đóng gói riêng để lấy runtime trực tiếp từ bộ CEF dùng khi build.

```bash
bundle=secure-browser-sdk-browser-1.1.0-linux-x86_64
package_dir="$PWD/build/sdk-package"

cmake --install build/sdk --prefix "$package_dir/$bundle"
tar -C "$package_dir" -czf "$package_dir/$bundle.tar.gz" "$bundle"
(
  cd "$package_dir"
  sha256sum "$bundle.tar.gz" > "$bundle.tar.gz.sha256"
  sha256sum -c "$bundle.tar.gz.sha256"
)
```

## 7. Build ví dụ C từ SDK đã cài

```bash
sdk_prefix="$PWD/stage/secure-browser-sdk-browser-1.1.0-linux-x86_64"
example_dir="$sdk_prefix/share/SecureBrowser/examples/bundled_client"

cmake -S "$example_dir" -B build/bundled-client -G Ninja \
  -DCMAKE_PREFIX_PATH="$sdk_prefix"

cmake --build build/bundled-client --parallel
```
