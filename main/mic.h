#ifndef MIC_H
#define MIC_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "driver/gpio.h"

#define LED_RECORD_GPIO 2 // Chân LED nháy khi ghi âm

// Nối dây:
//    VDD  -> 3.3V
//    GND  -> GND
//    SCK  -> GPIO 32
//    WS   -> GPIO 33
//    SD   -> GPIO 34
//    L/R  -> GND   
#define MIC_I2S_SCK     32
#define MIC_I2S_WS      33
#define MIC_I2S_SD      34

// CẤU HÌNH PHÁT HIỆN VỖ TAY 2 LẦN
#define CLAP_THRESHOLD       15000   // Ngưỡng biên độ tối thiểu để coi là 1 tiếng vỗ tay
#define CLAP_COOLDOWN_MS     150    // Thời gian chờ sau tiếng vỗ tay 1 (tránh đếm trùng tiếng vang)
#define DOUBLE_CLAP_MAX_MS   800    // Thời gian tối đa chờ tiếng vỗ tay thứ 2

// CẤU HÌNH GHI ÂM GIỌNG NÓI
#define VOICE_THRESHOLD      1000   // Ngưỡng biên độ để nhận biết có tiếng nói
#define WAIT_BEFORE_SPEAK_MS 4000   // Thời gian chờ người dùng bắt đầu nói (nếu hết -> hủy)
#define SILENCE_TIMEOUT_MS   1500   // Khoảng im lặng giữa 2 từ, vượt qua -> dừng ghi
#define MAX_RECORD_MS        5000   // Thời gian ghi âm tối đa (Streaming mode: an toàn kể cả không PSRAM!)

// CẤU HÌNH ÂM THANH
#define MIC_SAMPLE_RATE      16000  // Tần số lấy mẫu (Hz) - chuẩn cho STT
#define MIC_BITS_PER_SAMPLE  16     // Số bit mỗi mẫu

// Kích thước chunk đọc I2S mỗi lần (số mẫu int32_t)
#define MIC_CHUNK_SIZE       256

// Khởi tạo I2S RX cho micro INMP441 (gọi 1 lần trong app_main)
void init_mic_i2s(void);

// Lấy cực đại biên độ âm thanh hiện tại (dùng cho debug_mic_task)
// Trả về: Giá trị biên độ max hiện dùng (0 - 32767), hoặc -1 nếu lỗi
int get_current_mic_amplitude(void);

// Đọc 1 chunk PCM 16-bit từ micro (dùng chung cho cả mic.c và network.c streaming)
// Trả về: số mẫu đọc được, hoặc -1 nếu lỗi
int mic_read_chunk(int16_t *out_samples, int max_samples);

// Tìm biên độ lớn nhất (giá trị tuyệt đối) trong mảng mẫu PCM
int16_t mic_get_max_amplitude(const int16_t *samples, int count);

// Lắng nghe và phát hiện vỗ tay 2 lần (hàm blocking, chờ tới khi phát hiện)
// Trả về: 1 = phát hiện thành công, 0 = lỗi I2S
int detect_double_clap(void);

#endif
