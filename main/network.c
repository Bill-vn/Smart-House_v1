#include "network.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "nvs_flash.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h" 
#include "esp_log.h"
#include "cJSON.h"
#include "mic.h"
#include "esp_timer.h"
#include "Setup.h"

#define MAX_MP3_SIZE 50000 // Giới hạn 50KB

// ==============================================================================
// KẾT NỐI WI-FI
// ==============================================================================
static EventGroupHandle_t wifi_event_group;    // Tạo sự kiện (EventGroup) để theo dõi trạng thái Wi-Fi      
#define WIFI_CONNECTED_BIT BIT0                // Bit 0 để báo hiệu đã nhận được IP (kết nối thành công)

// Hàm callback xử lý các sự kiện liên quan đến Wi-Fi
static void wifi_event_handler(void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data) {
    // Bước 1: Khi Wi-Fi Station bắt đầu (STA_START) -> Yêu cầu kết nối ngay lập tức
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } 
    // Bước 2: Bị mất kết nối (DISCONNECTED) -> In cảnh báo và tự động thử kết nối lại
    else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        printf("Mat ket noi Wi-Fi, dang thu lai...\n");
        esp_wifi_connect();
    } 
    // Bước 3: Đã lấy được địa chỉ IP (GOT_IP) -> Báo tín hiệu cờ (Set bit) báo cho tiến trình chính biết đã kết nối xong
    else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(wifi_event_group, WIFI_CONNECTED_BIT); 
    }
}

// Hàm khởi tạo và kết nối Wi-Fi, nhận ssid và mật khẩu từ main.c
void wifi_connect(const char* ssid, const char* pass) {
    printf("Dang khoi tao NVS va Wi-Fi...\n");

    // Bước 1: Khởi tạo bộ nhớ NVS (Non-Volatile Storage)
    // NVS là nơi lưu trữ cấu hình Wi-Fi mức thấp của ESP-IDF
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) { 
        // Nếu lỗi bộ nhớ, tiến hành xóa formated lại và khởi tạo lại NVS
        nvs_flash_erase(); 
        nvs_flash_init(); 
    }

    // Bước 2: Tạo Event Group để theo dõi sự kiện Wi-Fi
    wifi_event_group = xEventGroupCreate(); 
    esp_netif_init(); // Khởi tạo giao diện mạng TCP/IP
    esp_event_loop_create_default(); // Tạo event loop mặc định
    esp_netif_create_default_wifi_sta(); // Tạo cấu hình mặc định cho chế độ Station

    // Bước 3: Nạp cấu hình Wi-Fi mặc định ban đầu
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&cfg);

    // Bước 4: Đăng ký hàm wifi_event_handler để lắng nghe sự kiện
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, NULL); 
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL, NULL); 

    // Bước 5: Cấu hình thông số tài khoản Wi-Fi (SSID và Mật khẩu)
    wifi_config_t wifi_config = {0};
    strncpy((char*)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid) - 1);
    strncpy((char*)wifi_config.sta.password, pass, sizeof(wifi_config.sta.password) - 1);

    // Bước 6: Kích hoạt chế độ Station, nạp cấu hình và khởi động Wi-Fi
    esp_wifi_set_mode(WIFI_MODE_STA); 
    esp_wifi_set_config(WIFI_IF_STA, &wifi_config); 
    esp_wifi_start(); 

    // Bước 7: Trạng thái chờ đợi kết nối thành công (Chờ wifi_event_handler bật cờ WIFI_CONNECTED_BIT)
    printf("Cho doi ket noi vao mang: %s...\n", ssid);
    xEventGroupWaitBits(wifi_event_group, WIFI_CONNECTED_BIT, pdFALSE, pdFALSE, portMAX_DELAY);
    printf("KET NOI WI-FI THANH CONG!\n");
}

// ==============================================================================
// HÀM TẢI MP3 
// ==============================================================================
uint8_t* download_audio_to_ram(const char* url, size_t *out_size) {
    printf("Dang tai MP3 tu URL...\n");

    // Bước 1: Cấp phát bộ nhớ cho mảng chứa file MP3
    uint8_t *buffer = (uint8_t *)malloc(MAX_MP3_SIZE);
    if (buffer == NULL) {
        printf("Loi: Khong du RAM de tai file!\n");
        return NULL;
    }

    // Bước 2: Setup cấu hình HTTP Client với url truyền vào
    esp_http_client_config_t config = {
        .url = url,
        .crt_bundle_attach = esp_crt_bundle_attach, // Hỗ trợ chứng chỉ HTTPS (SSL)
        .timeout_ms = 15000,
        .buffer_size = 2048, // Mở rộng bộ đệm để chứa các header dài của máy chủ (AWS S3)
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);

    // Bước 3: Thiết lập method GET để kéo file về
    esp_http_client_set_method(client, HTTP_METHOD_GET);
    
    // Bước 4: Mở kết nối HTTP
    esp_err_t err = esp_http_client_open(client, 0);
    if (err != ESP_OK) {
        printf("Loi khong the mo HTTP connection\n");
        free(buffer);
        esp_http_client_cleanup(client);
        return NULL;
    }

    // Bước 5: Đọc header phản hồi từ máy chủ
    esp_http_client_fetch_headers(client);
    
    // Bước 6: Kiểm tra mã trạng thái (Http status code), cần 200 (OK)
    int status_code = esp_http_client_get_status_code(client);
    if (status_code != 200) {
        free(buffer);
        esp_http_client_cleanup(client);
        return NULL;
    }

    // Bước 7: Tiến hành lấy dữ liệu (payload MP3) nhét vào Buffer
    int total_read = 0;
    while (1) {
        // Đọc từng phần cho đến khi không còn data (data_read == 0) hoặc buffer đầy
        int data_read = esp_http_client_read(client, (char*)buffer + total_read, MAX_MP3_SIZE - total_read);
        if (data_read < 0) {
            printf("Loi trong qua trinh doc du lieu!\n");
            break;
        }
        if (data_read == 0) break; // Đã tải xong
        total_read += data_read;
    }

    // Bước 8: Lưu kích thước thực tế tải được, dọn dẹp HTTP và hoàn thành
    *out_size = total_read;
    esp_http_client_cleanup(client);
    return buffer;
}

// ==============================================================================
// FPT.AI TEXT TO SPEECH
// ==============================================================================

uint8_t* get_audio_from_fpt_tts(const char* text_to_speak, size_t *out_size) {
    // === PHẦN 1: GỬI TEXT LÊN MÁY CHỦ FPT TTS ===
    
    // Bước 1: Setup cấu hình HTTP Client
    esp_http_client_config_t config = {
        .url = "https://api.fpt.ai/hmi/tts/v5",
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 10000, 
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);

    // Bước 2: Thiết lập method POST và đính kèm cấu hình API KEY, giọng đọc, tốc độ đọc 
    esp_http_client_set_method(client, HTTP_METHOD_POST);
    esp_http_client_set_header(client, "api_key", FPT_API_KEY);
    esp_http_client_set_header(client, "voice", "banmai"); 
    esp_http_client_set_header(client, "speed", "0");
    
    // Bước 3: Mở kết nối
    esp_err_t err = esp_http_client_open(client, strlen(text_to_speak));
    if (err != ESP_OK) {
        printf("Loi mo ket noi FPT!\n");
        esp_http_client_cleanup(client);
        return NULL;
    }

    // Bước 4: Gửi text thô (câu văn bản) sang FPT
    int wlen = esp_http_client_write(client, text_to_speak, strlen(text_to_speak));
    if (wlen < 0) {
        printf("Loi gui du lieu len FPT!\n");
        esp_http_client_cleanup(client);
        return NULL;
    }

    // Bước 5: Đọc header và kiểm tra status code
    esp_http_client_fetch_headers(client);
    int status_code = esp_http_client_get_status_code(client);
    if (status_code != 200) {
        printf("Loi API FPT! Ma HTTP: %d\n", status_code);
        esp_http_client_cleanup(client);
        return NULL; 
    }

    // Bước 6: Đọc phản hồi mã JSON từ FPT TTS
    char json_response[512] = {0};
    esp_http_client_read(client, json_response, sizeof(json_response) - 1);
    esp_http_client_cleanup(client); // Phải đóng phần gửi text

    printf("FPT tra ve: %s\n", json_response);

    // === PHẦN 2: BÓC TÁCH JSON LẤY LINK MP3 ===
    
    // Bước 7: Phân rã chuỗi JSON
    cJSON *root = cJSON_Parse(json_response);
    if (root == NULL) {
        printf("Loi doc JSON FPT!\n");
        return NULL;
    }

    cJSON *error_obj = cJSON_GetObjectItem(root, "error");
    cJSON *async_obj = cJSON_GetObjectItem(root, "async");

    // Bước 8: Kiểm tra an toàn, nếu có lỗi từ FPT
    if (error_obj == NULL || error_obj->valueint != 0 || async_obj == NULL) {
        printf("FPT bao loi hoac khong co Link!\n");
        cJSON_Delete(root);
        return NULL;
    }

    // Lấy chuỗi đường link audio
    char audio_url[256];
    strncpy(audio_url, async_obj->valuestring, sizeof(audio_url) - 1);
    cJSON_Delete(root); 

    // === PHẦN 3: POLLING (TẢI FILE TỪ ĐƯỜNG LINK VÀO RAM) ===
    
    uint8_t *mp3_buffer = NULL;
    int retries = 10; // Cấp số lần thử tối đa 10 lần (Vì FPT sinh ra MP3 bị mất một lúc thời gian render)
    
    while (retries > 0) {
        printf("Dang cho FPT render... (Con %d lan thu)\n", retries);
        // Bước 9: Trì hoãn chờ phía server FPT Render xong MP3
        vTaskDelay(pdMS_TO_TICKS(100));
        
        // Bước 10: Tải Audio từ URL
        mp3_buffer = download_audio_to_ram(audio_url, out_size); 
        
        // Bước 11: Nếu tải về ngon lành và có size hợp lý -> Thoát vòng lặp thành công
        if (mp3_buffer != NULL && *out_size > 0) {
            printf("Tai MP3 FPT hoan tat!\n");
            break; 
        }
        retries--;
    }
    return mp3_buffer;
}

// ==============================================================================
// GEMINI API (Mô hình LLM phân tích văn bản -> JSON)
// ==============================================================================

#define GEMINI_URL "https://generativelanguage.googleapis.com/v1beta/models/gemini-2.5-flash-lite:generateContent?key=" GEMINI_API_KEY

// Bước 0: Chỉ dẫn (PROMPT) đóng khung nhân cách AI và định dạng cứng mã JSON
const char* PROMPT =
    "Bạn là một trợ lý ảo quản lý nhà thông minh. Đầu vào của bạn là câu lệnh của người dùng. "
    "Tôi đang ở địa điểm: Mỹ Hào, Hưng Yên, Việt Nam. "
    "Xưng hô tôi: anh, bạn: em. "
    "LƯU Ý: "
    "Nếu hỏi thời tiết thì tìm kiếm thời tiết tại thời gian hiện tại và thời điểm tôi đưa ra. "
    "Câu trả lời đưa ra dưới 20 từ cho câu hỏi thời tiết. "
    "Câu trả lời đưa ra dưới 10 từ cho các câu lệnh điều khiển thiết bị. "
    "Nếu người dùng yêu cầu điều khiển thiết bị mà không tồn tại ví dụ như điều hòa thì hãy báo người dùng rằng thiết bị đó không có trong nhà tôi. "
    "speech là câu để đối đáp với người dùng vd: 'Đã bật quạt', 'Đèn phòng khách đã tắt', 'Nhiệt độ (thâp nhất, cao nhất) hôm nay ... độ, trời mưa hay k',... nhớ thêm xưng hô. "
    "Nhiệm vụ của bạn là phân tích và trả về ĐÚNG MỘT CHUỖI JSON duy nhất. KHÔNG sử dụng markdown. "
    "Định dạng bắt buộc: {\"fan\":\"on\"/\"off\", \"light_bedroom\":\"on\"/\"off\",\"light_livingroom\":\"on\"/\"off\",\"light_kitchen\":\"on\"/\"off\", \"speech\":\"câu phản hồi ngắn gọn\", \"volume\": \"số từ 0-100\"}"
    "Nếu người dùng không nhắc đến thiết bị nào, hãy bỏ trống trường đó trong JSON. "
    "Ví dụ: {\"fan\":\"\", \"light_bedroom\":\"\",\"light_livingroom\":\"\",\"light_kitchen\":\"\", \"speech\":\"\", \"volume\": \"\"}";

char* get_command_from_gemini(const char* user_text) {
    // Bước 1: Guard Clause - Rào chắn kiểm tra đầu vào
    if (user_text == NULL || strlen(user_text) == 0) {
        printf("Loi: Nguoi dung chua noi gi ca!\n");
        return NULL;
    }
    
    printf(">> Dang hoi Gemini: %s\n", user_text);

    // Bước 2: Đóng gói Payload JSON bằng thư viện cJSON (Rất quan trọng để né lỗi escape ký tự)
    // --- Tạo nhánh system_instruction ---
    cJSON *sys_text = cJSON_CreateObject();
    cJSON_AddStringToObject(sys_text, "text", PROMPT);

    cJSON *sys_parts = cJSON_CreateArray();
    cJSON_AddItemToArray(sys_parts, sys_text);

    cJSON *sys_instr = cJSON_CreateObject();
    cJSON_AddItemToObject(sys_instr, "parts", sys_parts);

    // --- Tạo nhánh content_parts (lời câu nói của User) ---
    cJSON *user_text_obj = cJSON_CreateObject();
    cJSON_AddStringToObject(user_text_obj, "text", user_text);

    cJSON *content_parts = cJSON_CreateArray();
    cJSON_AddItemToArray(content_parts, user_text_obj);

    cJSON *content_item = cJSON_CreateObject();
    cJSON_AddItemToObject(content_item, "parts", content_parts);

    cJSON *contents = cJSON_CreateArray();
    cJSON_AddItemToArray(contents, content_item);

    // --- Tạo nhánh generationConfig (Ép kiểu schema JSON) --- 
    cJSON *gen_config = cJSON_CreateObject();
    cJSON_AddStringToObject(gen_config, "response_mime_type", "application/json");

    // --- Gom cái rễ Tree JSON lại ---
    cJSON *payload_root = cJSON_CreateObject();
    cJSON_AddItemToObject(payload_root, "system_instruction", sys_instr);
    cJSON_AddItemToObject(payload_root, "contents", contents);
    cJSON_AddItemToObject(payload_root, "generationConfig", gen_config);

    // Bước 3: In ra chuỗi String (Không format để dẹp bỏ khoảng trắng, tiết kiệm RAM gửi mảng)
    char *post_data = cJSON_PrintUnformatted(payload_root);
    cJSON_Delete(payload_root); // Rất quan trọng: giải phóng Tree JSON

    // Guard Clause 2: Kiểm tra xem cấp phát payload thành công không
    if (post_data == NULL) {
        printf("Loi: Khong du RAM de tao payload Gemini!\n");
        return NULL;
    }

    printf(">> Payload size: %d bytes\n", (int)strlen(post_data));

    // Bước 4: Khởi tạo HTTP Client
    esp_http_client_config_t config = {
        .url = GEMINI_URL,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 15000,
        .buffer_size = 2048,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);

    if (client == NULL) {
        printf("Loi: Khong khoi tao duoc HTTP cho Gemini.\n");
        free(post_data);
        return NULL;
    }

    // Bước 5: Cấu hình Headers (Content-Type ứng với HTTP request của JSON)
    esp_http_client_set_method(client, HTTP_METHOD_POST);
    esp_http_client_set_header(client, "Content-Type", "application/json");

    // Bước 6: Cố gắng mở kênh kết nối và ném Payload sang
    if (esp_http_client_open(client, strlen(post_data)) != ESP_OK) {
        printf("Loi: Khong mo duoc ket noi toi Gemini!\n");
        free(post_data);
        esp_http_client_cleanup(client);
        return NULL;
    }

    int wlen = esp_http_client_write(client, post_data, strlen(post_data));
    free(post_data); // Gửi xong ngay lập tức phi tang post_data để tiết kiệm RAM

    if (wlen < 0) {
        printf("Loi: Dut ket noi khi gui cho Gemini!\n");
        esp_http_client_cleanup(client);
        return NULL;
    }

    // Bước 7: Mở nắp vung lấy Status Code
    esp_http_client_fetch_headers(client);
    int status_code = esp_http_client_get_status_code(client);

    if (status_code != 200) {
        // Đọc đoạn mã lỗi để debug
        char err_buf[1024] = {0};
        esp_http_client_read(client, err_buf, sizeof(err_buf) - 1);
        printf("Loi Gemini API! Status: %d\n>> Body loi: %s\n", status_code, err_buf);
        esp_http_client_cleanup(client);
        return NULL;
    }

    // Bước 8: Xin RAM để hứng phản hồi Json
    char *response_buffer = malloc(4096);
    if (response_buffer == NULL) {
        printf("Loi: Khong du RAM de doc phan hoi Gemini!\n");
        esp_http_client_cleanup(client);
        return NULL;
    }

    memset(response_buffer, 0, 4096);
    int rlen = esp_http_client_read(client, response_buffer, 4095);
    esp_http_client_cleanup(client); // Đóng ngay HTTP Client

    if (rlen <= 0) {
        printf("Loi: Khong doc duoc data tu Gemini.\n");
        free(response_buffer);
        return NULL;
    }
    response_buffer[rlen] = '\0';

    // === PHẦN BÓC TÁCH KẾT QUẢ===
    
    // Bước 9: Parse phản hồi JSON (Cau truc: root -> candidates[0] -> content -> parts[0] -> text)
    cJSON *root = cJSON_Parse(response_buffer);
    free(response_buffer); // Lại dọn RAM nhanh

    if (root == NULL) {
        printf("Loi: Parse JSON tong that bai.\n");
        return NULL;
    }

    // Boc tach tung tầng JSON và dùng Guard Clause an toàn
    cJSON *candidates = cJSON_GetObjectItem(root, "candidates");
    if (!cJSON_IsArray(candidates)) {
        printf("Loi: 'candidates' khong phai mang.\n");
        cJSON_Delete(root);
        return NULL;
    }

    cJSON *cand_item = cJSON_GetArrayItem(candidates, 0);
    if (cand_item == NULL) {
        printf("Loi: Mang 'candidates' rong.\n");
        cJSON_Delete(root);
        return NULL;
    }

    cJSON *content = cJSON_GetObjectItem(cand_item, "content");
    if (content == NULL) {
        printf("Loi: Khong tim thay 'content'.\n");
        cJSON_Delete(root);
        return NULL;
    }

    cJSON *parts = cJSON_GetObjectItem(content, "parts");
    if (!cJSON_IsArray(parts)) {
        printf("Loi: 'parts' khong phai mang.\n");
        cJSON_Delete(root);
        return NULL;
    }

    cJSON *part_item = cJSON_GetArrayItem(parts, 0);
    if (part_item == NULL) {
        printf("Loi: Mang 'parts' rong.\n");
        cJSON_Delete(root);
        return NULL;
    }

    // Bước 10: Chấm dứt truy xuất, đụng rễ text
    cJSON *text_val = cJSON_GetObjectItem(part_item, "text");
    if (!cJSON_IsString(text_val) || text_val->valuestring == NULL) {
        printf("Loi: Truong 'text' khong hop le.\n");
        cJSON_Delete(root);
        return NULL;
    }

    // Bước 11: Thành Công -> Chép chuỗi Json thành chuỗi ký tự trả ra ngoài
    char *result_json_string = strdup(text_val->valuestring);
    printf(">> Gemini tra ve JSON chot: %s\n", result_json_string);

    cJSON_Delete(root);
    return result_json_string;
}

// ==============================================================================
// STREAMING RECORD → FPT STT
// ==============================================================================
// Thay vì: ghi âm toàn bộ → lấy RAM (tốn 70KB) → gửi HTTP
// Cách mới: HTTP mở trước → Đọc Mic -> Stream từng tí chunk ra mạng ngay
// ==============================================================================
char* stream_record_to_fpt_stt(void) {
    // Bước 1: Tính toán kích thước file WAV cố định tối đa cực hạn HTTP
    uint32_t max_pcm_bytes = (MIC_SAMPLE_RATE * MAX_RECORD_MS / 1000) * sizeof(int16_t); // Dung lượng PCM
    uint32_t wav_total_size = 44 + max_pcm_bytes; // Header WAV (44byte) + Size PCM

    printf(">> [STREAMING] Kich thuoc WAV co dinh: %lu bytes (Header 44 + PCM %lu)\n",
           (unsigned long)wav_total_size, (unsigned long)max_pcm_bytes);

    // Kích hoạt đèn LED (GPIO 2) báo hiệu đã sẵn sàng ghi âm/chờ nói
    gpio_set_level(2, 1); 

    // === PHASE 1: CHỜ GIỌNG NÓI ===
    printf(">> Dang cho ban noi... (Thoi gian cho: %d ms)\n", WAIT_BEFORE_SPEAK_MS);

    int16_t chunk[MIC_CHUNK_SIZE]; // Chén hứng âm thanh nhỏ gọn (256 biến)
    int64_t wait_start = esp_timer_get_time() / 1000;
    int first_chunk_samples = 0;

    // Bước 2: Liên tục đọc âm thanh, nếu xuất hiện sóng âm lớn -> Nhảy vào Phase 2 (Ghi & Gửi)
    while (1) {
        int64_t now = esp_timer_get_time() / 1000;
        if ((now - wait_start) > WAIT_BEFORE_SPEAK_MS) {
            printf(">> Het thoi gian cho! Khong nghe thay gi.\n");
            gpio_set_level(2, 0); // Tat LED khi timeout khong noi
            return NULL; 
        }

        int n = mic_read_chunk(chunk, MIC_CHUNK_SIZE);
        if (n < 0) continue;

        int16_t max_amp = mic_get_max_amplitude(chunk, n);
        if (max_amp > VOICE_THRESHOLD) {
            printf(">> Phat hien tieng noi! (Bien do: %d). Mo ket noi HTTP...\n", max_amp);
            first_chunk_samples = n; // Giữ lại mẻ âm thanh đầu tiên bắt được trúng nốt nói
            break; 
        }
    }

    // === PHASE 2: MỞ HTTP VÀ STREAM TRỰC TIẾP ===

    // Bước 3: Đánh dấu Header format File WAV tiêu chuẩn
    uint8_t wav_hdr[44];
    uint16_t num_ch = 1;
    uint32_t sr = MIC_SAMPLE_RATE;
    uint16_t bps = MIC_BITS_PER_SAMPLE;
    uint16_t ba = num_ch * (bps / 8);     
    uint32_t br = sr * ba;                
    uint32_t data_sz = max_pcm_bytes;
    uint32_t chunk_sz = 36 + data_sz;

    memcpy(wav_hdr, "RIFF", 4);
    memcpy(wav_hdr + 4, &chunk_sz, 4);
    memcpy(wav_hdr + 8, "WAVE", 4);
    memcpy(wav_hdr + 12, "fmt ", 4);
    uint32_t sc1 = 16; memcpy(wav_hdr + 16, &sc1, 4);
    uint16_t af = 1;   memcpy(wav_hdr + 20, &af, 2);
    memcpy(wav_hdr + 22, &num_ch, 2);
    memcpy(wav_hdr + 24, &sr, 4);
    memcpy(wav_hdr + 28, &br, 4);
    memcpy(wav_hdr + 32, &ba, 2);
    memcpy(wav_hdr + 34, &bps, 2);
    memcpy(wav_hdr + 36, "data", 4);
    memcpy(wav_hdr + 40, &data_sz, 4);

    // Bước 4: Khởi tạo HTTP Client
    esp_http_client_config_t config = {
        .url = "https://api.fpt.ai/hmi/asr/general",
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 15000,
        .buffer_size = 2048,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        printf("Loi: Khong the khoi tao HTTP client!\n");
        gpio_set_level(2, 0); // Tat LED khi loi ket noi
        return NULL;
    }

    esp_http_client_set_method(client, HTTP_METHOD_POST);
    esp_http_client_set_header(client, "api-key", FPT_API_KEY);

    // Mở kết nối với content-length CỐ ĐỊNH cực lớn 
    if (esp_http_client_open(client, wav_total_size) != ESP_OK) {
        printf("Loi: Khong the mo ket noi HTTP!\n");
        esp_http_client_cleanup(client);
        gpio_set_level(2, 0); // Tat LED vi mo ket noi fail
        return NULL;
    }

    // Bước 5: Phóng phi tiêu Header WAV đi liền
    esp_http_client_write(client, (const char*)wav_hdr, 44);
    uint32_t total_pcm_sent = 0;

    // Phóng phát tiếng nói đầu tiên
    uint32_t first_bytes = first_chunk_samples * sizeof(int16_t);
    if (first_bytes > max_pcm_bytes) first_bytes = max_pcm_bytes;
    esp_http_client_write(client, (const char*)chunk, first_bytes);
    total_pcm_sent += first_bytes;

    printf(">> Dang ghi am va stream truc tiep len FPT...\n");

    // Bước 6: Vòng lặp thu MIC -> Trực tiếp đi thẳng ra Cloud
    int64_t record_start = esp_timer_get_time() / 1000;
    int64_t last_voice_time = record_start;

    while (total_pcm_sent < max_pcm_bytes) {
        int64_t now = esp_timer_get_time() / 1000;

        // Tình huống 1: Nói quá dài (thời hạn Maximum time)
        if ((now - record_start) > MAX_RECORD_MS) {
            printf(">> Het thoi gian ghi am (%d ms).\n", MAX_RECORD_MS);
            break;
        }

        // Tình huống 2: Đang nói thì im lặng (Stop stream)
        if ((now - last_voice_time) > SILENCE_TIMEOUT_MS) {
            printf(">> Im lang %d ms. Dung ghi.\n", SILENCE_TIMEOUT_MS);
            break;
        }

        // Đọc chén âm thanh
        int n = mic_read_chunk(chunk, MIC_CHUNK_SIZE);
        if (n <= 0) continue;

        // Canh chỉnh Size
        uint32_t bytes_to_send = n * sizeof(int16_t);
        if (total_pcm_sent + bytes_to_send > max_pcm_bytes) {
            bytes_to_send = max_pcm_bytes - total_pcm_sent;
        }

        // ĐẨY KHÔNG LƯU HTTP!
        esp_http_client_write(client, (const char*)chunk, bytes_to_send);
        total_pcm_sent += bytes_to_send;

        // Reset bộ đo khoảng vắng nếu nhận diện tiếng (giống kiểu Watchdog)
        int16_t max_amp = mic_get_max_amplitude(chunk, n);
        if (max_amp > VOICE_THRESHOLD) {
            last_voice_time = now;
        }
    }

    // Bước 7: Mưu mẹo để đóng cửa Giao dịch
    // Nếu kết thúc nói sớm, chưa đủ kích thước Max Length (Đã hứa với HTTP Header WAV ở xa)
    // Server FPT sẽ bị tắc (vì móng chờ gởi nốt Data) -> Chèn sóng âm chết (Zero) để đắp mộ đủ Size
    if (total_pcm_sent < max_pcm_bytes) {
        printf(">> Dem %lu bytes im lang de du kich thuoc WAV...\n",
               (unsigned long)(max_pcm_bytes - total_pcm_sent));
        int16_t silence[256] = {0}; 
        while (total_pcm_sent < max_pcm_bytes) {
            uint32_t remaining = max_pcm_bytes - total_pcm_sent;
            uint32_t pad = remaining > sizeof(silence) ? sizeof(silence) : remaining;
            esp_http_client_write(client, (const char*)silence, pad);
            total_pcm_sent += pad;
        }
    }

    printf(">> Da gui xong %lu bytes PCM. Cho FPT xu ly...\n", (unsigned long)total_pcm_sent);
    gpio_set_level(2, 0); // Tat LED khi da noi xong va dong Stream

    // === PHASE 3: ĐỌC KẾT QUẢ VÀ TRẢ VỀ TEXT QUANH QUẤT (JSON) ===
    
    // Bước 8: Thu gom Headers phản hồi Status (200 OK)
    esp_http_client_fetch_headers(client);
    int status_code = esp_http_client_get_status_code(client);
    if (status_code != 200) {
        printf("Loi API FPT! Status Code: %d\n", status_code);
        esp_http_client_cleanup(client);
        return NULL;
    }

    // Đọc Body của FPT Text-to-Speech JSON
    char response_buffer[1024] = {0};
    int rlen = esp_http_client_read(client, response_buffer, sizeof(response_buffer) - 1);
    esp_http_client_cleanup(client); 

    if (rlen <= 0) {
        printf("Loi: Khong doc duoc phan hoi tu FPT.\n");
        return NULL;
    }

    response_buffer[rlen] = '\0';
    printf(">> FPT phan hoi: %s\n", response_buffer);

    // Bước 9: Parse Cú pháp JSON của FPT
    cJSON *root = cJSON_Parse(response_buffer);
    if (root == NULL) {
        printf("Loi: Parse JSON that bai.\n");
        return NULL;
    }

    // Guard Clause Error Logic
    cJSON *status_json = cJSON_GetObjectItem(root, "status");
    if (status_json != NULL && cJSON_IsNumber(status_json) && status_json->valueint != 0) {
        cJSON *msg = cJSON_GetObjectItem(root, "message");
        printf("Loi Server FPT (Ma %d): %s\n", status_json->valueint,
               (msg && cJSON_IsString(msg)) ? msg->valuestring : "Khong ro");
        cJSON_Delete(root);
        return NULL;
    }

    // Xuyên lớp list hypothesis
    cJSON *hypotheses = cJSON_GetObjectItem(root, "hypotheses");
    if (!cJSON_IsArray(hypotheses)) {
        printf("Loi: Khong tim thay mang hypotheses.\n");
        cJSON_Delete(root);
        return NULL;
    }

    cJSON *first_item = cJSON_GetArrayItem(hypotheses, 0);
    if (first_item == NULL) {
        printf("Loi: Mang hypotheses rong.\n");
        cJSON_Delete(root);
        return NULL;
    }

    // Đụng chạm Node "utterance" (Văn bản chép được của User)
    cJSON *utterance = cJSON_GetObjectItem(first_item, "utterance");
    if (!cJSON_IsString(utterance) || utterance->valuestring == NULL) {
        printf("Loi: Khong tim thay utterance.\n");
        cJSON_Delete(root);
        return NULL;
    }

    // Bước 10: Sao chép qua con trỏ String gốc vả Return text
    char *result = strdup(utterance->valuestring);
    printf(">> [STREAMING STT] Thanh cong: %s\n", result);

    cJSON_Delete(root);
    return result;
}
