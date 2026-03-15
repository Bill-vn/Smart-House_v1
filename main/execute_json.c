#include "execute_json.h"
#include "driver/gpio.h"
#include "cJSON.h"
#include <string.h>
#include <stdio.h>
#include "network.h"
#include "audio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// ==============================================================================
// KHỞI TẠO CHÂN ĐIỀU KHIỂN RƠ LAI THIẾT BỊ ĐIỆN
// ==============================================================================
void init_smart_home_gpio(void) {
    // Bước 1: Khởi tạo rơ le dành cho Quạt (Fan)
    gpio_reset_pin(PIN_RELAY_FAN);
    gpio_set_direction(PIN_RELAY_FAN, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_RELAY_FAN, 0); // Mặc định là tắt
    
    // Bước 2: Khởi tạo rơ le Bóng đèn phòng ngủ (Bedroom Light)
    gpio_reset_pin(PIN_RELAY_LIGHT_BEDROOM);
    gpio_set_direction(PIN_RELAY_LIGHT_BEDROOM, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_RELAY_LIGHT_BEDROOM, 0);

    // Bước 3: Khởi tạo rơ le Bóng đèn phòng khách (Living Room Light)
    gpio_reset_pin(PIN_RELAY_LIGHT_LIVINGROOM);
    gpio_set_direction(PIN_RELAY_LIGHT_LIVINGROOM, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_RELAY_LIGHT_LIVINGROOM, 0);

    // Bước 4: Khởi tạo rơ le Bóng đèn phòng bếp (Kitchen Light)
    gpio_reset_pin(PIN_RELAY_LIGHT_KITCHEN);
    gpio_set_direction(PIN_RELAY_LIGHT_KITCHEN, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_RELAY_LIGHT_KITCHEN, 0);
}

// ==============================================================================
// PHÂN TÍCH CHỈ THỊ (JSON) TỪ AI & ĐIỀU KHIỂN CHẤP HÀNH THỰC TẾ
// ==============================================================================
void execute_ai_command(const char* json_string) {
    // Bước 1: Guard clause: Chuỗi trống trải thì thoát khỏi phòng tránh dính lỗi đọc nhầm vùng nhớ
    if (json_string == NULL) {
        printf("Chuoi JSON rong!\n");
        return;
    }

    printf("Bat dau doc JSON tu AI: %s\n", json_string);

    // Bước 2: Phân tích kết cấu cây dữ liệu JSON (Parsing node tree)
    cJSON *root = cJSON_Parse(json_string);
    if (root == NULL) {
        printf("Loi: Khong the parse JSON! Co the sai dinh dang.\n");
        return;
    }

    // --- PHÂN NHÁNH RẼ: CÁC THIẾT BỊ ĐIỆN VÀ TRẠNG THÁI MONG MUỐN ---

    // Bước 3: Kiểm tra ý muốn điều khiển Quạt
    cJSON *fan = cJSON_GetObjectItemCaseSensitive(root, "fan");
    // Kiểm xem rễ Quạt có được cung cấp lệnh On / Off hợp lệ không
    if (cJSON_IsString(fan) && (fan->valuestring != NULL)) {
        if (strcmp(fan->valuestring, "on") == 0) {
            gpio_set_level(PIN_RELAY_FAN, 1); // Đẩy ghim điện áp Cao (High)
            printf(">> Thuc thi: BAT QUAT\n");
        } else if (strcmp(fan->valuestring, "off") == 0) {
            gpio_set_level(PIN_RELAY_FAN, 0); // Đẩy ghim điện áp Thấp (Low)
            printf(">> Thuc thi: TAT QUAT\n");
        }
    }

    // Bước 4: Kiểm tra ý muốn điều khiển Bóng Đèn Phòng Ngủ
    cJSON *light1 = cJSON_GetObjectItemCaseSensitive(root, "light_bedroom");
    if (cJSON_IsString(light1) && (light1->valuestring != NULL)) {
        if (strcmp(light1->valuestring, "on") == 0) {
            gpio_set_level(PIN_RELAY_LIGHT_BEDROOM, 1);
            printf(">> Thuc thi: BAT DEN NGU\n");
        } else if (strcmp(light1->valuestring, "off") == 0) {
            gpio_set_level(PIN_RELAY_LIGHT_BEDROOM, 0);
            printf(">> Thuc thi: TAT DEN NGU\n");
        }
    }

    // Bước 5: Kiểm tra ý muốn điều khiển Bóng đèn Phòng Khách
    cJSON *light2 = cJSON_GetObjectItemCaseSensitive(root, "light_livingroom");
    if (cJSON_IsString(light2) && (light2->valuestring != NULL)) {
        if (strcmp(light2->valuestring, "on") == 0) {
            gpio_set_level(PIN_RELAY_LIGHT_LIVINGROOM, 1);
            printf(">> Thuc thi: BAT DEN KHACH\n");
        } else if (strcmp(light2->valuestring, "off") == 0) {
            gpio_set_level(PIN_RELAY_LIGHT_LIVINGROOM, 0);
            printf(">> Thuc thi: TAT DEN KHACH\n");
        }
    }

    // Bước 6: Kiểm tra ý muốn điều khiển Đèn Phòng Bếp
    cJSON *light3 = cJSON_GetObjectItemCaseSensitive(root, "light_kitchen");
    if (cJSON_IsString(light3) && (light3->valuestring != NULL)) {
        if (strcmp(light3->valuestring, "on") == 0) {
            gpio_set_level(PIN_RELAY_LIGHT_KITCHEN, 1);
            printf(">> Thuc thi: BAT DEN BEP\n");
        } else if (strcmp(light3->valuestring, "off") == 0) {
            gpio_set_level(PIN_RELAY_LIGHT_KITCHEN, 0);
            printf(">> Thuc thi: TAT DEN BEP\n");
        }
    }

    // Bước 7: Điều chỉnh cường độ âm thanh của Trợ Lý cho vừa lỗ tai
    cJSON *volume = cJSON_GetObjectItemCaseSensitive(root, "volume");
    if (cJSON_IsNumber(volume)) {
        // AI trả về số nguyên từ 0 - 100, ta bóp méo xuống thành phân số nhân hệ dạng float (0.0 -> 1.0)
        float new_vol = (float)volume->valuedouble / 100.0f; 
        set_audio_volume(new_vol); 
        printf(">> Thuc thi: CAI DAT AM LUONG = %d%%\n", (int)volume->valuedouble);
    } else {
        printf(">> Thuc thi: BO QUA AM LUONG (Khong co thong so)\n");
    }

    // Bước 8: Trích xuất lời tâm tình đáp lại báo cáo người dùng (Text)
    cJSON *speech = cJSON_GetObjectItemCaseSensitive(root, "speech");
    if (cJSON_IsString(speech) && (speech->valuestring != NULL) && strlen(speech->valuestring) > 0) {
        printf(">> AI Noi: %s\n", speech->valuestring);
        
        size_t mp3_size = 0;

        // Bước 9: Gọi API từ FPT AI Server để dựng và lồng giọng cô gái/chàng trai 
        // -> Trả về mảng MP3 nhồi đầy RAM
        uint8_t *mp3_buffer = get_audio_from_fpt_tts(speech->valuestring, &mp3_size);
        
        // Bước 10: Quăng kết quả cục MP3 trên nhồi vào đầu bộ giải mã cho loa phát rào rào
        if (mp3_buffer != NULL && mp3_size > 0) {
            play_mp3_audio(mp3_buffer, mp3_size);
            free(mp3_buffer); // Phải cẩn thận xả bộ nhớ đi luôn
        } else {
            printf("Loi: Khong the lay file MP3 tu FPT TTS hoac Loi mang...\n");
        }
    }

    // Bước 11: Cưa đứt dây rễ của hệ thống cJSON giải phóng lượng bộ nhớ chôn chân khổng lồ
    cJSON_Delete(root);
}