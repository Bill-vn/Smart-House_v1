# 🏠 SmartHouse - Trợ Lý AI Nhà Thông Minh (ESP32 Edge AI Assistant)

Dự án xây dựng trợ lý ảo nhà thông minh điều khiển bằng giọng nói trên vi điều khiển **ESP32**, sử dụng bộ não **Gemini AI** kết hợp cùng công nghệ nhận dạng và tổng hợp giọng nói của **FPT.AI**. Dự án được viết trên framework **ESP-IDF** (ngôn ngữ C).

## ✨ Tính năng nổi bật
- 👏 **Đánh thức bằng âm thanh (Wake-word)**: Thông qua việc phân tích biên độ âm thanh, vỗ tay 2 lần để kích hoạt hệ thống chờ lệnh.
- 🎙️ **Nhận dạng giọng nói (Speech-to-Text)**: Thu hiểu giọng người chuẩn xác từ module Mic INMP441, truyền phát trực tiếp (streaming) lên API FPT.AI để chuyển hoá thành văn bản (Text), giúp tiết kiệm cực lớn bộ nhớ đệm RAM.
- 🧠 **Trí Tuệ Nhân Tạo (NLP)**: Sử dụng mô hình **Gemini 2.5 Flash Lite** tốc độ cao để hiểu ngữ nghĩa biểu đồ của câu lệnh. Tự động chuyển đổi thành hành động bật/tắt thiết bị cụ thể định dạng JSON.
- ⚡ **Điều khiển thiết bị thật**: Mạch thực thi đóng/ngắt các Relay điều khiển trực tiếp các chân GPIO tương đương với: Quạt, Đèn phòng ngủ, Đèn phòng khách, Đèn nhà bếp.
- 🔊 **Phản hồi bằng tiếng nói (Text-to-Speech)**: Trợ lý giao tiếp lại với người dùng qua module Loa khuếch đại (MAX98357A) tích hợp giải mã miniMP3 tốc độ cao dưới nền tảng FPT TTS.

## 🛠️ Yêu cầu phần cứng
- **Vi điều khiển chính**: Các module ESP32 có hỗ trợ I2S (Ví dụ: ESP32-WROOM-32, ESP32-S3,...).
- **Micro thu âm**: Module INMP441 (Giao tiếp I2S).
- **Mạch giải mã âm thanh (DAC)**: Module MAX98357A (Giao tiếp I2S tới Loa ngoài).
- **Loa Output**: Loa phổ thông công suất khoảng 3W - 5W.
- **Module điều khiển**: Mạch Relay 4 kênh (5V) để điều khiển tắt/mở thiết bị điện AC ngoài thực tế.

## ⚙️ Cấu hình chân mặc định (Pinout)
Vui lòng kiểm tra và thay đổi các chân kết nối trong các file `.h` tương ứng hoặc đi dây chuẩn xác theo cấu hình source code như sau:
- **Mic INMP441** (Sửa trong `mic.h` - kênh Trái L/R nối GND): 
  - `SCK` (BCLK)
  - `WS` (LRC)
  - `SD` (DIN)
- **Loa MAX98357A** (Sửa trong `audio.h`):
  - `BCLK`
  - `LRC` (WS)
  - `DIN` (DOUT)
- **Relay Điều khiển thiết bị** (Sửa trong `execute_json.h`):
  - Quạt: `PIN_RELAY_FAN`
  - Đèn phòng ngủ: `PIN_RELAY_LIGHT_BEDROOM`
  - Đèn phòng khách: `PIN_RELAY_LIGHT_LIVINGROOM`
  - Đèn phòng bếp: `PIN_RELAY_LIGHT_KITCHEN`

## 🚀 Hướng dẫn cài đặt và sử dụng

### Bước 1: Chuẩn bị môi trường lập trình
- Cài đặt phần mềm **ESP-IDF v5.x** (Espressif IoT Development Framework).
- Khuyên dùng trình soạn thảo **VSCode** có cài đặt Extension **ESP-IDF**.

### Bước 2: Cài đặt Hệ thống (Wi-Fi & API Keys)
1. Mở file `main.c` và file `Setup.h`, tìm đến các chuỗi biến để khai báo tài khoản Wi-Fi cá nhân:
   ```c
   #define WIFI_SSID "Ten_WiFi_Cua_Ban"
   #define WIFI_PASS "Mat_Khau_WiFi"
   ```
2. Cấp phát khóa các dịch vụ Đám mây (**Cloud API Keys**):
   - Truy cập **FPT.AI** tạo tài khoản, lấy mã API Key cho dịch vụ Speech-to-Text và Text-to-Speech.
   - Truy cập **Google AI Studio** tạo API Key cho mô hình Gemini.
   - Điền các thông số này vào các `#define FPT_API_KEY` và `#define GEMINI_API_KEY` tại file `network.c` hoặc `Setup.h` (Tuỳ theo biến cục bộ source code cấu hình).

### Bước 3: Biên dịch và Nạp chương trình (Build & Flash)
1. Cắm cáp vi điều khiển ESP32 vào máy vi tính. Mở Terminal / PowerShell nhúng của ESP-IDF, ở thư mục gốc của project thi hành lệnh:
   ```bash
   # Thiết lập target (Tuỳ vào con chip thực tế, ví dụ: esp32, esp32s3,...)
   idf.py set-target esp32
   ```
2. Build (Biên dịch) toàn bộ mã nguồn, nạp vào mạch và mở Trình theo dõi Log chẩn đoán:
   ```bash
   idf.py build flash monitor
   ```

### Bước 4: Trải nghiệm tương tác với nhà thông minh
1. Cấp nguồn, chờ đợi ở Terminal in ra dòng chữ **"KET NOI WI-FI THANH CONG!"**.
2. **Kích hoạt lắng nghe**: Vỗ tay 2 cái liên tiếp vào mic thu âm. (Hệ thống sẽ in Log: "KICH HOAT THANH CONG!" và bật đèn LED trên board).
3. **Đưa ra mệnh lệnh thoại**. Một vài lệnh thực tiễn ví dụ:
   - *"Trợ lý ơi, bật quạt và đèn phòng khách lên cho mát đi"*
   - *"Tôi sắp đi ngủ, tắt hết đèn từ phòng bếp đến phòng khách nhé"*
   - *"Thời tiết ở Hưng Yên hôm nay thế nào?"*
4. Đợi từ 2-4 giây cho mạng xử lý. Loa sẽ **phát ra phản hồi bằng giọng nói tự nhiên** của AI, đồng thời các chân tương ứng cắm vào bóng đèn, quạt (Relay) sẽ được Bật/Tắt tự động.

## ⚠️ Khuyến nghị và Khắc phục sự cố
- **Tuột áp (Brownout Detector)**: Nguồn USB tiêu chuẩn của máy vi tính (500mA) trên vài dòng mạch khi cấp chung cho cả WiFi ESP32, Mic 5V và Loa kéo cùng lúc có thể không đủ dòng. Nên độ thêm nguồn 5V ngoài cường độ ~2A trở lên.
- **Micro Quá Nhạy / Điếc**: Nếu vỗ tay khó nhận diện, hãy điều chỉnh thông số `CLAP_THRESHOLD` bên trong ruột file `mic.h`. Bạn có thể thay đổi lệnh mở task từ `main_task` về `debug_mic_task` trong hàm `app_main` ở file `main.c` (bước Option 1) nhằm theo dõi đồ thị thanh âm trực quan để tinh chỉnh sóng dễ hơn.
- **Rò rỉ SRAM (Memory Leak)**: Source code sử dụng thư viện cJSON và giải mã Minim3, đã xử lý tối đa các khu vực gọi hàm `malloc` bằng `free` ngay khi dứt việc. Hạn chế tuỳ biến sửa code đoạn nhận Streaming API để tránh sập Heap của RTOS.

---
📝 *Một dự án phần sụn (Firmware) hoàn chỉnh kết nối thiết bị với AI dành cho nhà phát triển hệ sinh thái ESP32 được tinh chỉnh với RTOS .*
