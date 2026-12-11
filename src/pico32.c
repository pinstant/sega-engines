/* SPDX-License-Identifier: LicenseRef-PicoDrive */
#include "emulator.h"
#include <pico/pico_int.h>
#include <pico/state.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
static Engine *active;
static int16_t sound_buffer[2048*2];
static uint16_t raster[320*256];static unsigned width=320,height=224,top;

void lprintf(const char *fmt,...){(void)fmt;}
void *plat_mmap(unsigned long addr,size_t size,int exec,int fixed){(void)addr;(void)fixed;if(exec)return NULL;void *base=calloc(1,size+4096+sizeof(void*));if(!base)return NULL;uintptr_t aligned=((uintptr_t)base+sizeof(void*)+4095)&~(uintptr_t)4095;((void**)aligned)[-1]=base;return(void*)aligned;}
void plat_munmap(void *p,size_t n){(void)n;if(p)free(((void**)p)[-1]);}
void *plat_mremap(void *p,size_t oldsize,size_t n){void *out=plat_mmap(0,n,0,0);if(!out)return NULL;if(p)memcpy(out,p,oldsize<n?oldsize:n);plat_munmap(p,oldsize);return out;}
void *plat_mem_get_for_drc(size_t n){(void)n;return NULL;}
int plat_mem_set_exec(void *p,size_t n){(void)p;(void)n;return -1;}
int plat_drc_jit_set_exec(void *p,size_t n){(void)p;(void)n;return -1;}
void plat_drc_jit_protect(int w){(void)w;}
void cache_flush_d_inval_i(void *s,void *e){(void)s;(void)e;}
void PicoMemSetupPico(void){} /* Unreachable: this engine accepts 32X only. */
int mp3_get_bitrate(void *f,int n){(void)f;(void)n;return 0;}
void mp3_start_play(void *f,int p){(void)f;(void)p;}
void mp3_update(s32 *b,int n,int stereo){(void)b;(void)n;(void)stereo;}
int ogg_get_length(void *f){(void)f;return 0;}
void ogg_start_play(void *f,int p){(void)f;(void)p;}
void ogg_stop_play(void){}
void ogg_update(s32 *b,int n,int stereo){(void)b;(void)n;(void)stereo;}
void emu_video_mode_change(int start_line,int line_count,int start_col,int col_count){(void)start_col;width=col_count==256?256:320;height=line_count>240?240:line_count;top=start_line<0?0:(unsigned)start_line;if(top+height>256)top=0;memset(raster,0,sizeof raster);PicoDrawSetOutBuf(raster,width*2);}
void emu_32x_startup(void){PicoDrawSetOutFormat(PDF_RGB555,0);PicoDrawSetOutBuf(raster,width*2);}
static void sound_write(int len){if(active&&len>=0&&len<=sizeof active->audio){memcpy(active->audio,PicoIn.sndOut,(size_t)len);active->audio_frames=(unsigned)len/4;}}
int em_open(Engine *e,const void *rom,size_t n,int system){
 memset(e,0,sizeof *e);if(!rom||n<1024||n>8*1024*1024||system!=2||memcmp((const char*)rom+0x100,"SEGA 32X",8))return 0;
 e->system=2;e->rom_hash=em_hash(rom,n);active=e;memset(&PicoIn,0,sizeof PicoIn);PicoIn.opt=POPT_EN_FM|POPT_EN_PSG|POPT_EN_Z80|POPT_EN_STEREO|POPT_EN_32X|POPT_EN_PWM;PicoIn.regionOverride=4;PicoIn.autoRgnOrder=0x148;PicoIn.sndRate=48000;PicoIn.sndOut=sound_buffer;PicoIn.writeSound=sound_write;
 PicoInit();e->core=e;unsigned char *data=NULL;unsigned size=0;
 if(PicoCartLoad(NULL,rom,(unsigned)n,&data,&size,0)||PicoCartInsert(data,size,NULL)){em_close(e);return 0;}
 PicoSetInputDevice(0,PICO_INPUT_PAD_6BTN);PicoSetInputDevice(1,PICO_INPUT_PAD_6BTN);PicoLoopPrepare();PicoIn.sndOut=sound_buffer;PicoIn.writeSound=sound_write;PsndRerate(0);PicoDrawSetOutFormat(PDF_RGB555,0);PicoDrawSetOutBuf(raster,width*2);e->video_width=320;e->video_height=224;return 1;
}
void em_close(Engine *e){if(e->core)PicoExit();e->core=NULL;active=NULL;}
void em_frame(Engine *e){e->audio_frames=0;PicoFrame();e->video_width=width;e->video_height=height;e->pal=Pico.m.pal;
 for(unsigned y=0;y<height;y++)for(unsigned x=0;x<width;x++){unsigned c=raster[(y+top)*width+x],r=(c>>11)&31,g=(c>>5)&63,b=c&31;e->pixels[y*width+x]=0xff000000u|(((r<<3)|(r>>2))<<16)|(((g<<2)|(g>>4))<<8)|((b<<3)|(b>>2));}
 e->frames++;e->pcm_frames+=e->audio_frames;
}
void em_button(Engine *e,int p,int b,int down){(void)e;static const unsigned bits[]={0,1,2,3,6,4,5,7,10,9,8,11};if(p<0||p>1||b<0||b>=12)return;if(down)PicoIn.pad[p]|=1u<<bits[b];else PicoIn.pad[p]&=~(1u<<bits[b]);}
void em_reset(Engine *e){(void)e;PicoReset();}
void *em_sram(Engine *e,size_t *n){(void)e;*n=Pico.sv.data&&Pico.sv.end>=Pico.sv.start?(size_t)Pico.sv.end-Pico.sv.start+1:0;if(*n>256*1024)*n=0;return *n?Pico.sv.data:NULL;}
typedef struct {unsigned char *data;size_t n,at,used;int failed;} Stream;
static size_t rd(void *p,size_t sz,size_t count,void *v){Stream *s=v;if(!sz)return 0;if(count>(s->n-s->at)/sz){s->failed=1;return 0;}size_t n=sz*count;memcpy(p,s->data+s->at,n);s->at+=n;return count;}
static size_t wr(void *p,size_t sz,size_t count,void *v){Stream *s=v;if(!sz)return 0;if(count>(s->n-s->at)/sz){s->failed=1;return 0;}size_t n=sz*count;memcpy(s->data+s->at,p,n);s->at+=n;if(s->at>s->used)s->used=s->at;return count;}
static size_t eof(void *v){Stream *s=v;return s->at>=s->n;}
static int seek(void *v,long off,int whence){Stream *s=v;int64_t at=(whence==SEEK_SET?0:whence==SEEK_CUR?s->at:s->used)+(int64_t)off;if(at<0||(uint64_t)at>s->n){s->failed=1;return -1;}s->at=(size_t)at;return 0;}
typedef struct {uint32_t magic,version,rom,size,checksum,system;} Header;
void *em_state(Engine *e,size_t *n){size_t cap=2*1024*1024;Header *h=malloc(sizeof *h+cap);if(!h)return NULL;Stream s={(unsigned char*)(h+1),cap,0,0,0};if(PicoStateFP(&s,1,rd,wr,eof,seek)||s.failed){free(h);return NULL;}*h=(Header){0x31584750,1,e->rom_hash,(uint32_t)s.used,em_hash(h+1,s.used),2};*n=sizeof *h+s.used;return h;}
int em_restore(Engine *e,const void *p,size_t n){Header h;if(!p||n<sizeof h)return 0;memcpy(&h,p,sizeof h);if(h.magic!=0x31584750||h.version!=1||h.rom!=e->rom_hash||h.system!=2||h.size>2*1024*1024||n!=sizeof h+h.size||h.checksum!=em_hash((const char*)p+sizeof h,h.size))return 0;Stream s={(unsigned char*)p+sizeof h,h.size,0,h.size,0};return PicoStateFP(&s,0,rd,wr,eof,seek)==0&&!s.failed;}
