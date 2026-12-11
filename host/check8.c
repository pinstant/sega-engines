/* SPDX-License-Identifier: MIT */
#include "emulator.h"
#include "sms_internal.h"
#include "sms.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned failures,checks;
#define CHECK(x) do{checks++;if(!(x)){fprintf(stderr,"FAIL %u: %s\n",__LINE__,#x);failures++;}}while(0)
static void frames(Engine *e,int n){while(n--)em_frame(e);}
int main(int argc,char **argv){
 if(argc!=4)return 2;FILE *f=fopen(argv[1],"rb");if(!f)return 2;fseek(f,0,SEEK_END);size_t len=ftell(f);rewind(f);void *rom=malloc(len);CHECK(fread(rom,1,len,f)==len);fclose(f);
 Engine *e=calloc(1,sizeof *e);int system=atoi(argv[2]);
 unsigned char tiny[8192];memset(tiny,0xff,sizeof tiny);memcpy(tiny+0x1ff0,"TMR SEGA",8);tiny[0x1fff]=(system?0x60:0x40)|0x0c;
 CHECK(!em_open(e,rom,4u*1024*1024+1,system));CHECK(em_open(e,tiny,sizeof tiny,system));if(e->core){em_frame(e);em_close(e);}
 CHECK(!em_open(e,rom,1,system));CHECK(em_open(e,rom,len,system));if(!e->core)return 1;
 frames(e,360);if(system){em_button(e,0,7,1);frames(e,2);em_button(e,0,7,0);frames(e,60);em_button(e,0,7,1);frames(e,2);em_button(e,0,7,0);}else{em_button(e,0,4,1);frames(e,2);em_button(e,0,4,0);}em_button(e,0,5,1);frames(e,2);em_button(e,0,5,0);frames(e,60);em_button(e,0,system?5:4,1);frames(e,2);em_button(e,0,system?5:4,0);frames(e,300);
 size_t n=0;unsigned char *state=em_state(e,&n);CHECK(state&&n>10000&&n<2*1024*1024);CHECK(!em_restore(e,state,n-1));state[n-1]^=1;CHECK(!em_restore(e,state,n));state[n-1]^=1;e->rom_hash^=1;CHECK(!em_restore(e,state,n));e->rom_hash^=1;
 em_button(e,0,3,1);frames(e,60);em_button(e,0,3,0);frames(e,2);uint32_t video=em_hash(e->pixels,e->video_width*e->video_height*4),audio=em_hash(e->audio,e->audio_frames*4);
 CHECK(em_restore(e,state,n));em_button(e,0,3,1);frames(e,60);em_button(e,0,3,0);frames(e,2);CHECK(em_hash(e->pixels,e->video_width*e->video_height*4)==video);CHECK(em_hash(e->audio,e->audio_frames*4)==audio);
 CHECK(e->video_width==(system?160:256));CHECK(e->video_height==(system?144:192));CHECK(e->audio_frames>=799&&e->audio_frames<=801);CHECK(e->pcm_frames>e->frames*798&&e->pcm_frames<e->frames*802);
 unsigned visible=0;for(unsigned i=1;i<e->video_width*e->video_height;i++)visible+=e->pixels[i]!=e->pixels[0];CHECK(visible>100);
 int peak=0;for(unsigned i=0;i<e->audio_frames*2;i++){int v=abs(e->audio[i]);if(v>peak)peak=v;}
 f=fopen(argv[3],"wb");if(f){fprintf(f,"P6\n%u %u\n255\n",e->video_width,e->video_height);for(unsigned i=0;i<e->video_width*e->video_height;i++){uint32_t p=e->pixels[i];unsigned char b[]={p>>16,p>>8,p};fwrite(b,1,3,f);}fclose(f);}
 printf("%s: %llu video frames, %llu PCM frames, audio peak %d, state replay matched\n",argv[1],(unsigned long long)e->frames,(unsigned long long)e->pcm_frames,peak);
 size_t ramn=0;unsigned char *ram=em_sram(e,&ramn);CHECK(ram&&ramn==32768);memset(ram,0xa5,ramn);free(state);state=em_state(e,&n);memset(ram,0,ramn);CHECK(em_restore(e,state,n));CHECK(ram[0]==0xa5&&ram[ramn-1]==0xa5);
 free(state);em_reset(e);CHECK(ram[0]==0xa5&&ram[ramn-1]==0xa5);frames(e,1);
 struct SMS_Core *sms=e->core;SMS_write_io(sms,0x7f,0x8e);SMS_write_io(sms,0x7f,0x0f);SMS_write_io(sms,0x7f,0x90);frames(e,3);
 peak=0;for(unsigned i=0;i<e->audio_frames*2;i++){int v=abs(e->audio[i]);if(v>peak)peak=v;}CHECK(peak>100);printf("PSG synthetic tone peak %d\n",peak);
 CHECK(SMS_loadromEx(sms,sms->cart.rom,sms->cart.rom_size,system?SMS_System_GG:SMS_System_SMS,SMS_Region_PAL,SMS_Console_EXPORT));frames(e,3);printf("PAL flag %d, PCM frames %u\n",e->pal,e->audio_frames);CHECK(e->pal&&e->audio_frames>=959&&e->audio_frames<=961);
 em_close(e);free(e);free(rom);printf("%u checks, %u failures\n",checks,failures);return failures?1:0;
}
