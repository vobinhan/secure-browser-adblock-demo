# C++ Coding Naming Convention

Tài liệu quy chuẩn đặt tên biến, hàm và kiểu dữ liệu trong dự án C++.

---

## 1. Quy tắc đặt tên Biến (Variables)

Sử dụng định dạng **`camelCase`** làm chuẩn chung, kết hợp với tiền tố để nhận diện phạm vi (scope) của biến.

| Loại biến | Định dạng | Tiền tố | Ví dụ chuẩn |
| :--- | :--- | :--- | :--- |
| **Biến cục bộ (Local)** | `camelCase` | *(Không)* | `itemCount`, `totalPrice`, `userName` |
| **Tham số hàm (Parameter)** | `camelCase` | *(Không)* | `void setAge(int age)` |
| **Biến thành viên (Member)** | `m_` + `camelCase` | `m_` | `m_age`, `m_userName`, `m_health` |
| **Biến tĩnh (Static)** | `s_` + `camelCase` | `s_` | `s_instanceCount`, `s_defaultConfig` |
| **Biến toàn cục (Global)** | `g_` + `camelCase` | `g_` | `g_screenWidth`, `g_isRunning` |
| **Biến Boolean (Đúng/Sai)** | `[Tiền tố phạm vi]` + `is/has/can` | `is` / `has` / `can` | `isValid`, `m_isDead`, `g_hasNetwork` |
| **Hằng số (Constant / Macro)** | `UPPER_SNAKE_CASE` | *(Viết hoa hết)* | `MAX_BUFFER_SIZE`, `PI`, `DEFAULT_PORT` |

---

## 2. Quy tắc đặt tên Hàm (Functions / Methods)

Sử dụng định dạng **`camelCase`** theo cấu trúc: **`Động từ + Danh từ`**.

| Nhóm chức năng | Quy tắc định dạng | Tiền tố gợi ý | Ví dụ chuẩn |
| :--- | :--- | :--- | :--- |
| **Hàm xử lý chung** | `camelCase` (Động từ + Danh từ) | *(Động từ)* | `calculateTax()`, `saveFile()`, `renderFrame()` |
| **Hàm lấy dữ liệu (Getter)** | `get` + Tên thuộc tính | `get` | `getUserName()`, `getAge()` |
| **Hàm gán dữ liệu (Setter)** | `set` + Tên thuộc tính | `set` | `setUserName()`, `setAge()` |
| **Hàm kiểm tra (`bool`)** | `is/has/can` + Trạng thái | `is`, `has`, `can` | `isEmpty()`, `hasPermission()`, `canExecute()` |
| **Hàm khởi tạo / Hủy** | `init/create/cleanup` + Đối tượng | `init`, `create`, `cleanup` | `initSystem()`, `createWindow()`, `cleanupData()` |
| **Hàm sự kiện (Callback)** | `on/handle` + Sự kiện | `on`, `handle` | `onClick()`, `handleTimeout()` |

---

## 3. Quy tắc đặt tên Kiểu dữ liệu (Types)

* **Class / Struct / Enum:** Sử dụng **`PascalCase`** (Viết hoa chữ cái đầu mỗi từ).
  * *Ví dụ:* `class PlayerController`, `struct Vector3D`, `enum ConnectionState`
* **Giá trị trong Enum:** Sử dụng **`UPPER_SNAKE_CASE`**.
  * *Ví dụ:* `STATE_CONNECTED`, `STATE_DISCONNECTED`

---

## 4. Ví dụ minh họa tổng hợp

```cpp
#include <string>

// Hằng số & Biến toàn cục
const int MAX_LOGIN_ATTEMPTS = 3;
bool g_isSystemReady = true;

// Class (PascalCase)
class UserAccount {
private:
    // Biến thành viên (m_) & Biến tĩnh (s_)
    std::string m_userName;
    int m_failedAttempts;
    bool m_isLocked;
    static int s_totalUsers;

public:
    // Hàm khởi tạo
    void initAccount(const std::string& userName) {
        m_userName = userName;
        m_failedAttempts = 0;
        m_isLocked = false;
        s_totalUsers++;
    }

    // Getter & Setter (camelCase)
    std::string getUserName() const { return m_userName; }
    void setUserName(const std::string& name) { m_userName = name; }

    // Hàm kiểm tra trả về bool
    bool isLocked() const { return m_isLocked; }

    // Hàm xử lý logic (Động từ + Danh từ)
    bool login(const std::string& inputPassword) {
        if (!g_isSystemReady || m_isLocked) {
            return false;
        }

        // Biến cục bộ (camelCase không tiền tố)
        bool isPasswordMatch = verifyPassword(inputPassword);
        
        if (!isPasswordMatch) {
            m_failedAttempts++;
            if (m_failedAttempts >= MAX_LOGIN_ATTEMPTS) {
                m_isLocked = true;
            }
            return false;
        }
        return true;
    }

private:
    bool verifyPassword(const std::string& password);
};
```
