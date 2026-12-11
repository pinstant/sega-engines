/* SPDX-License-Identifier: MIT */
#include "emulator.h"
#include "sms.h"
#include <stdlib.h>
#include <string.h>
typedef struct {struct SMS_Core sms;uint32_t raster[256*240];int16_t scratch[2048*2];uint8_t *rom;} Context;
static const struct SMS_StateConfig config={false,true};
static uint32_t colour(void *user,uint8_t r,uint8_t g,uint8_t b){Engine *e=user;unsigned scale=e->system==1?17:85;return 0xff000000u|((r*scale)<<16)|((g*scale)<<8)|(b*scale);}
static void samples(void *user,int16_t *p,uint32_t count){Engine *e=user;count/=2;unsigned available=2048-e->audio_frames;if(count>available)count=available;memcpy(e->audio+e->audio_frames*2,p,count*4);e->audio_frames+=count;}
int em_open(Engine *e,const void *rom,size_t size,int system){
 memset(e,0,sizeof *e);if(!rom||size<8192||size>4*1024*1024||(system!=0&&system!=1))return 0;
 e->system=system;e->rom_hash=em_hash(rom,size);Context *c=calloc(1,sizeof *c);if(!c)return 0;e->core=c;
 size_t padded=32768;while(padded<size)padded*=2;c->rom=malloc(padded);if(!c->rom){em_close(e);return 0;}memset(c->rom,0xff,padded);memcpy(c->rom,rom,size);
 if(!SMS_init(&c->sms)){em_close(e);return 0;}
 SMS_set_userdata(&c->sms,e);SMS_set_colour_callback(&c->sms,colour);SMS_set_pixels(&c->sms,c->raster,256,4);
 if(!SMS_loadromEx(&c->sms,c->rom,padded,system==1?SMS_System_GG:SMS_System_SMS,SMS_Region_NTSC,SMS_Console_EXPORT)||!SMS_set_apu_callback(&c->sms,samples,c->scratch,2048,48000)){em_close(e);return 0;}
 SMS_set_use_exact_timing(&c->sms,false);e->video_width=system==1?160:256;e->video_height=system==1?144:192;e->state_size=SMS_get_state_size(&c->sms,&config);return 1;
}
void em_close(Engine *e){Context *c=e->core;if(c){if(c->sms.psg)SMS_quit(&c->sms);free(c->rom);free(c);}e->core=NULL;}
void em_frame(Engine *e){Context *c=e->core;e->audio_frames=0;SMS_run(&c->sms,SMS_RunEndFrame);int x,y,w,h;SMS_get_pixel_region(&c->sms,&x,&y,&w,&h);if(e->system==0){x=y=0;w=256;/* VDP renders active lines from row zero. */}
 if(h>240)h=240;e->video_width=(unsigned)w;e->video_height=(unsigned)h;
 for(int row=0;row<h;row++)memcpy(e->pixels+row*w,c->raster+(row+y)*256+x,(size_t)w*4);
 e->frames++;e->pcm_frames+=e->audio_frames;e->pal=c->sms.region==SMS_Region_PAL;
}
void em_button(Engine *e,int player,int button,int down){Context *c=e->core;static const uint16_t masks[2][8]={{1,2,4,8,16,32,0,SMS_Button_PAUSE},{64,128,256,512,1024,2048,0,0}};if(player<0||player>1||button<0||button>7||(e->system==1&&player))return;SMS_set_buttons(&c->sms,masks[player][button],down!=0);}
void em_reset(Engine *e){Context *c=e->core;SMS_reset(&c->sms);}
void *em_sram(Engine *e,size_t *n){Context *c=e->core;*n=sizeof c->sms.cart_ram.ram;return c->sms.cart_ram.ram;}
typedef struct {uint32_t magic,version,rom,size,checksum,system;} Header;
void *em_state(Engine *e,size_t *n){Context *c=e->core;size_t len=SMS_get_state_size(&c->sms,&config);if(len>2*1024*1024)return NULL;Header *h=malloc(sizeof *h+len);if(!h)return NULL;if(!SMS_savestate(&c->sms,h+1,len,&config)){free(h);return NULL;}*h=(Header){0x31534750,1,e->rom_hash,(uint32_t)len,em_hash(h+1,len),(uint32_t)e->system};*n=sizeof *h+len;return h;}
int em_restore(Engine *e,const void *p,size_t n){Header h;if(!p||n<sizeof h)return 0;memcpy(&h,p,sizeof h);if(h.magic!=0x31534750||h.version!=1||h.rom!=e->rom_hash||h.system!=(unsigned)e->system||h.size!=e->state_size||n!=sizeof h+h.size||h.checksum!=em_hash((const char*)p+sizeof h,h.size))return 0;Context *c=e->core;return SMS_loadstate(&c->sms,(const char*)p+sizeof h,h.size,&config);}
