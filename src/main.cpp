#include <Arduino.h>            // Bắt buộc trong PlatformIO
#include <OneWire.h>            // Giao tiếp 1 dây (OneWire)
#include <DallasTemperature.h>  // Đọc cảm biến DS18B20
#include <Wire.h>               // Giao tiếp I2C
#include <LiquidCrystal_I2C.h>  // Màn hình LCD 1602 qua I2C

// Chương trình điều khiển hộp bảo quản thực phẩm mini (mạch thật, không WiFi)
// Tính năng: đo DS18B20, hiển thị LCD 1602 I2C, điều khiển Peltier có độ trễ
// (hysteresis + giữ tối thiểu 30s), tự ngắt khi lỗi cảm biến, còi cảnh báo,
// và ghi log CSV qua Serial.

// ---------- Chân kết nối (khớp mach_dien.jpg) ----------
const int CHAN_CAM_BIEN = 4;    // DS18B20 chân DQ (có trở kéo lên 4,7 kΩ lên 3V3)
const int CHAN_TAI      = 25;   // Module MOSFET D4184 chân TRIG -> Peltier
const int CHAN_COI      = 26;   // Còi module kích mức thấp (chân I/O)
const int CHAN_SDA      = 21;   // I2C dữ liệu (qua mạch chuyển mức 3.3V <-> 5V)
const int CHAN_SCL      = 22;   // I2C xung nhịp (qua mạch chuyển mức 3.3V <-> 5V)

// ---------- Logic còi module kích mức thấp ----------
// Còi kích mức thấp: LOW = kêu, HIGH = tắt.
// (Nếu test thực tế còi của em kích mức cao thì đổi ngược 2 dòng này)
const int COI_BAT = LOW;
const int COI_TAT = HIGH;

// ---------- Ngưỡng điều khiển ----------
const float NGUONG_BAT      = 5.5;   // T >= 5,5 °C -> BẬT Peltier
const float NGUONG_TAT      = 4.5;   // T <= 4,5 °C -> TẮT Peltier
const float NGUONG_CANH_BAO = 8.0;   // T >  8,0 °C -> còi cảnh báo
const float NHIET_DO_MIN    = -30.0; // Ngoài khoảng này coi như số đo vô lý
const float NHIET_DO_MAX    = 70.0;

// ---------- Thời gian (ms) ----------
const unsigned long CHU_KY_DO           = 1000;  // Đo nhiệt độ mỗi 1 giây
const unsigned long THOI_GIAN_TOI_THIEU = 30000; // Peltier bật/tắt phải giữ ít nhất 30 giây
const unsigned long COI_CHAM            = 500;   // Quá nhiệt: kêu/tắt mỗi 0,5 giây
const unsigned long COI_NHANH           = 150;   // Lỗi cảm biến: kêu/tắt mỗi 0,15 giây

OneWire oneWire(CHAN_CAM_BIEN);
DallasTemperature camBien(&oneWire);
LiquidCrystal_I2C lcd(0x27, 16, 2);  // Nếu LCD không hiện chữ, thử đổi 0x27 thành 0x3F

// ---------- Trạng thái (nhớ giữa các vòng loop) ----------
bool peltierBat = false;     // Peltier đang bật hay tắt
bool loiCamBien = false;     // Cảm biến có đang lỗi không
bool quaNhiet   = false;     // Có đang vượt ngưỡng cảnh báo không
bool coiDangKeu = false;     // Còi đang ở nhịp kêu hay nhịp nghỉ
unsigned int soLanBat = 0;   // Số lần Peltier chuyển TẮT -> BẬT

unsigned long lanDoTruoc = 0;  // Mốc thời gian lần đo trước
unsigned long lanDoiCoi  = 0;  // Mốc thời gian lần đổi nhịp còi trước
unsigned long lanDoiTai  = 0;  // Mốc thời gian lần Peltier đổi trạng thái gần nhất

// Ghi một dòng lên LCD, đệm khoảng trắng cho đủ 16 ký tự (không cần lcd.clear())
void inDong(int dong, const char *noiDung) {
  char dem[17];
  snprintf(dem, sizeof(dem), "%-16s", noiDung);
  lcd.setCursor(0, dong);
  lcd.print(dem);
}

// Số đo có đáng tin không? (mất kết nối trả về -127; số ngoài khoảng hợp lý cũng loại)
bool soDoHopLe(float t) {
  return t != DEVICE_DISCONNECTED_C && t > NHIET_DO_MIN && t < NHIET_DO_MAX;
}

// Đổi trạng thái Peltier (chỉ làm khi thật sự khác trạng thái cũ)
void datTai(bool bat) {
  if (bat == peltierBat) return;
  peltierBat = bat;
  lanDoiTai = millis();
  if (bat) soLanBat++;
  digitalWrite(CHAN_TAI, bat ? HIGH : LOW);
}

// ===== VIỆC 1: Đo nhiệt độ, quyết định bật/tắt Peltier, cập nhật LCD, ghi log =====
void doVaDieuKhien() {
  float nhietDo = camBien.getTempCByIndex(0);
  camBien.requestTemperatures();  // Không chờ (xem setWaitForConversion trong setup)

  loiCamBien = !soDoHopLe(nhietDo);

  if (loiCamBien) {
    datTai(false);     // AN TOÀN KHI LỖI: tắt NGAY, không cần chờ thời gian tối thiểu
    quaNhiet = false;
  } else {
    // HYSTERESIS: quyết định "muốn" bật hay tắt
    bool muonBat = peltierBat;
    if (nhietDo >= NGUONG_BAT) {
      muonBat = true;
    } else if (nhietDo <= NGUONG_TAT) {
      muonBat = false;
    }

    // THỜI GIAN TỐI THIỂU: chỉ được đổi khi trạng thái cũ đã giữ đủ lâu
    // (lần bật đầu tiên sau khi khởi động thì không phải chờ)
    bool duThoiGian = (soLanBat == 0) || (millis() - lanDoiTai >= THOI_GIAN_TOI_THIEU);
    if (muonBat != peltierBat && duThoiGian) {
      datTai(muonBat);
    }

    quaNhiet = nhietDo > NGUONG_CANH_BAO;
  }

  // Hiển thị LCD
  char dong1[17];
  char dong2[17];
  if (loiCamBien) {
    inDong(0, "Nhiet do: --.-");
    inDong(1, "LOI CAM BIEN!");
  } else {
    snprintf(dong1, sizeof(dong1), "Nhiet do:%5.1f%cC", nhietDo, 223);
    snprintf(dong2, sizeof(dong2), "Peltier:%s %s",
             peltierBat ? "BAT" : "TAT",
             quaNhiet ? ">8C!" : " OK ");
    inDong(0, dong1);
    inDong(1, dong2);
  }

  // Log CSV: giay,nhiet_do,peltier,canh_bao,so_lan_bat
  // canh_bao: 0 = bình thường, 1 = quá nhiệt, 2 = lỗi cảm biến
  int maCanhBao = loiCamBien ? 2 : (quaNhiet ? 1 : 0);
  Serial.printf("%lu,", millis() / 1000);
  if (!loiCamBien) {
    Serial.print(nhietDo, 2);  // Khi lỗi thì để trống ô này (Excel hiểu là thiếu số liệu)
  }
  Serial.printf(",%d,%d,%u", peltierBat ? 1 : 0, maCanhBao, soLanBat);
  Serial.println();  // Xuống dòng chuẩn "\r\n"
}

// ===== VIỆC 2: Điều khiển còi kêu ngắt quãng =====
void dieuKhienCoi(unsigned long bayGio) {
  if (!loiCamBien && !quaNhiet) {
    digitalWrite(CHAN_COI, COI_TAT);
    coiDangKeu = false;
    return;
  }

  unsigned long nhip = loiCamBien ? COI_NHANH : COI_CHAM;

  if (bayGio - lanDoiCoi >= nhip) {
    lanDoiCoi = bayGio;
    coiDangKeu = !coiDangKeu;
    digitalWrite(CHAN_COI, coiDangKeu ? COI_BAT : COI_TAT);
  }
}

// setup() chạy MỘT lần khi bo khởi động
void setup() {
  Serial.begin(115200);
  pinMode(CHAN_TAI, OUTPUT);
  pinMode(CHAN_COI, OUTPUT);
  digitalWrite(CHAN_TAI, LOW);      // Khởi động an toàn: Peltier TẮT
  digitalWrite(CHAN_COI, COI_TAT);  // Khởi động an toàn: Còi TẮT

  camBien.begin();
  camBien.setWaitForConversion(false);
  camBien.requestTemperatures();

  Wire.begin(CHAN_SDA, CHAN_SCL);
  lcd.init();
  lcd.backlight();
  inDong(0, "Hop bao quan");
  inDong(1, "Dang khoi dong..");

  Serial.println("# Hop bao quan thuc pham mini");
  Serial.println("giay,nhiet_do,peltier,canh_bao,so_lan_bat");  // Dòng tiêu đề CSV
  lanDoTruoc = millis();
}

// loop() lặp lại MÃI MÃI sau setup() - KHÔNG có delay()
void loop() {
  unsigned long bayGio = millis();

  if (bayGio - lanDoTruoc >= CHU_KY_DO) {
    lanDoTruoc = bayGio;
    doVaDieuKhien();
  }

  dieuKhienCoi(bayGio);
}
