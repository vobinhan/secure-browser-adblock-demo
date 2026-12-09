# Áp dụng yêu cầu CMake cả khi chạy file trực tiếp bằng cmake -P.
cmake_minimum_required(VERSION 3.24)

# Lấy EasyList từ nguồn này khi không có file được truyền qua EASYLIST_INPUT.
set(easyListUrl "https://easylist.to/easylist/easylist.txt")

# Đọc các rule nội bộ để ghép vào cả bộ đã import lẫn bộ fallback.
set(baseRules "")
if(EASYLIST_BASE_RULES)
    file(READ "${EASYLIST_BASE_RULES}" baseRules)
endif()

# Xử lý lỗi import dựa trên cấu hình fallback của lệnh gọi.
function(reportImportFailure reason)
    if(NOT EASYLIST_ALLOW_FALLBACK)
        # Target cập nhật cần báo lỗi cho công cụ build.
        message(FATAL_ERROR "${reason}")
    endif()

    # Build mặc định báo cảnh báo và giữ đầu ra cũ nếu đã có.
    message(WARNING "${reason} Run the update_easylist target to try again.")
    if(NOT EXISTS "${EASYLIST_OUTPUT}")
        # Khi chưa có file nào, tạo đầu ra với các rule nội bộ.
        file(WRITE "${EASYLIST_OUTPUT}" "# EasyList unavailable.\n${baseRules}\n")
    endif()
endfunction()

# Tách thư mục đích từ đường dẫn file và tạo nếu cần.
get_filename_component(outputDir "${EASYLIST_OUTPUT}" DIRECTORY)
file(MAKE_DIRECTORY "${outputDir}")

# Sinh tên chung cho file tải và file rule tạm trong lần chạy này.
string(RANDOM LENGTH 12 nonce)
set(temporaryBase "${outputDir}/easylist-${nonce}")

# Dùng file đã tải nếu người gọi truyền EASYLIST_INPUT.
set(source "${EASYLIST_INPUT}")
if(NOT source)
    # Tải EasyList vào file tạm với xác minh TLS và giới hạn 20 giây.
    set(source "${temporaryBase}.txt")
    file(DOWNLOAD "${easyListUrl}" "${source}" TLS_VERIFY ON TIMEOUT 20
        STATUS downloadStatus)

    # STATUS chứa mã kết quả ở vị trí 0 và mô tả ở vị trí 1.
    list(GET downloadStatus 0 statusCode)
    if(NOT statusCode EQUAL 0)
        # Dọn dữ liệu tải dở, báo lỗi theo chế độ đã chọn và dừng bước import.
        file(REMOVE "${source}")
        list(GET downloadStatus 1 statusText)
        reportImportFailure("Could not download EasyList: ${statusText}.")
        return()
    endif()
endif()

# Xây regex cho nhãn domain ASCII và ký tự ^ theo cú pháp EasyList.
set(label "[A-Za-z0-9]([A-Za-z0-9-]*[A-Za-z0-9])?")
set(domain "${label}([.]${label})*[.][A-Za-z]([A-Za-z0-9-]*[A-Za-z0-9])?")
set(separator [=[\^]=])

# Đọc dòng đầu để kiểm tra định dạng và lấy các dòng chặn dạng ||domain^.
file(STRINGS "${source}" header LIMIT_COUNT 1)
file(STRINGS "${source}" candidates REGEX "^[|][|]${domain}${separator}$")

# Trích các ngoại lệ có host để tránh nhập rule chặn quá rộng.
set(exceptionPattern "^@@[|][|](${domain})(${separator}|[/$|]|$)")
file(STRINGS "${source}" exceptions REGEX "${exceptionPattern}")
if(NOT EASYLIST_INPUT)
    # Dọn file tải tạm sau khi lấy xong các dòng cần dùng.
    file(REMOVE "${source}")
endif()

# Kiểm tra dòng nhận diện Adblock Plus và có ít nhất một rule được hỗ trợ.
if(NOT header MATCHES "^\\[Adblock Plus( [0-9.]+)?\\]$" OR NOT candidates)
    reportImportFailure("EasyList has an invalid header or contains no supported rules.")
    return()
endif()

# Ghi nhận ngoại lệ để bỏ qua blocker chồng phạm vi, tránh tạo rule allow toàn cục.
foreach(exception IN LISTS exceptions)
    # Lấy host từ nhóm capture đầu tiên và chuyển về chữ thường để so sánh.
    string(REGEX MATCH "${exceptionPattern}" match "${exception}")
    string(TOLOWER "${CMAKE_MATCH_1}" host)
    set(exceptionHost_${host} TRUE)

    # Loại dần nhãn bên trái để đánh dấu các domain cha của host ngoại lệ.
    while(host MATCHES "^[^.]+[.](.+)$")
        set(host "${CMAKE_MATCH_1}")
        set(exceptionChild_${host} TRUE)
    endwhile()
endforeach()

# Khởi tạo số rule đã nhập, bộ đệm ghi và đường dẫn file đầu ra tạm.
set(count 0)
set(buffer "")
set(temporaryRules "${temporaryBase}.rules")

# Ghi thông tin nguồn, giấy phép và rule cục bộ lên đầu file.
file(WRITE "${temporaryRules}"
    "# The EasyList authors (https://easylist.to/)\n"
    "# Source: ${easyListUrl}\n"
    "# CC BY-SA 3.0: https://creativecommons.org/licenses/by-sa/3.0/\n"
    "# Combined with local default rules.\n"
    "${baseRules}\n"
    "# EasyList rules converted to block-domain.\n")
foreach(candidate IN LISTS candidates)
    # Bỏ hai ký tự | ở đầu và ký tự ^ ở cuối, rồi chuẩn hóa host.
    string(LENGTH "${candidate}" length)
    math(EXPR length "${length} - 3")
    string(SUBSTRING "${candidate}" 2 "${length}" host)
    string(TOLOWER "${host}" host)

    # Bỏ host quá dài, đã nhập hoặc có ngoại lệ ở một domain con.
    if(length GREATER 253 OR DEFINED exceptionChild_${host} OR DEFINED imported_${host})
        continue()
    endif()

    # Đổi dấu chấm thành dấu phân cách danh sách để duyệt từng nhãn.
    string(REPLACE "." ";" labels "${host}")
    set(isValid TRUE)
    set(suffix "${host}")
    foreach(label IN LISTS labels)
        # Loại host nếu nhãn quá dài hoặc một hậu tố trùng host ngoại lệ.
        string(LENGTH "${label}" length)
        if(length GREATER 63 OR DEFINED exceptionHost_${suffix})
            set(isValid FALSE)
            break()
        endif()

        # Bỏ nhãn bên trái để kiểm tra hậu tố tiếp theo.
        if(suffix MATCHES "^[^.]+[.](.+)$")
            set(suffix "${CMAKE_MATCH_1}")
        endif()
    endforeach()
    if(isValid)
        # Đánh dấu đã nhập, tăng số lượng và chuyển rule sang dạng block-domain.
        set(imported_${host} TRUE)
        math(EXPR count "${count} + 1")
        string(APPEND buffer "block-domain ${host}\n")

        # Ghi theo đợt để giới hạn kích thước bộ đệm trong bộ nhớ.
        string(LENGTH "${buffer}" length)
        if(length GREATER 16384)
            file(APPEND "${temporaryRules}" "${buffer}")
            set(buffer "")
        endif()
    endif()
endforeach()

# Xử lý trường hợp mọi rule ứng viên đều bị loại sau khi kiểm tra.
if(count EQUAL 0)
    file(REMOVE "${temporaryRules}")
    reportImportFailure("EasyList contains no importable domain rules.")
    return()
endif()

# Ghi phần còn lại, thay đầu ra bằng file hoàn chỉnh và in số rule đã nhập.
file(APPEND "${temporaryRules}" "${buffer}")
file(RENAME "${temporaryRules}" "${EASYLIST_OUTPUT}")
message(STATUS "Imported ${count} EasyList domain rules.")
