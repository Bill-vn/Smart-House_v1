#include "mic.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "driver/i2s_std.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"

// ==============================================================================
// BIẾN NỘI BỘ
// ==============================================================================
static i2s_chan_handle_t rx_chan = NULL;  // Kênh I2S RX cho micro

// ==============================================================================
// HÀM HỖ TRỢ: Lấy thời gian hiện tại (ms)
// ==============================================================================
static int64_t get_time_ms(void) {
    // Bước 1: Gọi hàm esp_timer_get_time() để lấy thời gian hệ thống tính bằng micro-giây (us)
    // Bước 2: Chia cho 1000 để chuyển đổi sang mili-giây (ms) và trả về
    return esp_timer_get_time() / 1000;
}

// ==============================================================================
// HÀM HỖ TRỢ: Đọc 1 chunk từ I2S và chuyển sang int16_t
// Trả về số mẫu int16_t thực tế đọc được, hoặc -1 nếu lỗi
// ==============================================================================
// Bộ lọc DC Offset - hoạt động trên tín hiệu 16-bit để tránh tràn số
// (int32_t * 63 với giá trị 16-bit max = 32767*63 = 2,064,321 → AN TOÀN)
static int32_t dc_filter = 0;

static int read_mic_chunk(int16_t *out_samples, int max_samples) {
    size_t bytes_read = 0;

    // Bước 1: Đọc dữ liệu trực tiếp từ kênh I2S vào mảng int16_t với timeout là 500ms
    esp_err_t err = i2s_channel_read(rx_chan, out_samples, max_samples * sizeof(int16_t), &bytes_read, pdMS_TO_TICKS(500));
    if (err != ESP_OK || bytes_read == 0) {
        return -1; // Trả về -1 nếu có lỗi hoặc không đọc được byte nào
    }

    // Bước 2: Tính số lượng mẫu âm thanh thực tế đọc được (mỗi mẫu 2 byte)
    int num_samples = bytes_read / sizeof(int16_t);

    // Bước 3: Duyệt qua từng mẫu để lọc nhiễu và khuếch đại
    for (int i = 0; i < num_samples; i++) {
        // Lọc DC trên tín hiệu 16-bit để loại bỏ dải tạp âm nền tĩnh (max 32767*63 = 2M, an toàn!)
        dc_filter = (dc_filter * 63 + (int32_t)out_samples[i]) / 64;

        // Trừ DC offset để tín hiệu dao động quanh mức 0
        // ĐỒNG THỜI KHUẾCH ĐẠI ÂM THANH LÊN 4 LẦN (shift << 2) vì INMP441 thu âm hơi nhỏ
        int32_t clean = ((int32_t)out_samples[i] - dc_filter) << 2; 

        // Bước 4: Giới hạn giá trị chống vượt ngưỡng int16_t (clipping)
        if (clean > 32767) clean = 32767;
        if (clean < -32768) clean = -32768;

        // Lưu lại giá trị đã xử lý
        out_samples[i] = (int16_t)clean;
    }

    // Bước 5: Trả về số lượng mẫu đã đọc và xử lý thành công
    return num_samples;
}

// ==============================================================================
// HÀM HỖ TRỢ: Tìm biên độ lớn nhất trong mảng mẫu
// ==============================================================================
static int16_t get_max_amplitude(const int16_t *samples, int count) {
    int16_t max_val = 0;
    
    // Bước 1: Duyệt qua tất cả các mẫu trong mảng
    for (int i = 0; i < count; i++) {
        // Lấy giá trị tuyệt đối (biên độ dao động)
        int16_t val = samples[i] < 0 ? -samples[i] : samples[i];
        
        // Bước 2: Tìm giá trị lớn nhất vả cập nhật vào biến max_val
        if (val > max_val) {
            max_val = val;
        }
    }
    // Bước 3: Trả về giá trị biên độ lớn nhất tìm được
    return max_val;
}

// ==============================================================================
// KHỞI TẠO I2S RX CHO INMP441
// ==============================================================================
void init_mic_i2s(void) {
    // Bước 1: Khởi tạo GPIO cho LED báo hiệu ghi âm
    gpio_reset_pin(LED_RECORD_GPIO);
    gpio_set_direction(LED_RECORD_GPIO, GPIO_MODE_OUTPUT);
    gpio_set_level(LED_RECORD_GPIO, 0); // Tắt LED ban đầu

    // Bước 2: In thông báo ra console để debug
    printf("Dang khoi tao I2S cho Micro INMP441...\n");

    // Bước 2: Tạo kênh RX (chỉ nhận dữ liệu, không phát) giao thức I2S
    i2s_chan_config_t rx_chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    ESP_ERROR_CHECK(i2s_new_channel(&rx_chan_cfg, NULL, &rx_chan));

    // Bước 3: Cấu hình I2S Standard Mode để nhận dữ liệu ở chuẩn 16-bit
    i2s_std_config_t std_cfg = {
        .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(MIC_SAMPLE_RATE), // Tần số lấy mẫu
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO), // Mono 16-bit
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = MIC_I2S_SCK,
            .ws   = MIC_I2S_WS,
            .din  = MIC_I2S_SD,
            .dout = I2S_GPIO_UNUSED,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv   = false,
            },
        },
    };

    // Chi tiết cực nhỏ: Chọn kênh trái (vì chân L/R của INMP441 nối GND -> lấy kênh trái)
    std_cfg.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;

    // Bước 4: Áp dụng cấu hình và bật I2S Channel
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(rx_chan, &std_cfg));
    ESP_ERROR_CHECK(i2s_channel_enable(rx_chan));

    // Bước 5: Hoàn tất báo hiệu log
    printf("Khoi tao Micro INMP441 thanh cong! (SR=%dHz, GPIO: SCK=%d, WS=%d, SD=%d)\n",
           MIC_SAMPLE_RATE, MIC_I2S_SCK, MIC_I2S_WS, MIC_I2S_SD);
}

// ==============================================================================
// PUBLIC WRAPPERS (Cho phép network.c và nơi khác gọi để đọc)
// ==============================================================================
int mic_read_chunk(int16_t *out_samples, int max_samples) {
    // Bước 1: Gọi thẳng hàm đọc private (để giấu logic implementation bên trong mic.c)
    return read_mic_chunk(out_samples, max_samples);
}

int16_t mic_get_max_amplitude(const int16_t *samples, int count) {
    // Bước 1: Gọi thẳng hàm phân tích array private
    return get_max_amplitude(samples, count);
}

// ==============================================================================
// LẤY BIÊN ĐỘ ÂM THANH HIỆN TẠI (Để debug hiển thị)
// ==============================================================================
int get_current_mic_amplitude(void) {
    int16_t chunk[MIC_CHUNK_SIZE];
    
    // Bước 1: Đọc một lượng mẫu (chunk) nhất định từ mic
    int n = read_mic_chunk(chunk, MIC_CHUNK_SIZE);
    if (n < 0) {
        return -1; // Lỗi thao tác đọc
    }
    
    // Bước 2: Xác định biên độ bự nhất trong chunk và trả về
    return get_max_amplitude(chunk, n);
}

// ==============================================================================
// PHÁT HIỆN VỖ TAY 2 LẦN (Dùng để khởi động nhận dạng giọng nói)
// ==============================================================================
int detect_double_clap(void) {
    int16_t chunk[MIC_CHUNK_SIZE];

    printf(">> Dang lang nghe tieng vo tay...\n");

    while (1) {
        // Bước 1: Cứ liên tục đọc 1 chunk từ micro
        int n = read_mic_chunk(chunk, MIC_CHUNK_SIZE);
        if (n < 0) {
            printf("Loi: Khong the doc tu I2S!\n");
            return 0; // Trả về 0 báo lỗi I2S
        }

        // Bước 2: Kiểm tra cấu trúc biên độ, nếu lớn hơn CLAP_THRESHOLD nghĩa là có vỗ tay
        int16_t max_amp = get_max_amplitude(chunk, n);
        if (max_amp > CLAP_THRESHOLD) {
            printf("   Phat hien tieng vo tay lan 1! (Bien do: %d)\n", max_amp);

            // Bước 3: Nhanh chóng "rút cạn" micro (Drain buffer) trong thời gian cooldown
            // Việc này nhằm tránh nhận diện nhầm tiếng vang của lần vỗ tay 1 thành lần 2
            int64_t cooldown_start = get_time_ms();
            while ((get_time_ms() - cooldown_start) < CLAP_COOLDOWN_MS) {
                read_mic_chunk(chunk, MIC_CHUNK_SIZE); // Đọc và bỏ đi ngay lập tức
            }

            // Bước 4: Chờ đợi xem tiếng vỗ tay thứ hai có xuất hiện trong khoảng thời gian cho phép không?
            int64_t wait_start = get_time_ms();
            bool found_second = false;

            while ((get_time_ms() - wait_start) < DOUBLE_CLAP_MAX_MS) {
                n = read_mic_chunk(chunk, MIC_CHUNK_SIZE);
                if (n < 0) continue;

                // Nếu biên độ to trở lại, nghĩa là vỗ tay 2 thành công
                max_amp = get_max_amplitude(chunk, n);
                if (max_amp > CLAP_THRESHOLD) {
                    printf("   Phat hien tieng vo tay lan 2! (Bien do: %d)\n", max_amp);
                    printf(">> KICH HOAT THANH CONG!\n");
                    found_second = true;
                    break;
                }
            }

            // Bước 5: Nếu vỗ tay thứ 2 được nhận, cũng dọn dọn tiếng vọng của nó một xíu trước khi chốt
            if (found_second) {
                vTaskDelay(pdMS_TO_TICKS(200));
                return 1; // 1 = Chuẩn rồi, đã nhận 2 cú vỗ tạy tay liên tiếp
            }

            // Nếu không có, thông báo timeout và quay lại kiên nhẫn nghe từ đầu
            printf("   Het thoi gian cho tieng vo tay lan 2. Thu lai...\n");
        }
    }
}
