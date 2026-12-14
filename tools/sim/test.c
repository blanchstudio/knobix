#include "stub.h"
#include "qmk_midi.h"
#include <stdio.h>
#include <assert.h>
MidiDevice midi_device; led_config_t g_led_config;
uint32_t now=1000; uint32_t timer_read32(void){return now;} uint32_t timer_elapsed32(uint32_t t){return now-t;}
uint16_t timer_read(void){return now;} uint16_t timer_elapsed(uint16_t t){return (uint16_t)now-t;}
int usb_device_state_get_configure_state(void){return 3;}
uint8_t ee[400]; bool ee_valid=false;
bool eeconfig_is_user_datablock_valid(void){return ee_valid;}
uint32_t eeconfig_read_user_datablock(void*d,uint32_t o,uint32_t l){memcpy(d,ee+o,l);return l;}
uint32_t eeconfig_update_user_datablock(const void*d,uint32_t o,uint32_t l){memcpy(ee+o,d,l);ee_valid=true;return l;}
uint8_t ledc[16][3]; void rgb_matrix_set_color(int i,uint8_t r,uint8_t g,uint8_t b){ledc[i][0]=r;ledc[i][1]=g;ledc[i][2]=b;}
/* capture output */
uint8_t out[4096]; int outn=0;
static void sendf(MidiDevice*d,uint16_t cnt,uint8_t a,uint8_t b,uint8_t c){uint8_t x[3]={a,b,c};for(int i=0;i<cnt;i++)out[outn++]=x[i];}
#include "keymap.c"
static void feed(const uint8_t*b,int n){ /* like USB: packets of up to 3 */ midi_device_input(&midi_device,n,(uint8_t*)b); midi_device_process(&midi_device);}
static void sx(uint8_t cmd,const uint8_t*p,int n){uint8_t b[64];int k=0;b[k++]=0xF0;b[k++]=0x7D;b[k++]=0x4B;b[k++]=0x58;b[k++]=cmd;for(int i=0;i<n;i++)b[k++]=p[i];b[k++]=0xF7;outn=0;feed(b,k);}
static void press(int key){keyrecord_t r={{true}};process_record_user(KX_K0+key,&r);}
static void push(int n){keyrecord_t r={{true}};process_record_user(KX_PUSH0+n,&r);}
static void dump(const char*t){printf("%s:",t);for(int i=0;i<outn;i++)printf(" %02X",out[i]);printf("\n");}
int main(){
  midi_device_init(&midi_device); midi_device_set_send_func(&midi_device,sendf);
  for(int r=0;r<4;r++)for(int c=0;c<4;c++)g_led_config.matrix_co[r][c]=r*4+c;
  keyboard_post_init_user();
  sx(0x01,0,0); dump("hello");
  uint8_t rd[3]={0,0,16}; sx(0x02,rd,3); dump("read0");
  /* write whole config back with a change: page_count 3, key 8 (page1 key1) -> FX */
  knobix_cfg_t c=cfg; c.page_count=3; c.key[8].flags=F_FX|F_GROUP; c.key[8].knob[0]=40;c.key[8].knob[1]=41;c.key[8].knob[2]=42;
  for(int off=0;off<(int)sizeof(knobix_cfg_t);off+=32){int len=(int)sizeof(knobix_cfg_t)-off<32?(int)sizeof(knobix_cfg_t)-off:32;uint8_t p[40];p[0]=off&0x7F;p[1]=off>>7;p[2]=len;memcpy(p+3,(uint8_t*)&c+off,len);sx(0x03,p,3+len);assert(out[outn-2]==0);}
  sx(0x04,0,0); dump("apply"); assert(cfg.page_count==3 && is_fx(8));
  sx(0x05,0,0); dump("save"); assert(ee_valid && ee[3]==3);
  outn=0; press(4); dump("press p1k1 (fx)"); assert(selected==8);
  outn=0; encoder_update_user(0,true); dump("turn left knob");
  outn=0; push(2); dump("group on"); assert(group_active);
  outn=0; encoder_update_user(2,false); dump("turn big (group)");
  outn=0; push(1);push(1);push(1); printf("page after 3 next: %d\n",page); assert(page==0);
  outn=0; press(13); dump("mute bottom 2");
  rgb_matrix_indicators_user(); printf("led0 %d,%d,%d led4 %d,%d,%d led13 %d,%d,%d\n",ledc[0][0],ledc[0][1],ledc[0][2],ledc[4][0],ledc[4][1],ledc[4][2],ledc[13][0],ledc[13][1],ledc[13][2]);
  /* invalid apply */
  uint8_t bad[4]={3,0,1,9}; sx(0x03,bad,4); sx(0x04,0,0); dump("bad apply (page_count 9)"); assert(cfg.page_count==3);
  /* reboot reads eeprom */
  memset(&cfg,0,sizeof cfg); keyboard_post_init_user(); assert(cfg.page_count==3 && is_fx(8));
  sx(0x01,0,0); dump("hello after reboot"); uint8_t rd2[3]={0,0,16}; sx(0x02,rd2,3); dump("read after reboot");
  /* v1.4: page key "on" colour of its own (knob[0]), OWN_NONE = the shared active colour */
  press(5); rgb_matrix_indicators_user(); printf("p1k2 on, shared active: %d,%d,%d\n",ledc[5][0],ledc[5][1],ledc[5][2]); assert(ledc[5][0]==160&&ledc[5][1]==56);
  { uint8_t w[4]={(16+9*6+2)&0x7F,(16+9*6+2)>>7,1,4}; sx(0x03,w,4); sx(0x04,0,0); assert(out[outn-2]==0); }
  rgb_matrix_indicators_user(); printf("p1k2 on, own active cyan: %d,%d,%d\n",ledc[5][0],ledc[5][1],ledc[5][2]); assert(ledc[5][0]==0&&ledc[5][2]==160);
  { uint8_t w[4]={(16+10*6+2)&0x7F,(16+10*6+2)>>7,1,10}; sx(0x03,w,4); sx(0x04,0,0); dump("bad own active colour"); assert(out[outn-2]==1); }
  /* v1.3 settings (layout 2, knob[0] of mute keys = 0) keep the shared active colour */
  sx(0x05,0,0); ee[1]=2; ee[16+9*6+2]=0; memset(&cfg,0,sizeof cfg); keyboard_post_init_user(); printf("migrated 2->3 layout=%d k9 on=%d pc=%d\n",cfg.layout,cfg.key[9].knob[0],cfg.page_count); assert(cfg.layout==3&&cfg.key[9].knob[0]==OWN_NONE&&cfg.key[8].knob[0]==40&&cfg.page_count==3);
  ee[1]=1; memset(ee+304,0xFF,16); memset(&cfg,0,sizeof cfg); keyboard_post_init_user(); printf("migrated layout=%d name=%.16s pc=%d\n",cfg.layout,cfg.name,cfg.page_count); assert(cfg.layout==3&&cfg.page_count==3);
  printf("ALL OK\n");
}
