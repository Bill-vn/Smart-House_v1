#ifndef SMART_HOME_H
#define SMART_HOME_H

#include <stdint.h>

// Định nghĩa các chân gpio 
#define PIN_RELAY_FAN                4
#define PIN_RELAY_LIGHT_BEDROOM      18
#define PIN_RELAY_LIGHT_LIVINGROOM   19
#define PIN_RELAY_LIGHT_KITCHEN      21

// khởi tạo các chân gpio
void init_smart_home_gpio(void);

// nhận chuỗi json (từ Gemini api), điều khiển thiết bị và phát giọng nói
void execute_ai_command(const char* json_string);

#endif