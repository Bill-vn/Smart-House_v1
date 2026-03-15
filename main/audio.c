#include <stdlib.h>
#include "audio.h"
#include "driver/i2s_std.h"
#include "freertos/FreeRTOS.h"

#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"

float volume_factor = 0.9f;
i2s_chan_handle_t tx_chan;
bool is_i2s_initialized = false;

// ==============================================================================
// KHỞI TẠO I2S CHO LOA (SPEAKER)
// ==============================================================================
void init_speaker_i2s(void) {
    // Bước 1: Khởi tạo cấu hình kênh truyền TX (phát âm thanh) mặc định cho chuẩn I2S, vai trò Master
    i2s_chan_config_t tx_chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    ESP_ERROR_CHECK(i2s_new_channel(&tx_chan_cfg, &tx_chan, NULL));

    // Bước 2: Cấu hình chuẩn giao tiếp Standard Mode
    i2s_std_config_t std_cfg = {
        .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(DEFAULT_SAMPLE_RATE), // Tần số lấy mẫu ban đầu (44100Hz)
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO), // Mono 16-bit
        .gpio_cfg = {
            // Bước 3: Chỉ định các chân GPIO nối với mạch khuếch đại (VD: MAX98357A)
            .mclk = I2S_GPIO_UNUSED, 
            .bclk = I2S_BCK_IO, 
            .ws = I2S_WS_IO, 
            .dout = I2S_DO_IO, 
            .din = I2S_GPIO_UNUSED,
            .invert_flags = { .mclk_inv = false, .bclk_inv = false, .ws_inv = false },
        },
    };

    // Bước 4: Áp dụng cấu hình và kích hoạt kênh I2S TX
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx_chan, &std_cfg));
    ESP_ERROR_CHECK(i2s_channel_enable(tx_chan));
    
    // Bước 5: Bật cờ trạng thái để báo hiệu loa rẵng sàng phát
    is_i2s_initialized = true;
}

// ==============================================================================
// PHÁT FILE MP3 RA LOA
// ==============================================================================
void play_mp3_audio(const uint8_t *mp3_data, size_t mp3_size) {
    // Bước 1: Guard clause - Tránh gọi phát nhạc khi loa chưa được khởi tạo
    if (!is_i2s_initialized) return;

    printf("Bat dau cap phat bo nho Heap...\n");
    
    // Bước 2: Xin cấp phát vùng nhớ RAM (Heap) để phục vụ cho việc giải mã MP3
    // Tại sao dùng Heap? Vì thuật toán giải mã MP3 ngốn khá nhiều dung lượng, 
    // Mảng lưu trữ trên Stack quá nhỏ sẽ làm treo tự khởi động lại (Stack Overflow)
    mp3dec_t *mp3d = (mp3dec_t *)malloc(sizeof(mp3dec_t));
    short *pcm = (short *)malloc(MINIMP3_MAX_SAMPLES_PER_FRAME * sizeof(short));
    
    // Bước 3: Kiểm tra cấp phát bộ nhớ xem có thành công không
    if (mp3d == NULL || pcm == NULL) {
        printf("LOI: ESP32 khong con du RAM (Heap)!\n");
        if (mp3d) free(mp3d);
        if (pcm) free(pcm);
        return;
    }

    // Bước 4: Khởi tạo thông số thuật toán giải mã (miniMP3)
    mp3dec_frame_info_t info;
    mp3dec_init(mp3d); 

    size_t bytes_left = mp3_size;
    const uint8_t *in_buf = mp3_data;
    bool is_sample_rate_set = false;

    printf("Bat dau giai ma MP3...\n");

    // Bước 5: Vòng lặp giải mã và phát âm thanh từng "khung" (frame) một
    while (bytes_left > 0) {
        // Giải nén 1 khung MP3 thành dữ liệu dạng sóng (Pulse Code Modulation - PCM)
        int samples = mp3dec_decode_frame(mp3d, in_buf, bytes_left, pcm, &info);

        // Bước 6: Nếu file nhiễu hoặc lỗi kết thúc dữ liệu thì thoát thuật toán
        if (info.frame_bytes == 0) break; 
        
        // Bước 7: Bỏ qua các khung trống rỗng không chứa tiếng (ví dụ metadata)
        if (samples == 0) {
            in_buf += info.frame_bytes;
            bytes_left -= info.frame_bytes;
            vTaskDelay(pdMS_TO_TICKS(10)); 
            continue;
        }

        // Bước 8: Tuỳ chỉnh tần số lấy mẫu tốc độ phát nhạc (chỉ cài đặt 1 lần ở khung đầu tiên)
        // File MP3 trả về từ FPT có thể có Sample Rate là 16kHz, 24kHz hoặc 44.1kHz tùy lúc.
        if (!is_sample_rate_set) {
            i2s_channel_disable(tx_chan); 
            // Cài đặt tần số clock I2S sao cho trùng chuẩn tần số khung nhạc
            i2s_std_clk_config_t clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(info.hz);
            i2s_channel_reconfig_std_clock(tx_chan, &clk_cfg); 
            i2s_channel_enable(tx_chan); 
            is_sample_rate_set = true;
        }

        // Bước 9: Nâng hạ âm lượng mềm (Software Volume Control)
        int total_samples = samples * info.channels;
        for (int i = 0; i < total_samples; i++) {
            // Ép kiểu về số thực (float), nhân với hệ số âm lượng, rồi ép ngược lại short (16-bit)
            pcm[i] = (short)(pcm[i] * volume_factor);
        }

        // Bước 10: Ném luồng dữ liệu 16-bit PCM (Sóng âm) ra dây điện giao tiếp tới con chip Loa
        size_t bytes_written;
        size_t pcm_bytes = samples * info.channels * sizeof(short); 
        i2s_channel_write(tx_chan, pcm, pcm_bytes, &bytes_written, portMAX_DELAY);

        // Sang khung MP3 tiếp theo
        in_buf += info.frame_bytes;
        bytes_left -= info.frame_bytes;
    }
    
    // Bước 11: Đẩy một đoạn mã rỗng (Im lặng) gửi đi ngầm
    // Rất quan trọng: Mẹo vặt giúp vi mạch loa cắt giảm độ xè rè bực mình sau khi nhạc dừng
    short silence_buffer[1024] = {0};
    size_t written;
    for (int i = 0; i < 4; i++) {
        i2s_channel_write(tx_chan, silence_buffer, sizeof(silence_buffer), &written, portMAX_DELAY);
    }

    // Bước 12: Đừng quên dọn dẹp phân vùng nhúng RAM đã vay mượn của hệ thống
    free(mp3d);
    free(pcm);
    printf("Da phat xong va giai phong RAM sach se!\n");
}

// ==============================================================================
// ĐIẾU CHỈNH ÂM LƯỢNG
// ==============================================================================
void set_audio_volume(float vol) {
    // Bước 1: Rào chắn khoảng điều tiết (Tối thiểu 0, Tối đa 1 là 100%)
    if (vol < 0.0f) vol = 0.0f;
    if (vol > 1.0f) vol = 1.0f;
    // Bước 2: Gắn hệ số điều tiết cho biến toàn cục
    volume_factor = vol;
}