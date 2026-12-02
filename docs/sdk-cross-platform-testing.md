# Kiểm thử Secure Browser SDK đa nền tảng

Dùng cùng một commit để build, cài và chạy test SDK trên **Linux, Windows và macOS**. Bắt đầu từ thư mục `secure-browser-sdk/` để kiểm thử SDK độc lập. App Qt/CEF hiện dùng Linux và X11, nên smoke test của app là bài tích hợp riêng trên Linux. [CMake SDK](../secure-browser-sdk/CMakeLists.txt) · [CMake app](../secure-browser-app/CMakeLists.txt)

## 1. Chọn ma trận kiểm thử

| Hệ điều hành | Công cụ và kiến trúc kiểm thử ban đầu |
|---|---|
| Linux | GCC, x86_64 |
| Windows | MSVC, x64 |
| macOS | Apple Clang, arm64 |

Ghi lại commit, compiler, hệ điều hành và kiến trúc trong log. Build chéo có thể xác nhận toolchain tạo được binary. Chạy test trực tiếp trên OS đích kiểm tra thêm liên kết động và hành vi runtime. [Runner GitHub hỗ trợ](https://docs.github.com/en/actions/how-tos/write-workflows/choose-where-workflows-run/choose-the-runner-for-a-job)

## 2. Thực hiện ba mức kiểm thử trên mỗi OS

| Mức | Thao tác | Điều kiện qua |
|---|---|---|
| **Build SDK** | Configure và build Release. | Build được cả target tĩnh và động. |
| **Chạy test SDK** | Chạy `sdk_static`, `sdk_shared` và `sdk_concurrency`. | Chương trình C gọi được API qua hai kiểu thư viện. Các rule, ngoại lệ, thống kê và việc đổi rule đồng thời đều qua test. |
| **Kiểm thử package đã cài** | Cài vào `stage/`, rồi dùng một project khác gọi `find_package(SecureBrowser)` và chạy hai executable link static/shared. | Public headers và CMake targets được export đầy đủ. Hai chương trình liên kết và chạy được trên OS đích. |

Các lệnh dưới đây chạy từ gốc repo trên từng hệ điều hành.

```bash
cmake -S secure-browser-sdk -B build-sdk -DCMAKE_BUILD_TYPE=Release
cmake --build build-sdk --config Release --parallel
ctest --test-dir build-sdk -C Release --output-on-failure --no-tests=error
cmake --install build-sdk --config Release --prefix stage
```

`CMAKE_BUILD_TYPE` đặt cấu hình cho generator một cấu hình. `--config Release` và `ctest -C Release` chọn cấu hình khi dùng generator nhiều cấu hình như Visual Studio. Khi dùng một thư mục build cho toolchain khác, tạo build directory riêng để có cache mới. [Lệnh build và install của CMake](https://cmake.org/cmake/help/latest/manual/cmake.1.html)

## 3. Mẫu GitHub Actions chạy SDK trên ba OS

Có thể đặt mẫu bên dưới vào `.github/workflows/sdk-cross-platform.yml`. Mỗi runner chạy các bước configure, build, CTest và install. `fail-fast: false` giữ kết quả của cả ma trận dù một job thất bại. [GitHub Actions matrix](https://docs.github.com/en/actions/reference/workflows-and-actions/workflow-syntax#jobsjob_idstrategymatrix) · [Checkout action](https://github.com/actions/checkout)

```yaml
name: SDK cross-platform

on:
  push:
  pull_request:
  workflow_dispatch:

permissions:
  contents: read

jobs:
  sdk:
    name: SDK on ${{ matrix.os }}
    runs-on: ${{ matrix.os }}
    strategy:
      fail-fast: false
      matrix:
        os: [ubuntu-24.04, windows-2022, macos-15]

    steps:
      - uses: actions/checkout@v6
        with:
          persist-credentials: false

      - name: Configure SDK
        run: cmake -S secure-browser-sdk -B build-sdk -DCMAKE_BUILD_TYPE=Release

      - name: Build static and shared libraries
        run: cmake --build build-sdk --config Release --parallel

      - name: Run SDK tests
        run: ctest --test-dir build-sdk -C Release --output-on-failure --no-tests=error

      - name: Install SDK
        run: cmake --install build-sdk --config Release --prefix "${{ github.workspace }}/stage"
```

## 4. Thêm bước test consumer sau khi cài

1. Dùng project C nhỏ trong [mốc test package SDK đã cài](build-secure-browser-sdk.md#moc-6).
2. Configure consumer với `-DCMAKE_PREFIX_PATH` trỏ tới đường dẫn tuyệt đối của `stage/`. Kiểm tra `SecureBrowser_DIR` trong `CMakeCache.txt` nằm dưới prefix này.
3. Build và chạy cả `consumer_static` và `consumer_shared`. Trên Windows, khi chạy consumer động, thêm thư mục có DLL, thường là `stage/bin`, vào `PATH` của tiến trình kiểm thử.
4. Khi test lỗi, đối chiếu bước thất bại. Lỗi configure thường nằm ở việc tìm package hoặc compiler. Lỗi link có thể nằm ở export symbol, import library hoặc C++ runtime. Lỗi khi chạy consumer động cần kiểm tra đường dẫn tìm thư viện.

## 5. Ghi nhận kết quả

Chỉ xác nhận một tổ hợp **OS, compiler, kiến trúc** khi cùng commit đã qua **build → CTest → install → chạy consumer tĩnh và động**. Repo đã kiểm chứng chuỗi này trên **Linux x86_64**. Windows và macOS là hai mục cần chạy để hoàn tất ma trận. [Triển khai và kiểm thử SDK](build-secure-browser-sdk.md)
