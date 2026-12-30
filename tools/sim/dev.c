#include "stub.h"
#include "qmk_midi.h"
#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
MidiDevice midi_device; led_config_t g_led_config;
uint32_t now=1000; uint32_t timer_read32(void){return now;} uint32_t timer_elapsed32(uint32_t t){return now-t;}
uint16_t timer_read(void){return now;} uint16_t timer_elapsed(uint16_t t){return (uint16_t)now-t;}
int usb_device_state_get_configure_state(void){return 3;}
uint8_t ee[2048]; bool ee_valid=false;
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
static void release(int key){keyrecord_t r={{false}};process_record_user(KX_K0+key,&r);}
static void push(int n){keyrecord_t r={{true}};process_record_user(KX_PUSH0+n,&r);}
static void unpush(int n){keyrecord_t r={{false}};process_record_user(KX_PUSH0+n,&r);}
static void dump(const char*t){printf("%s:",t);for(int i=0;i<outn;i++)printf(" %02X",out[i]);printf("\n");}

int main(){
  setvbuf(stdout,0,_IONBF,0);
  midi_device_init(&midi_device); midi_device_set_send_func(&midi_device,sendf);
  for(int r=0;r<4;r++)for(int c=0;c<4;c++)g_led_config.matrix_co[r][c]=r*4+c;
  keyboard_post_init_user();
  char line[2048];
  while(fgets(line,sizeof line,stdin)){
    outn=0; char*p=line+2;
    if(line[0]=='S'){uint8_t b[700];int n=0;unsigned v;int k;while(sscanf(p,"%x%n",&v,&k)==1){b[n++]=v;p+=k;} for(int i=0;i<n;i+=3){int c=n-i<3?n-i:3;feed(b+i,c);} }
    else if(line[0]=='K'){press(atoi(p));}
    else if(line[0]=='U'){release(atoi(p));}
    else if(line[0]=='P'){push(atoi(p));}
    else if(line[0]=='Q'){unpush(atoi(p));} /* knob click released */
    else if(line[0]=='E'){int i,c;sscanf(p,"%d %d",&i,&c);encoder_update_user(i,c);}
    else if(line[0]=='R'){keyboard_post_init_user();}
    else if(line[0]=='T'){int ms=atoi(p);for(int t=0;t<ms;t++){now++;housekeeping_task_user();}} /* time passes */
    else if(line[0]=='L'){rgb_matrix_indicators_user();printf("L");for(int i=0;i<16;i++)printf(" %d,%d,%d",ledc[i][0],ledc[i][1],ledc[i][2]);printf("\n");continue;}
    printf("O");for(int i=0;i<outn;i++)printf(" %02X",out[i]);printf("\n");
  }
}
