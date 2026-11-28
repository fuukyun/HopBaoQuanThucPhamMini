# Hộp bảo quản thực phẩm mini - Cấu trúc dự án

## Tổng quan dự án

Đây là một dự án điều khiển cho hộp bảo quản thực phẩm mini sử dụng công nghệ Peltier để tự động điều chỉnh nhiệt độ và cảnh báo khi có nguy cơ hỏng thực phẩm. Dự án được xây dựng trên vi điều khiển ESP32 với Arduino framework.

## Công nghệ sử dụng

- **Vi điều khiển**: ESP32 (Arduino framework)
- **Công cụ**: VS Code, PlatformIO, Wokwi Simulator
- **Linh kiện chính**: DS18B20 (cảm biến nhiệt độ), LCD 1602 I2C, còi, MOSFET + Peltier TEC1-12706
- **Thư viện**: OneWire, DallasTemperature, LiquidCrystal_I2C, WiFi, WebServer

## Cấu trúc dự án

```
HopBaoQuanThucPhamMini/
├── .vscode/                 # Cấu hình VS Code
├── lessons/                 # Các bài học/hướng dẫn
│   ├── bai1-basic/          # Bài 1: Cơ bản
│   ├── bai2-peltier/        # Bài 2: Peltier
│   ├── bai3-lcd/            # Bài 3: LCD
│   ├── bai4-lcd-coi/        # Bài 4: LCD và còi
│   └── bai5-hysteresis/     # Bài 5: Hysteresis
├── src/                     # Mã nguồn chính
│   └── main.cpp             # Tệp tin chính chứa toàn bộ mã nguồn
├── diagram.json             # Mô hình sơ đồ phần cứng (Wokwi)
├── CHUAN_KIEN_THUC.md       # Chuẩn kiến thức và hướng dẫn học tập
├── README.md                # Giới thiệu dự án
├── platformio.ini           # Cấu hình PlatformIO
├── wokwi.toml               # Cấu hình Wokwi
└── HopBaoQuanThucPham_BAO_GIA.xlsx  # Bảng giá linh kiện
```

## Chức năng chính

1. **Đo nhiệt độ**: Đo nhiệt độ mỗi giây, hiển thị lên LCD
2. **Điều khiển Peltier**: Tự bật/tắt Peltier với độ trễ (bật ≥ 5,5 °C, tắt ≤ 4,5 °C), giữ mỗi trạng thái tối thiểu 30 giây
3. **Cảnh báo**: Còi cảnh báo khi nhiệt độ > 8 °C hoặc khi cảm biến lỗi
4. **An toàn**: Tự tắt Peltier khi mất cảm biến (an toàn khi lỗi)
5. **Ghi log CSV**: Ghi dữ liệu qua Serial để vẽ đồ thị
6. **Xem nhiệt độ từ điện thoại**: Qua WiFi và trang web

## Mã nguồn chi tiết

### Các chân kết nối (Pin connections)

```cpp
const int CHAN_CAM_BIEN = 4;    // DS18B20 chân DQ
const int CHAN_TAI      = 25;   // LED tải giả -> sau này là MOSFET -> Peltier
const int CHAN_COI      = 26;   // Còi cảnh báo
const int CHAN_SDA      = 21;   // I2C dữ liệu
const int CHAN_SCL      = 22;   // I2C xung nhịp
```

### Các ngưỡng điều khiển

```cpp
const float NGUONG_BAT      = 5.5;   // T >= 5,5 °C -> BẬT Peltier
const float NGUONG_TAT      = 4.5;   // T <= 4,5 °C -> TẮT Peltier
const float NGUONG_CANH_BAO = 8.0;   // T >  8 °C   -> còi cảnh báo
const float NHIET_DO_MIN    = -30.0; // Ngoài khoảng này coi như số đo vô lý
const float NHIET_DO_MAX    = 70.0;
```

### Thời gian (ms)

```cpp
const unsigned long CHU_KY_DO          = 1000;   // Đo nhiệt độ mỗi 1 giây
const unsigned long THOI_GIAN_TOI_THIEU = 30000; // Peltier bật/tắt phải giữ ít nhất 30 giây
const unsigned long COI_CHAM           = 500;    // Quá nhiệt: kêu/tắt mỗi 0,5 giây
const unsigned long COI_NHANH          = 150;    // Lỗi cảm biến: kêu/tắt mỗi 0,15 giây
const int           TAN_SO_COI         = 2000;   // Hz
```

### Các biến trạng thái

```cpp
float nhietDoHienTai = 0;    // Số đo gần nhất (để trang web đọc)
bool peltierBat = false;     // Peltier đang bật hay tắt
bool loiCamBien = false;     // Cảm biến có đang lỗi không
bool quaNhiet   = false;     // Có đang vượt ngưỡng cảnh báo không
bool coiDangKeu = false;     // Còi đang ở nhịp kêu hay nhịp nghỉ
bool daBaoIP    = false;     // Đã in địa chỉ IP ra Serial chưa
unsigned int soLanBat = 0;   // Số lần Peltier chuyển TẮT -> BẬT
```

## Các hàm chính

### 1. `doVaDieuKhien()` - Đo nhiệt độ và điều khiển

- Đo nhiệt độ từ cảm biến DS18B20
- Kiểm tra lỗi cảm biến
- Điều khiển Peltier theo ngưỡng nhiệt độ với độ trễ (hysteresis)
- Cập nhật trạng thái hiển thị LCD
- Ghi log dữ liệu CSV

### 2. `dieuKhienCoi()` - Điều khiển còi kêu

- Kêu cảnh báo khi có lỗi cảm biến hoặc quá nhiệt
- Điều khiển nhịp độ kêu theo từng trường hợp

### 3. `guiTrangChu()` và `guiDuLieu()` - Trả lời trình duyệt

- Cung cấp trang web đơn giản để xem nhiệt độ từ điện thoại
- Trả về dữ liệu dạng JSON cho việc cập nhật tự động

### 4. `kiemTraWiFi()` - Kiểm tra kết nối WiFi

- In địa chỉ IP ra Serial khi kết nối WiFi thành công

## Kết nối phần cứng (Wokwi diagram)

Dự án sử dụng sơ đồ kết nối sau:

1. **ESP32** với:
   - DS18B20: D4 (DQ), 3.3V (VCC), GND
   - LCD 1602 I2C: SDA (D21), SCL (D22), 5V (VCC), GND
   - Còi: D26 (kết nối với nguồn qua điện trở)
   - Peltier: D25 thông qua MOSFET

2. **Các linh kiện phụ trợ**:
   - Resistor 4.7kΩ cho pull-up DS18B20
   - Resistor 220Ω cho LED tải

## Hướng dẫn chạy thử nghiệm

### Trên Wokwi Simulator
- Mở file `diagram.json` trong Wokwi
- Tải lên dự án với PlatformIO hoặc VS Code
- Kết nối với WiFi "Wokwi-GUEST" (không mật khẩu)
- Truy cập địa chỉ IP từ Serial Monitor để xem nhiệt độ

### Trên ESP32 thật
- Thay đổi tên và mật khẩu WiFi trong `main.cpp`
- Nạp chương trình vào ESP32 thật
- Kết nối các linh kiện theo sơ đồ phần cứng

## Ghi chú học tập

Dự án này được xây dựng theo từng chặng học từ cơ bản đến nâng cao, giúp học sinh nắm vững kiến thức về:
- Vật lý: Truyền nhiệt, hiệu ứng Peltier
- Điện tử: Cảm biến, MOSFET, nguồn DC
- Tin học: Lập trình ESP32, điều khiển có độ trễ (hysteresis)
- Công nghệ: Thiết kế, gia công, lắp ráp

Các bài học được tổ chức theo trình tự:
1. Bài 1: Cơ bản
2. Bài 2: Peltier
3. Bài 3: LCD
4. Bài 4: LCD và còi
5. Bài 5: Hysteresis
6. Bài 7: WiFi + web (kết hợp tất cả các chức năng)

## Tài liệu tham khảo

- [CHUAN_KIEN_THUC.md](CHUAN_KIEN_THUC.md) - Chuẩn kiến thức và hướng dẫn học tập
- [diagram.json](diagram.json) - Mô hình sơ đồ phần cứng
- [README.md](README.md) - Giới thiệu dự án