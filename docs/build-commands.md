# Lệnh build Secure Browser SDK và Qt client

Chạy các lệnh từ thư mục gốc repo. Quy trình chính là **build SDK kèm CEF → cài SDK → build Qt client**. Nếu đã có SDK 2.1.0 kèm CEF trong `stage/`, bắt đầu từ mục 2. Từ mục 4 trở đi là các lệnh cho từng nhu cầu riêng.

## 1. Build và cài SDK kèm CEF

Cần CMake 3.24 trở lên, Ninja, compiler hỗ trợ C++20 và thư viện phát triển X11 trên Linux x86_64. CMake tìm bản CEF 158 minimal đã giải nén trong `third_party/`. Nếu đặt CEF ở nơi khác, truyền thêm `-DCEF_ROOT=/duong-dan-tuyet-doi/cef`. [Thiết lập CEF](../secure-browser-sdk/cmake/cef.cmake)

### Dùng script của repo

```bash
./scripts/rebuild-sdk.sh
./scripts/install-sdk.sh
```

`rebuild-sdk.sh` cấu hình bản Release kèm CEF trong `build/sdk/` và chạy build với `--clean-first`. `install-sdk.sh` cài vào đường dẫn cố định `stage/secure-browser-sdk-browser-linux-x86_64/`. Khi cài lại, script giữ helper `chrome-sandbox` đã được đặt quyền SUID hoặc cấu hình bằng symlink.

Để cài gói vào `build/`, truyền đường dẫn cài đặt trực tiếp.

```bash
./scripts/install-sdk.sh "$PWD/build/sdk-install"
```

### Chạy từng bước bằng CMake

```bash
sdk_prefix="$PWD/stage/secure-browser-sdk-browser-linux-x86_64"

cmake -S secure-browser-sdk -B build/sdk -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DSB_BUILD_BROWSER=ON \
  -DSB_BUNDLE_CEF=ON

cmake --build build/sdk --parallel
cmake --install build/sdk --prefix "$sdk_prefix"
```

Cấu hình `SB_BUILD_BROWSER=ON` biên dịch browser API và tích hợp CEF. `SB_BUNDLE_CEF=ON` đưa CEF runtime và tài nguyên vào gói cài. Bước build tạo thư viện và subprocess. Bước install chép chúng cùng header C và metadata CMake vào prefix. Quy trình này dùng được khi cài vào một prefix mới. Khi cài đè lên prefix đã cấu hình sandbox helper, dùng script install để giữ helper hiện có.

### Kiểm tra gói đã cài

Gói mặc định nằm tại `stage/secure-browser-sdk-browser-linux-x86_64/`.

Tên thư mục cài và archive dùng hậu tố nền tảng. Shared library giữ SONAME `libsecure_browser.so.2` cho ABI browser SDK và `libsecure_browser_adblock.so.1` cho ABI AdBlock độc lập.

```text
secure-browser-sdk-browser-linux-x86_64/
├── include/
│   ├── secure_browser/
│   │   ├── secure_browser.h
│   │   ├── browser.h
│   │   └── adblock.h
│   └── secure_browser_adblock/
│       └── adblock.h
├── lib/
│   ├── libsecure_browser_static.a
│   ├── libsecure_browser.so
│   ├── libsecure_browser_adblock.a
│   ├── libsecure_browser_adblock.so
│   └── cmake/SecureBrowser/SecureBrowserConfig.cmake
├── bin/
│   ├── secure_browser_subprocess
│   ├── libcef.so
│   ├── chrome-sandbox
│   └── locales/
└── README.md
```

| Nhu cầu của client | Header C | Target CMake |
| --- | --- | --- |
| Điều khiển browser và bật/tắt AdBlock trên một SDK instance | `<secure_browser/browser.h>`, `<secure_browser/adblock.h>` | `SecureBrowser::static` hoặc `SecureBrowser::shared` |
| Nạp rule và xét request bằng bộ lọc AdBlock độc lập | `<secure_browser_adblock/adblock.h>` | `SecureBrowser::adblock_static` hoặc `SecureBrowser::adblock_shared` |

Trong CMake của client, gọi `find_package(SecureBrowser 2.1 CONFIG REQUIRED)` rồi link target phù hợp. Dùng `-DCMAKE_PREFIX_PATH="$sdk_prefix"` khi configure client. [Hướng dẫn cho client](../secure-browser-sdk/CLIENT_GUIDE.md)

Chạy các test dưới đây để kiểm tra CEF callback và cả hai bộ C API qua thư viện tĩnh và động của gói đã cài. Chọn đường dẫn CEF đúng với bản đã dùng để build SDK nếu CEF nằm ngoài `third_party/`.

```bash
sdk_prefix="$PWD/stage/secure-browser-sdk-browser-linux-x86_64"
cef_root=$(realpath third_party/cef_binary_158*_linux64_minimal)

cmake -S secure-browser-sdk/src/cef_adapter/tests -B build/sdk-package-tests -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$sdk_prefix" \
  -DCEF_ROOT="$cef_root"
cmake --build build/sdk-package-tests --parallel
ctest --test-dir build/sdk-package-tests --output-on-failure
```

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
sdk_prefix="$PWD/stage/secure-browser-sdk-browser-linux-x86_64"

cmake -S secure-browser-client-qt -B secure-browser-client-qt/build/manual -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH="$sdk_prefix"

cmake --build secure-browser-client-qt/build/manual --parallel
```

Trong **Qt Creator**, mở `secure-browser-client-qt/CMakeLists.txt`, chọn **Desktop Qt 6 (CMake preset)** và bấm **Configure Project**. Dùng **Ctrl+B** để build và **Ctrl+R** để chạy.

## 3. Chạy và kiểm tra browser

```bash
./secure-browser-client-qt/build/desktop/bin/secure_browser_qt_client \
  --url https://example.com/
```

Với cấu hình thủ công ở mục 2, executable nằm trong `secure-browser-client-qt/build/manual/bin/`. Phiên đồ họa cần X11 hoặc XWayland. Kiểm tra tải trang, thanh địa chỉ, quay lại, đi tới, tải lại và đóng cửa sổ. Nếu CEF báo lỗi `chrome-sandbox`, xem hướng dẫn cấu hình helper. [README của Qt client](../secure-browser-client-qt/README.md#sửa-lỗi-the-suid-sandbox-helper-binary-was-found-but-is-not-configured-correctly)

## 4. Build SDK core

Dùng cấu hình này để kiểm thử API quản lý instance và phiên bản độc lập với CEF. Hai thư viện được build trong `build/sdk-core/`.

```bash
cmake -S secure-browser-sdk -B build/sdk-core -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DSB_BUILD_BROWSER=OFF \
  -DSB_BUNDLE_CEF=OFF

cmake --build build/sdk-core --parallel
cmake --install build/sdk-core --prefix "$PWD/build/sdk-core-package"
```

Gói core-only cài `<secure_browser/secure_browser.h>`, hai thư viện SDK core và cấu hình CMake vào `build/sdk-core-package/`.

## 5. Build riêng các module SDK

Sau khi configure SDK như mục 1, dùng các target dưới đây để tạo từng archive nội bộ. CMake của SDK tái sử dụng object đã biên dịch để gom vào hai thư viện phát hành. Client tiếp tục link `SecureBrowser::static` hoặc `SecureBrowser::shared` từ package đã cài.

```bash
cmake --build build/sdk --parallel --target \
  secure_browser_sdk_core \
  secure_browser_cef_runtime \
  secure_browser_browser_manager \
  secure_browser_cef_adapter \
  secure_browser_security_manager \
  secure_browser_adblock
```

| Target | Archive trong thư mục build SDK |
| --- | --- |
| `secure_browser_sdk_core` | `src/sdk_core/libsecure_browser_sdk_core.a` |
| `secure_browser_cef_runtime` | `src/cef_runtime/libsecure_browser_cef_runtime.a` |
| `secure_browser_browser_manager` | `src/browser_manager/libsecure_browser_browser_manager.a` |
| `secure_browser_cef_adapter` | `src/cef_adapter/libsecure_browser_cef_adapter.a` |
| `secure_browser_security_manager` | `src/security_manager/libsecure_browser_security_manager.a` |
| `secure_browser_adblock` | `src/security_manager/adblock/libsecure_browser_adblock.a` |

Với bản core-only ở mục 4, build target `secure_browser_sdk_core` trong `build/sdk-core`.

## 6. Tạo archive SDK kèm CEF

Dùng kết quả build từ mục 1. Cài vào thư mục đóng gói riêng để lấy runtime trực tiếp từ bộ CEF dùng khi build.

```bash
bundle=secure-browser-sdk-browser-linux-x86_64
package_dir="$PWD/build/sdk-package"

cmake --install build/sdk --prefix "$package_dir/$bundle"
tar -C "$package_dir" -czf "$package_dir/$bundle.tar.gz" "$bundle"
(
  cd "$package_dir"
  sha256sum "$bundle.tar.gz" > "$bundle.tar.gz.sha256"
  sha256sum -c "$bundle.tar.gz.sha256"
)
```
