/* SPDX-License-Identifier: MIT */
#ifndef EMULATOR_H
#define EMULATOR_H
#include <stdint.h>
#include <stddef.h>
#define EM_WIDTH 320
#define EM_HEIGHT 240
typedef struct Engine {
 void *core; uint32_t rom_hash; size_t state_size;
 uint32_t pixels[EM_WIDTH*EM_HEIGHT]; int16_t audio[2048*2];
 unsigned audio_frames,video_width,video_height; int pal,system;
 uint64_t frames,pcm_frames;
} Engine;
uint32_t em_hash(const void*,size_t);
int em_open(Engine*,const void*,size_t,int);
void em_close(Engine*);
void em_frame(Engine*);
void em_button(Engine*,int,int,int);
void em_reset(Engine*);
void *em_state(Engine*,size_t*);
int em_restore(Engine*,const void*,size_t);
void *em_sram(Engine*,size_t*);
#endif
