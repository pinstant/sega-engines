/* SPDX-License-Identifier: MIT */
#include "emulator.h"
uint32_t em_hash(const void *p,size_t n){const unsigned char *b=p;uint32_t h=2166136261u;while(n--)h=(h^*b++)*16777619u;return h;}
