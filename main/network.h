#ifndef NETWORK_H
#define NETWORK_H

#include <stdint.h>
#include <stddef.h>

void wifi_connect(const char* ssid, const char* pass);

uint8_t* download_audio_to_ram(const char* url, size_t *out_size);

uint8_t* get_audio_from_fpt_tts(const char* text_to_speak, size_t *out_size);

char* stream_record_to_fpt_stt(void);

char* get_command_from_gemini(const char* user_text);

#endif 