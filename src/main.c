/* SPDX-License-Identifier: MIT */
#include <pinstant/pin.h>
#include <pinstant/pin_engine.h>
#include "emulator.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#ifndef EM_SYSTEM
#define EM_SYSTEM 0
#endif
static Engine emu;
static struct pin_fb fb;
static int screen_w,screen_h,audio_opened,clock_reset;
static int16_t audio_queue[8192*2];
static unsigned audio_count,audio_read;
static uint64_t audio_dropped;
static uint32_t battery_hash,thumb[160*150];
static unsigned video_width=EM_WIDTH,video_height=EM_HEIGHT;
static void audio_stop(void){
    if(audio_opened)pin_abi()->audio_close();audio_opened=0;audio_count=audio_read=0;
}
static void audio_start(void){
    audio_stop();struct pin_audio_config c={48000,2,PIN_AUDIO_S16,8192};
    if(PIN_ABI_HAS(pin_abi(),audio_open)&&PIN_ABI_HAS(pin_abi(),audio_write)&&PIN_ABI_HAS(pin_abi(),audio_close)&&pin_abi()->audio_open(&c)==0){
        if(c.rate==48000&&c.channels==2&&c.format==PIN_AUDIO_S16)audio_opened=1;else pin_abi()->audio_close();
    }
}
static void lifecycle(const struct pin_event *e){
    if(e->type==PIN_EV_PAUSED||e->type==PIN_EV_SUSPENDING){audio_stop();clock_reset=1;}
    if(e->type==PIN_EV_RESUMED){audio_start();clock_reset=1;}
}
static void feed_audio(void){
    while(audio_opened&&audio_count){
        unsigned count=8192-audio_read;if(count>audio_count)count=audio_count;
        int n=pin_abi()->audio_write(audio_queue+audio_read*2,count);
        if(n<0||(unsigned)n>count){audio_stop();return;}if(!n)break;
        audio_count-=n;audio_read=(audio_read+(unsigned)n)%8192;
    }
}
static void queue_audio(void){
    if(!audio_opened)return;feed_audio();
    for(unsigned i=0;i<emu.audio_frames;i++){
        if(audio_count==8192){audio_dropped+=emu.audio_frames-i;break;}
        unsigned at=(audio_read+audio_count)%8192;
        audio_queue[at*2]=emu.audio[i*2];audio_queue[at*2+1]=emu.audio[i*2+1];audio_count++;
    }
    feed_audio();
}
static void battery_save(void){
    if(!emu.core)return;
    size_t n=0;void *ram=em_sram(&emu,&n);if(!ram||!n)return;uint32_t h=em_hash(ram,n);
    if(h!=battery_hash&&pin_save_write("battery.srm",ram,n)>=0){battery_hash=h;pin_log("Sega: saved %u bytes SRAM",(unsigned)n);}
}
static char slots[64];
static struct pin_overlay_item items[]={
    {.id=1,.kind=PIN_OVI_SLOTS,.max=4,.label="Save states",.text=slots},
    {.id=2,.kind=PIN_OVI_BUTTON,.flags=PIN_OVF_CONFIRM|PIN_OVF_RESUMES,.label="Reset cartridge"},
    {.id=3,.kind=PIN_OVI_INFO,.label="Keyboard",.text="Arrows / Z X C / A S D / Enter"},
    {.id=4,.kind=PIN_OVI_INFO,.label="Quick state",.text="F5 saves slot 1; F8 loads slot 1"},
};
static void slot_labels(void){
    slots[0]=0;for(int i=0;i<4;i++){strcat(slots,pin_state_exists(i)?"Saved":"");if(i<3)strcat(slots,"\n");pin_state_show_thumb(1,i);}pin_overlay_update(&items[0]);
}
static void state_save(int slot){
    size_t n=0;void *p=em_state(&emu,&n);
    for(unsigned y=0;y<150;y++)for(unsigned x=0;x<160;x++)thumb[y*160+x]=emu.pixels[(y*emu.video_height/150)*emu.video_width+x*emu.video_width/160]|0xff000000u;
    int result=p?pin_state_write(slot,p,n,thumb,160,150):-1;free(p);
    pin_log("Sega: state %d save %s",slot+1,result>=0?"OK":"failed");slot_labels();
}
static void state_load(int slot){
    size_t n=0;void *p=pin_state_load(slot,&n);
    if(em_restore(&emu,p,n)){audio_stop();if(!pin_paused())audio_start();clock_reset=1;pin_log("Sega: state %d loaded",slot+1);}
    else pin_log("Sega: state refused (missing, corrupt or different ROM/build)");free(p);
}
static void controls(void){
 const int keys[]={PIN_KEY_UP,PIN_KEY_DOWN,PIN_KEY_LEFT,PIN_KEY_RIGHT,PIN_KEY_Z,PIN_KEY_X,PIN_KEY_C,PIN_KEY_ENTER,PIN_KEY_A,PIN_KEY_S,PIN_KEY_D,PIN_KEY_RIGHTSHIFT};
 const int pads[]={PIN_PAD_UP,PIN_PAD_DOWN,PIN_PAD_LEFT,PIN_PAD_RIGHT,PIN_PAD_X,PIN_PAD_A,PIN_PAD_B,PIN_PAD_START,PIN_PAD_LB,PIN_PAD_Y,PIN_PAD_RB,PIN_PAD_BACK};
 for(int p=0;p<2;p++){
  int down[12];for(int b=0;b<12;b++)down[b]=pin_pad_down(p,pads[b])||(!p&&pin_key_down(keys[b]));
  int x=pin_pad_axis(p,PIN_PAD_AXIS_LX),y=pin_pad_axis(p,PIN_PAD_AXIS_LY);down[2]|=x<-12000;down[3]|=x>12000;down[0]|=y<-12000;down[1]|=y>12000;
  if(down[2]&&down[3])down[2]=down[3]=0;if(down[0]&&down[1])down[0]=down[1]=0;
  for(int b=0;b<12;b++)em_button(&emu,p,b,down[b]);
 }
}
static void upload_video(void){
    video_width=emu.video_width;video_height=emu.video_height;
    memcpy(fb.pixels,emu.pixels,(size_t)video_width*video_height*4);
}
static void present(void){
    struct pin_bo *b=&fb.bo[fb.cur];if(b->flags&PIN_BO_CACHED)pin_cache_clean(b->map,(size_t)video_width*video_height*4);
    int ratio_w=emu.system==1?10:4,ratio_h=emu.system==1?9:3;
    int w=screen_h*ratio_w/ratio_h,h=screen_h;if(w>screen_w){w=screen_w;h=w*ratio_h/ratio_w;}
    struct pin_plane p={0};p.bo_handle=b->handle;p.format=PIN_FMT_XRGB8888;p.pitch=video_width*4;p.src_w=video_width;p.src_h=video_height;
    p.dst_x=(screen_w-w)/2;p.dst_y=(screen_h-h)/2;p.dst_w=w;p.dst_h=h;p.alpha=255;p.filter=PIN_FILTER_NEAREST;
    pin_abi()->display_commit(&p,1,PIN_COMMIT_WAIT);fb.cur^=1;fb.pixels=fb.bo[fb.cur].map;
}
static void notice(const char *text){
    struct pin_fb ui;if(pin_fb_init(&ui,640,360)<0)return;
    while(!pin_quit_requested()){
        pin_input_update();if(pin_key_pressed(PIN_KEY_ESCAPE)||pin_pad_pressed(0,PIN_PAD_B))break;
        pin_fb_clear(&ui,0xff171421);pin_fb_text(&ui,32,42,3,0xfff4f2fa,"Sega Engine");
        pin_fb_text(&ui,32,132,1,0xffded9ea,text);pin_fb_text(&ui,32,180,1,0xffaaa5bb,"Start a cartridge game from the dashboard.");
        pin_fb_text(&ui,32,300,1,0xffaaa5bb,"B / Escape: close");pin_fb_present(&ui);
    }pin_fb_free(&ui);
}
int pin_main(int argc,char **argv){
    (void)argc;(void)argv;pin_log("Sega: entry");
    if(!pin_engine_launch()||!pin_engine_content(0)){notice("Play your homebrew cartridges on Pinstant.");return 0;}
    const char *path=pin_engine_content(0);struct pin_stat st;
    if(pin_abi()->fs_stat(PIN_ROOT_GAME,path,&st)<0||st.size>8u*1024*1024+512){notice("Cartridge missing or exceeds 8 MiB.");return 1;}
    size_t n=0;void *rom=pin_game_load(path,&n);int loaded=em_open(&emu,rom,n,EM_SYSTEM);free(rom);
    if(!loaded){notice("Unsupported or damaged cartridge.");return 1;}
    if(pin_fb_init(&fb,EM_WIDTH,EM_HEIGHT)<0){em_close(&emu);return 1;}pin_screen_size(&screen_w,&screen_h);
    void *save=pin_save_load("battery.srm",&n);
    size_t ram_size=0;void *ram=em_sram(&emu,&ram_size);
    if(save&&ram&&n==ram_size)memcpy(ram,save,n);free(save);
    battery_hash=em_hash(ram,ram_size);
    pin_input_event_hook=lifecycle;audio_start();int overlay=pin_overlay_set("Sega",items,sizeof items/sizeof items[0]);slot_labels();
    pin_log("Sega: system %d, %s timing, audio %d, overlay %d",EM_SYSTEM,emu.pal?"PAL":"NTSC",audio_opened,overlay);
    uint64_t next=pin_time_us(),battery_at=next;unsigned remainder=0,measured_frames=0;uint64_t measured_start=next,core_total=0,core_max=0;
    while(!pin_quit_requested()){
        pin_input_update();if(pin_save_requested())battery_save();if(pin_quit_requested())break;
        if(pin_key_pressed(PIN_KEY_ESCAPE)){pin_request_quit();continue;}
        if(pin_key_pressed(PIN_KEY_F5))state_save(0);if(pin_key_pressed(PIN_KEY_F8))state_load(0);
        if(pin_key_pressed(PIN_KEY_F6)){em_reset(&emu);audio_start();clock_reset=1;}
        struct pin_event e;while(pin_overlay_next(&e)){
            if(e.code==2){em_reset(&emu);audio_stop();if(!pin_paused())audio_start();clock_reset=1;}
            if(e.code==1&&e.value>=0&&e.value<4){
                if(e.value2==PIN_OVSLOT_SAVE)state_save(e.value);if(e.value2==PIN_OVSLOT_LOAD)state_load(e.value);
                if(e.value2==PIN_OVSLOT_DELETE){pin_state_delete(e.value);slot_labels();}
            }
        }
        uint64_t now=pin_time_us();if(pin_paused()){clock_reset=1;upload_video();present();continue;}
        if(clock_reset||now>next+100000){next=now;remainder=0;clock_reset=0;}
        if(now>=next){
            controls();uint64_t core_start=pin_time_us();em_frame(&emu);
            uint64_t core_us=pin_time_us()-core_start;core_total+=core_us;if(core_us>core_max)core_max=core_us;
            queue_audio();
            if(++measured_frames==120){
                uint64_t wall=pin_time_us()-measured_start;
                pin_log("Sega: rate %u/100 fps, core avg %u us max %u us",wall?(unsigned)(12000000000ull/wall):0,(unsigned)(core_total/120),(unsigned)core_max);
                measured_frames=0;core_total=core_max=0;measured_start=pin_time_us();
            }
            if(emu.pal)next+=20000;
            else{next+=16666;remainder+=2;if(remainder>=3){next++;remainder-=3;}}
        }
        feed_audio();upload_video();
        if(now-battery_at>2000000){battery_save();battery_at=now;}present();
    }
    battery_save();audio_stop();pin_overlay_clear();pin_input_event_hook=NULL;
    pin_log("Sega: %llu video frames, %llu PCM frames, %llu dropped PCM",(unsigned long long)emu.frames,(unsigned long long)emu.pcm_frames,(unsigned long long)audio_dropped);
    em_close(&emu);pin_fb_free(&fb);return 0;
}
