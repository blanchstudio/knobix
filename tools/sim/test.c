#include "stub.h"
#include "qmk_midi.h"
#include <stdio.h>
#include <assert.h>
MidiDevice midi_device; led_config_t g_led_config;
uint32_t now=1000; uint32_t timer_read32(void){return now;} uint32_t timer_elapsed32(uint32_t t){return now-t;}
uint16_t timer_read(void){return now;} uint16_t timer_elapsed(uint16_t t){return (uint16_t)now-t;}
int usb_device_state_get_configure_state(void){return 3;}
uint8_t ee[600]; bool ee_valid=false;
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
  knobix_cfg_t c=cfg; c.page_count=3; c.key[4].flags=F_FX|F_GROUP; c.key[4].knob[0]=40;c.key[4].knob[1]=41;c.key[4].knob[2]=42;
  for(int off=0;off<(int)sizeof(knobix_cfg_t);off+=32){int len=(int)sizeof(knobix_cfg_t)-off<32?(int)sizeof(knobix_cfg_t)-off:32;uint8_t p[40];p[0]=off&0x7F;p[1]=off>>7;p[2]=len;memcpy(p+3,(uint8_t*)&c+off,len);sx(0x03,p,3+len);assert(out[outn-2]==0);}
  sx(0x04,0,0); dump("apply"); assert(cfg.page_count==3 && is_fx(4));
  sx(0x05,0,0); dump("save"); assert(ee_valid && ee[3]==3);
  outn=0; press(4); dump("press p1k1 (fx)"); assert(selected==4);
  outn=0; encoder_update_user(0,true); dump("turn left knob");
  outn=0; push(2); dump("group on"); assert(group_active);
  outn=0; encoder_update_user(2,false); dump("turn big (group)");
  outn=0; push(1);push(1);push(1); printf("page after 3 next: %d\n",page); assert(page==0);
  outn=0; press(13); dump("mute bottom 2");
  rgb_matrix_indicators_user(); printf("led0 %d,%d,%d led4 %d,%d,%d led13 %d,%d,%d\n",ledc[0][0],ledc[0][1],ledc[0][2],ledc[4][0],ledc[4][1],ledc[4][2],ledc[13][0],ledc[13][1],ledc[13][2]);
  /* invalid apply */
  uint8_t bad[4]={3,0,1,9}; sx(0x03,bad,4); sx(0x04,0,0); dump("bad apply (page_count 9)"); assert(cfg.page_count==3);
  /* reboot reads eeprom */
  memset(&cfg,0,sizeof cfg); keyboard_post_init_user(); assert(cfg.page_count==3 && is_fx(4));
  sx(0x01,0,0); dump("hello after reboot"); uint8_t rd2[3]={0,0,16}; sx(0x02,rd2,3); dump("read after reboot");
  /* v1.4: page key "on" colour of its own (knob[0]), OWN_NONE = the shared active colour */
  press(5); rgb_matrix_indicators_user(); printf("p1k2 on, shared active: %d,%d,%d\n",ledc[5][0],ledc[5][1],ledc[5][2]); assert(ledc[5][0]==160&&ledc[5][1]==56);
  { int o=20+5*6+2; uint8_t w[4]={o&0x7F,o>>7,1,4}; sx(0x03,w,4); sx(0x04,0,0); assert(out[outn-2]==0); }
  rgb_matrix_indicators_user(); printf("p1k2 on, own active cyan: %d,%d,%d\n",ledc[5][0],ledc[5][1],ledc[5][2]); assert(ledc[5][0]==0&&ledc[5][2]==160);
  { int o=20+6*6+2; uint8_t w[4]={o&0x7F,o>>7,1,10}; sx(0x03,w,4); sx(0x04,0,0); dump("bad own active colour"); assert(out[outn-2]==1); }
  /* v1.4: bottom row belongs to the page; same CC on every page = same toggle state */
  assert(slot_for_key(13)==13); outn=0; push(1); assert(page==1); assert(slot_for_key(13)==4+12+9);
  rgb_matrix_indicators_user(); printf("page 2 bottom key 2 (CC %d, on from page 1): %d,%d,%d\n",cfg.key[4+12+9].cc,ledc[13][0],ledc[13][1],ledc[13][2]); assert(on[4+12+9]&&cfg.key[4+12+9].cc==29);
  outn=0; press(13); dump("page 2: CC 29 off"); assert(!on[13]&&!on[4+12+9]&&out[2]==0);
  outn=0; push(0); assert(page==0);
  /* hello reports 416 bytes, layout 4 */
  sx(0x01,0,0); dump("hello v1.4"); assert(out[7]==5&&(out[8]|(out[9]<<7))==420);
  /* v1.3 settings (layout 2, 320 bytes): bottom row copied to every page with its Playing/Muted colours */
  { static uint8_t o[320]; memset(o,0,320); o[0]=0x4B;o[1]=2;o[3]=2;o[4]=8;o[5]=6;o[9]=1;o[10]=8;o[11]=1;o[12]=1;o[13]=2;o[14]=3;
    for(int i=0;i<48;i++){o[16+i*6+5]=127;o[16+i*6+1]=i<4?102+i:i<8?28+i-4:50+i;}
    o[16]=1; memcpy(o+304,"Old rig",7);
    memset(ee,0,sizeof ee); memcpy(ee,o,320); ee_valid=true; memset(&cfg,0,sizeof cfg); keyboard_post_init_user();
    printf("migrated 2->5 layout=%d name=%.16s pc=%d p2 bottom cc=%d own=%d on=%d p1k1 cc=%d on=%d\n",cfg.layout,cfg.name,cfg.page_count,cfg.key[4+12+8].cc,cfg.key[4+12+8].own,cfg.key[4+12+8].knob[0],cfg.key[4].cc,cfg.key[4].knob[0]);
    assert(cfg.layout==5&&cfg.page_on[1]==1&&!strcmp(cfg.name,"Old rig")&&cfg.page_count==2&&is_fx(0)&&cfg.key[4+12+8].cc==28&&cfg.key[4+12+8].own==8&&cfg.key[4+12+8].knob[0]==1&&cfg.key[4].cc==58&&cfg.key[4].knob[0]==127&&cfg.key[4+12].cc==66); }
  { static uint8_t o[320]; memset(o,0,320); o[0]=0x4B;o[1]=1;o[3]=1;o[10]=8;o[11]=1;for(int i=0;i<48;i++)o[16+i*6+5]=127;
    memset(ee,0,sizeof ee); memcpy(ee,o,320); memset(&cfg,0,sizeof cfg); keyboard_post_init_user(); printf("migrated 1->5 layout=%d name=%.16s\n",cfg.layout,cfg.name); assert(cfg.layout==5&&!strcmp(cfg.name,"Knobix")); }
  /* layout 4 (v1.4 tests, 416 bytes) */
  { static uint8_t o[416]; memset(o,0,416); o[0]=0x4B;o[1]=4;o[3]=3;o[9]=4;o[10]=8;o[11]=1;o[12]=1;o[13]=2;o[14]=3;for(int i=0;i<64;i++){o[16+i*6+5]=127;o[16+i*6+2]=127;o[16+i*6+1]=i;} memcpy(o+400,"Test rig",8);
    memset(ee,0,sizeof ee); memcpy(ee,o,416); memset(&cfg,0,sizeof cfg); keyboard_post_init_user(); printf("migrated 4->5 layout=%d name=%.16s pc=%d page_on=%d key30 cc=%d\n",cfg.layout,cfg.name,cfg.page_count,cfg.page_on[2],cfg.key[30].cc); assert(cfg.layout==5&&!strcmp(cfg.name,"Test rig")&&cfg.page_count==3&&cfg.page_on[2]==4&&cfg.key[30].cc==30); }
  printf("ALL OK\n");
}
