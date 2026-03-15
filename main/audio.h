#ifndef AUDIO_H
#define AUDIO_H

#include <stdint.h>
#include <stddef.h>

// MAX98357A
// Nối dây:
// BCLK -> 26
// LRC  -> 25
// DIN  -> 22
// GND -> GND
// Vin -> Vin

#define I2S_BCK_IO      26 
#define I2S_WS_IO       25 
#define I2S_DO_IO       22 
#define DEFAULT_SAMPLE_RATE 44100

void init_speaker_i2s(void);

void play_mp3_audio(const uint8_t *mp3_data, size_t mp3_size);

void set_audio_volume(float vol);

#endif 