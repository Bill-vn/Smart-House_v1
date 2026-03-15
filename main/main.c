#include "audio.h"
#include "execute_json.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mic.h"
#include "network.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "Setup.h"


// ==============================================================================
// TASK CHÍNH: Vỗ tay → Stream ghi âm trực tiếp lên FPT STT → In kết quả
// ==============================================================================
void main_task(void *arg) {
  // Bước 1: Gọi hàm kết nối Wi-Fi (Sẽ chặn ở đây cho tới khi lấy được IP)
  wifi_connect(WIFI_SSID, WIFI_PASS);

  printf("\n========================================\n");
  printf("HE THONG SAN SANG!\n");
  printf("Vo tay 2 lan de kich hoat ghi am.\n");
  printf("(Streaming mode - RAM chi ton ~2KB)\n");
  printf("========================================\n\n");

  // Vòng lặp vô tận của nhà thông minh
  while (1) {
    // Bước 2: Chờ người dùng vỗ tay 2 lần (hàm chặn - blocking)
    if (!detect_double_clap()) {
      printf("Loi I2S! Thu lai sau 2 giay...\n");
      vTaskDelay(pdMS_TO_TICKS(2000));
      continue;
    }

    printf("\n--- BAT DAU GHI AM (STREAMING) ---\n");
    
    // Bước 3: Thu âm giọng nói và bắn thẳng (stream) lên server Speech-to-Text của FPT
    // Kết quả trả về là chuỗi văn bản (Text) nội dung câu nói của người dùng
    char *text_result = stream_record_to_fpt_stt();

    // Bước 4: Kiểm tra kết quả, nếu có Text thì gửi sang Gemini xử lý
    if (text_result != NULL) {
      printf("\n============================================\n");
      printf(">> BAN DA NOI: %s\n", text_result);
      printf("============================================\n\n");

      // Bước 5: Đẩy câu nói cho Trí tuệ nhân tạo Gemini phân tích -> Trả về cấu trúc JSON
      char *json_ans = get_command_from_gemini(text_result);
      
      // Bước 6: Khởi tạo/Reset lại trạng thái các chân điều khiển thiết bị
      init_smart_home_gpio();

      // Bước 7: Phân tích cú pháp JSON lệnh điều khiển và kích điện đóng/ngắt thiết bị thật
      execute_ai_command(json_ans);
      
      // Chú ý: Dùng xong RAM chuỗi JSON thì phải dọn dẹp trả lại cho hệ thống
      free(json_ans);

    } else {
      printf("Khong nhan duoc ket qua. Quay lai che do cho...\n\n");
    }
    
    // Chú ý: Dọn rác bộ nhớ chuỗi văn bản FPT trả về
    free(text_result);

    // Bước 8: Nghỉ ngơi 0.5s để chống treo Task rổi quay lại vòng lặp mới nghe vỗ tay
    vTaskDelay(pdMS_TO_TICKS(500));
  }
}

// ==============================================================================
// TASK DEBUG: Liên tục in ra biên độ âm thanh để căn chỉnh ngưỡng
// ==============================================================================
void debug_mic_task(void *arg) {
  printf("\n--- BAT DAU TASK DEBUG MIC ---\n");
  while (1) {
    // Đo đạc một cụm âm thanh từ Micro
    int amp = get_current_mic_amplitude();
    if (amp >= 0) {
      printf("Do to: %5d |", amp);
      // Vẽ thanh ngang (Progress bar) bằng mã ASCII để trực quan độ to nhỏ
      int bar_len = amp / 500;
      if (bar_len > 60)
        bar_len = 60;
      for (int i = 0; i < bar_len; i++)
        printf("=");
      printf("\n");
    }
    // Trễ 50ms cho người dùng khỏi bị ngợp bởi Log
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

// ==============================================================================
// TASK DEBUG: Thử nghiệm API của Gemini hoạt động
// ==============================================================================
void debug_gemini_api(void *arg) {
  wifi_connect(WIFI_SSID, WIFI_PASS);
  
  // Gửi một lệnh thô, cứng không cần ghi âm cho API
  char *json_ans = get_command_from_gemini("Bật quạt cho tôi");
  init_smart_home_gpio();

  // Dịch JSON thực thi thiết bị
  execute_ai_command(json_ans);

  // Tự tiêu hủy chính tắc vụ (Task) này vì chỉ chải 1 lần để nháp
  vTaskDelete(NULL);
}

// ==============================================================================
// TASK DEBUG: Thử nghiệm kết nối Loa và Audio rỗng
// ==============================================================================
void debug_loa(void *arg) {
  wifi_connect(WIFI_SSID, WIFI_PASS);
  init_speaker_i2s();

  size_t mp3_size = 0;
  
  // Rút chuỗi file MP3 cô gái đọc từ FPT với câu lệnh cứng
  uint8_t *mp3_buffer = get_audio_from_fpt_tts("Anh Độ Mi Xi", &mp3_size);

  // Nếu tải file mượt mà, quăng sang loa giải mã bật nhạc
  if (mp3_buffer != NULL && mp3_size > 0) {
    play_mp3_audio(mp3_buffer, mp3_size);
    free(mp3_buffer); // Giải phóng ram ngay lúc tải xong phát xong

  } else {
    printf("Loi: Khong the lay file MP3 tu FPT TTS.\n");
  }

  // Tiêu hủy nhiệm vụ để nhường CPU cho cái khác
  vTaskDelete(NULL);
}

// ==============================================================================
// MAIN APP ENTRY - ĐIỂM BẮT ĐẦU CỦA TOÀN BỘ CHƯƠNG TRÌNH
// ==============================================================================
void app_main(void) {
  printf("========== KHOI TAO HE THONG SMART HOME ==========\n");

  // Bước 1: Khởi tạo phần cứng cơ bản bắt buộc
  // Giao tiếp qua I2S chuẩn vi điều khiển âm thanh RX (Micro) và TX (Speaker)
  init_mic_i2s();
  init_speaker_i2s();

  // Mồi những luồng (Task) cho Hệ điều hành thời gian thực FreeRTOS

  // Tùy chọn 1: Xem biểu đồ âm lượng để gạn lọc ngưỡng nghe phù hợp cho Mic
  //xTaskCreate(debug_mic_task, "debug_mic_task", 4096, NULL, 5, NULL);

  // Tùy chọn 2: Test chay bộ não điện toán Gemini không qua mồm Micro
  // xTaskCreate(debug_gemini_api, "debug_gemini_api", 4096, NULL, 5, NULL);

  // Tùy chọn 3: Test phần xuất khẩu âm thanh FPT coi Loa bị rè hay tịt
  //xTaskCreate(debug_loa, "debug_loa", 40480, NULL, 5, NULL);

  //Tùy chọn 4: Phiên bản hoàn tất (vỗ tay 2 phát -> gửi record wav stream -> STT -> Gemini -> Loa/Relay)
  xTaskCreate(main_task, "main_task", 40480, NULL, 5, NULL); 
}