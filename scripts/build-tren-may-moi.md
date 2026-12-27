# Build Secure Browser trên máy mới (Ubuntu 24.04 x86_64)

Chạy các lệnh dưới đây trên **máy mới**, trong cùng một terminal Bash. Bản clone đã có source SDK, Qt client và bộ rule AdBlock. Phần cần chuẩn bị riêng là **CEF 158 Linux x86_64 minimal** vì Git bỏ qua thư mục `third_party/`. Khi CEF ở đúng vị trí, bạn có thể dùng nguyên cấu hình CMake của repo.

## 1. Cài công cụ và clone repo

```bash
sudo apt update
sudo apt install -y git openssh-client build-essential cmake ninja-build qt6-base-dev \
  libx11-dev libgtk-3-0t64 libnss3 libasound2t64 libgbm1

git clone https://github.com/vobinhan/secure-browser-adblock-demo.git
cd secure-browser-adblock-demo
```

## 2. Chuẩn bị CEF

Nếu máy cũ đã build thành công, bạn có thể chép nguyên thư mục CEF qua SSH. Thay `USER@IP_MAY_CU` bằng tài khoản và địa chỉ SSH của máy cũ. Thay `old_repo` bằng đường dẫn tuyệt đối tới thư mục **chứa** `third_party/` trên máy đó.

```bash
old_host='USER@IP_MAY_CU'
old_repo='/duong/dan/toi/secure-browser-demo'
cef_dir='cef_binary_158.0.6+g23f1736+chromium-158.0.8127.89_linux64_minimal'

mkdir -p third_party
scp -r "${old_host}:${old_repo}/third_party/${cef_dir}" third_party/
ls "third_party/$cef_dir/cmake/FindCEF.cmake" "third_party/$cef_dir/Release/libcef.so"
```

Khi lệnh `ls` hiển thị cả hai file, sang bước 3. CMake tự tìm CEF khi có đúng một thư mục `third_party/cef_binary_158*_linux64_minimal`. Nếu máy mới **đã có CEF giải nén ở nơi khác**, bỏ qua bước chép và đặt `CEF_ROOT` trước lần build đầu tiên. Biến này trỏ tới thư mục chứa cả `cmake/` và `Release/`. [Cách SDK tìm CEF](../secure-browser-sdk/cmake/cef.cmake)

```bash
export CEF_ROOT="/duong/dan/tuyet/doi/toi/thu-muc-cef-da-giai-nen"
```

## 3. Build SDK, cài package và build Qt client

Chạy lần lượt các lệnh sau từ thư mục gốc repo.

```bash
./scripts/rebuild-sdk.sh
./scripts/install-sdk.sh

cd secure-browser-client-qt
cmake --preset desktop
cmake --build --preset desktop --parallel
```

Script đầu build SDK Release vào `build/sdk/`. Script thứ hai cài header C, thư viện tĩnh, thư viện động và CEF runtime vào `stage/secure-browser-sdk-browser-linux-x86_64/`. Qt client dùng preset `desktop` để tìm package vừa cài và tạo executable ở `secure-browser-client-qt/build/desktop/bin/secure_browser_qt_client`. [Lệnh build và bố cục package](../docs/build-commands.md)

## 4. Chạy demo

Từ thư mục `secure-browser-client-qt/` của bước 3, chạy trong phiên đồ họa X11 hoặc XWayland.

```bash
./build/desktop/bin/secure_browser_qt_client --url https://example.com/
```

Nếu Chromium báo lỗi `The SUID sandbox helper binary was found, but is not configured correctly`, xem mục cấu hình `chrome-sandbox` trong [hướng dẫn Qt client](../secure-browser-client-qt/README.md#sửa-lỗi-the-suid-sandbox-helper-binary-was-found-but-is-not-configured-correctly).
