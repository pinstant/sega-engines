/* SPDX-License-Identifier: LicenseRef-PicoDrive */
#include "emulator.h"
#include <pico/pico_int.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
int main(int argc,char **argv){if(argc!=3)return 2;FILE *f=fopen(argv[1],"rb");if(!f)return 2;fseek(f,0,SEEK_END);size_t n=ftell(f);rewind(f);void *p=malloc(n);fread(p,1,n,f);fclose(f);Engine *e=calloc(1,sizeof *e);if(!em_open(e,p,n,2)){puts("load failed");return 1;}free(p);int peak=0;clock_t t=clock();for(int i=0;i<240;i++){if(i==120)em_button(e,0,7,1);if(i==122)em_button(e,0,7,0);if(i==180)em_button(e,0,7,1);if(i==182)em_button(e,0,7,0);em_frame(e);for(unsigned j=0;j<e->audio_frames*2;j++){int v=abs(e->audio[j]);if(v>peak)peak=v;}}
 printf("%u x %u, %llu frames, %llu PCM, %.2f ms/frame\n",e->video_width,e->video_height,(unsigned long long)e->frames,(unsigned long long)e->pcm_frames,1000.0*(clock()-t)/CLOCKS_PER_SEC/e->frames);
 f=fopen(argv[2],"wb");fprintf(f,"P6\n%u %u\n255\n",e->video_width,e->video_height);for(unsigned i=0;i<e->video_width*e->video_height;i++){uint32_t p=e->pixels[i];unsigned char c[]={p>>16,p>>8,p};fwrite(c,1,3,f);}fclose(f);
 printf("Audio peak %d, AHW %x, PWM control %x cycle %x slave pc %x\n",peak,PicoIn.AHW,Pico32x.regs[0x30/2],Pico32x.regs[0x32/2],sh2s[1].pc);if(peak<100){puts("audio silent unexpectedly");return 1;}
 size_t len=0;void *state=em_state(e,&len);if(!state){puts("state failed");return 1;}if(em_restore(e,state,len-1)){puts("truncated state accepted");return 1;}
 ((unsigned char*)state)[len-1]^=1;if(em_restore(e,state,len)){puts("corrupt state accepted");return 1;}((unsigned char*)state)[len-1]^=1;
 for(int i=0;i<30;i++)em_frame(e);uint32_t a=em_hash(e->pixels,e->video_width*e->video_height*4),pcm=em_hash(e->audio,e->audio_frames*4);if(!em_restore(e,state,len)){puts("restore failed");return 1;}for(int i=0;i<30;i++)em_frame(e);if(a!=em_hash(e->pixels,e->video_width*e->video_height*4)||pcm!=em_hash(e->audio,e->audio_frames*4)){puts("replay mismatch");return 1;}printf("State replay matched; %zu bytes\n",len);free(state);em_close(e);free(e);return 0;}
