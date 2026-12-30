#include "stub.h"
#include "qmk_midi.h"
#include <stdio.h>
#include <assert.h>
MidiDevice midi_device; led_config_t g_led_config;
uint32_t now=1000; uint32_t timer_read32(void){return now;} uint32_t timer_elapsed32(uint32_t t){return now-t;}
uint16_t timer_read(void){return now;} uint16_t timer_elapsed(uint16_t t){return (uint16_t)now-t;}
int usb_device_state_get_configure_state(void){return 3;}
uint8_t ee[2048]; bool ee_valid=false;
bool eeconfig_is_user_datablock_valid(void){return ee_valid;}
uint32_t eeconfig_read_user_datablock(void*d,uint32_t o,uint32_t l){memcpy(d,ee+o,l);return l;}
uint32_t eeconfig_update_user_datablock(const void*d,uint32_t o,uint32_t l){assert(l<=32&&o+l<=2000); /* larger blocks overflow the stack of the keyboard */ memcpy(ee+o,d,l);ee_valid=true;return l;}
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
static void dump(const char*t){printf("%s:",t);for(int i=0;i<outn;i++)printf(" %02X",out[i]);printf("\n");}

/* ---------- v1.5 sequencer ---------- */
static void write_cfg(const knobix_cfg_t*c){
  for(int off=0;off<(int)sizeof(knobix_cfg_t);off+=32){int len=(int)sizeof(knobix_cfg_t)-off<32?(int)sizeof(knobix_cfg_t)-off:32;uint8_t p[40];p[0]=off&0x7F;p[1]=off>>7;p[2]=len;memcpy(p+3,(const uint8_t*)c+off,len);sx(0x03,p,3+len);assert(out[outn-2]==0);}
  sx(0x04,0,0); assert(out[outn-2]==0);
}
static void rt(uint8_t b){feed(&b,1);}
/* n MIDI clocks, 20 ms apart (125 BPM), housekeeping every ms like the real main loop */
static int clocknum=-1;
static void clocks(int n){for(int i=0;i<n;i++){for(int t=0;t<20;t++){now++;housekeeping_task_user();}rt(0xF8);clocknum++;}}
/* sequence records in the pool (format: see keymap.c) */
static int pool_end=0;
static uint8_t *rec_new(knobix_cfg_t*c,const char*name,uint8_t flags,uint8_t msb,uint8_t lsb,uint8_t pc,uint8_t len,uint8_t bars,uint8_t swing,uint8_t gate){
  uint8_t*r=c->seq_pool+pool_end; int size=SEQ_HEAD+bars*2+bars*len*3; memset(r,0,size+2);
  r[0]=size&127; r[1]=size>>7; strncpy((char*)r+2,name,SEQ_NAME_LEN); r[14]=flags; r[15]=msb; r[16]=lsb; r[17]=pc;
  r[18]=len; r[19]=bars; r[20]=swing; r[21]=gate; r[22]=0; r[23]=120; r[24]=0;
  for(int i=0;i<bars;i++){r[SEQ_HEAD+i*2]=0;r[SEQ_HEAD+i*2+1]=0|(2<<3);}
  pool_end+=size; return r;
}
static void rec_bar(uint8_t*r,int b,int root,int scale,int oct){r[SEQ_HEAD+b*2]=root;r[SEQ_HEAD+b*2+1]=scale|(oct<<3);}
static uint8_t *rec_step(uint8_t*r,int i){return r+SEQ_HEAD+r[19]*2+i*3;}
static void rec_set(uint8_t*r,int i,uint16_t mask,uint8_t f){uint8_t*st=rec_step(r,i);st[0]=mask&127;st[1]=mask>>7;st[2]=f;}
#define DEG(d) (1u<<(d))
#define PR25 (3<<STF_PROBA_SHIFT)
/* sample: F minor, octave 1 (rows 29 31 32 34 36 37 39 41): 29 slide, 17, -, 34, 41, -, -, 34, -, -, -, -, 29, 46 (25 %), 24 accent, - */
static uint8_t *load_sample(knobix_cfg_t*c){
  pool_end=0; memset(c->seq_pool,0,sizeof c->seq_pool);
  uint8_t*r=rec_new(c,"Did it Good",SQF_PC|SQF_MSB|SQF_LSB,0,0,24,16,1,50,50); rec_bar(r,0,5,0,1);
  rec_set(r,0,DEG(0),STF_SLIDE); rec_set(r,1,DEG(0),STF_OCT_DOWN); rec_set(r,3,DEG(3),0); rec_set(r,4,DEG(7),0); rec_set(r,7,DEG(3),0);
  rec_set(r,12,DEG(0),0); rec_set(r,13,DEG(3),STF_OCT_UP|PR25); rec_set(r,14,DEG(4),STF_OCT_DOWN|STF_ACCENT);
  return r;
}
static void write_raw(const knobix_cfg_t*b){for(int off=0;off<(int)sizeof *b;off+=32){int len=(int)sizeof *b-off<32?(int)sizeof *b-off:32;uint8_t p[40];p[0]=off&0x7F;p[1]=off>>7;p[2]=len;memcpy(p+3,(const uint8_t*)b+off,len);sx(0x03,p,3+len);} sx(0x04,0,0);}
static int find3(uint8_t a,uint8_t b,uint8_t c){for(int i=0;i+2<outn;i++)if(out[i]==a&&out[i+1]==b&&out[i+2]==c)return i;return -1;}

/* sequence with 4-byte steps (conditions) */
static uint8_t *rec4_new(knobix_cfg_t*c,const char*name,uint8_t len,uint8_t bars){
  uint8_t*r=c->seq_pool+pool_end; int size=SEQ_HEAD+bars*2+bars*len*4; memset(r,0,size+2);
  r[0]=size&127; r[1]=size>>7; strncpy((char*)r+2,name,SEQ_NAME_LEN); r[14]=SQF_COND; r[18]=len; r[19]=bars; r[20]=50; r[21]=50; r[23]=120;
  for(int i=0;i<bars;i++){r[SEQ_HEAD+i*2]=0;r[SEQ_HEAD+i*2+1]=0|(2<<3);}
  pool_end+=size; return r;
}
static void rec4_set(uint8_t*r,int i,uint16_t mask,uint8_t f,uint8_t cond){uint8_t*st=r+SEQ_HEAD+r[19]*2+i*4;st[0]=mask&127;st[1]=mask>>7;st[2]=f;st[3]=cond;}
#define COND(a,b) (((a)-1)|(((b)-1)<<3))
static int count3(uint8_t a,uint8_t b){int n=0;for(int i=0;i+2<outn;i++)if(out[i]==a&&out[i+1]==b)n++;return n;}
static void seq_key(knobix_cfg_t*d,int k,int q,int ch,int launch){d->key[k].flags=F_SEQ;d->key[k].cc=q;d->key[k].knob[0]=ch;d->key[k].knob[1]=launch;d->key[k].knob[2]=0;d->key[k].own=3;}
static void restart(void){rt(0xFC);clocknum=-1;outn=0;rt(0xFA);}
static void test_v15_launch(void){
  knobix_cfg_t d; knobix_defaults(&d); pool_end=0; memset(d.seq_pool,0,sizeof d.seq_pool);
  /* seq 0: 1 bar x 4 steps, note 36, velocities soft, medium, normal, accent */
  uint8_t*v=rec_new(&d,"Vel",0,0,0,0,4,1,50,50);
  rec_set(v,0,DEG(0),STF_VEL_LOW); rec_set(v,1,DEG(0),STF_VEL_LOW|STF_ACCENT); rec_set(v,2,DEG(0),0); rec_set(v,3,DEG(0),STF_ACCENT);
  /* seq 1: conditions, 1 bar x 2 steps: step 0 on pass 1 of 2 (note 36), step 1 on pass 2 of 2 (note 38), 4-byte steps */
  uint8_t*q=rec4_new(&d,"Cond",2,1); rec4_set(q,0,DEG(0),0,COND(1,2)); rec4_set(q,1,DEG(1),0,COND(2,2));
  seq_key(&d,0,0,0,0); seq_key(&d,1,1,1,0);
  seq_key(&d,2,0,2,LCH_BEAT); seq_key(&d,3,0,3,LCH_NOW|LCH_ONCE|LCH_STOP_NOW);
  write_cfg(&d); assert(seq_total==2);
  /* invalid condition (A > B) is refused */
  { knobix_cfg_t b=d; uint8_t*bq=b.seq_pool+(q-d.seq_pool); bq[SEQ_HEAD+2+3]=COND(3,2); write_raw(&b); assert(out[outn-2]==1); write_cfg(&d); }
  /* velocity levels */
  rt(0xFC); press(0); restart(); clocks(24); dump("velocities 40 64 88 124");
  assert(find3(0x90,36,40)>=0&&find3(0x90,36,64)>=0&&find3(0x90,36,88)>=0&&find3(0x90,36,124)>=0);
  press(0); while(clocknum<96) clocks(1); assert(sq_state[0]==SQ_IDLE);
  /* conditions: 4 passes of 12 clocks -> 36, 38, 36, 38 */
  press(1); while(clocknum<191) clocks(1); outn=0; while(clocknum<239) clocks(1); dump("conditions 1:2 / 2:2");
  assert(count3(0x91,36)==2&&count3(0x91,38)==2); { int a=find3(0x91,36,88),b=find3(0x91,38,88); assert(a>=0&&b>a); }
  press(1); while(clocknum<288) clocks(1); assert(sq_state[1]==SQ_IDLE);
  /* next beat: tap at clock 300, starts at clock 312 (not the bar at 384) */
  while(clocknum<300) clocks(1); outn=0; press(2); assert(sq_state[2]==SQ_WAIT);
  while(clocknum<311) clocks(1); assert(count3(0x92,36)==0); clocks(1); dump("next beat start"); assert(find3(0x92,36,40)>=0&&sq_state[2]==SQ_PLAY);
  press(2); assert(sq_state[2]==SQ_STOP_AT_BAR); while(clocknum<384) clocks(1); assert(sq_state[2]==SQ_IDLE);
  /* now + once: tap at clock 400 plays at once, one pass (4 notes), then idle */
  while(clocknum<400) clocks(1); outn=0; press(3); dump("now: tap"); assert(find3(0x93,36,40)>=0);
  while(clocknum<460) clocks(1); dump("once"); assert(count3(0x93,36)==4&&sq_state[3]==SQ_IDLE&&sq_count[3]==0);
  rgb_matrix_indicators_user();
  /* stop now: second tap ends the notes at once */
  outn=0; press(3); clocks(1); assert(sq_state[3]==SQ_PLAY&&sq_count[3]==1); outn=0; press(3); dump("stop now"); assert(sq_state[3]==SQ_IDLE&&find3(0x83,36,0)>=0);
  /* without clock, "now" waits for Start */
  rt(0xFC); press(3); assert(sq_state[3]==SQ_WAIT); outn=0; clocknum=-1; rt(0xFA); clocks(1); assert(find3(0x93,36,40)>=0); press(3);
  /* unknown launch value = defaults */
  d.key[0].knob[1]=99; write_cfg(&d); assert(launch_of(0)==0);
  rt(0xFC);
  printf("V1.5 LAUNCH OK\n");
}
/* ---------- v1.5 FX in Hold mode ---------- */
static void ms(int n){for(int t=0;t<n;t++){now++;housekeeping_task_user();}}
static char led(int i){rgb_matrix_indicators_user();uint8_t*c=ledc[i];return c[0]&&!c[1]&&!c[2]?'R':!c[0]&&c[1]&&!c[2]?'G':!c[0]&&!c[1]&&c[2]?'B':'?';}
static int cc3(uint8_t cc,uint8_t v){return outn==3&&out[0]==0xB0&&out[1]==cc&&out[2]==v;}
static void test_hold(void){
  knobix_cfg_t c; knobix_defaults(&c); write_cfg(&c); group_active=false; selected=NO_SEL; memset(on,0,sizeof on); page=0; /* left by the tests above */ ms(2000);
  c.key[0].flags|=F_HOLD; c.key[4].flags=F_FX|F_HOLD; c.key[4].cc=50; c.key[4].knob[0]=51; write_cfg(&c);
  sx(0x01,0,0); assert(out[10]==FEATURES&&out[11]==0xF7);
  /* Hold without FX, or on a Sequencer key, is refused */
  { knobix_cfg_t b=c; b.key[5].flags=F_HOLD; write_raw(&b); assert(out[outn-2]==1); b=c; b.key[5].flags=F_SEQ|F_HOLD; b.key[5].own=1; b.key[5].knob[0]=0; write_raw(&b); assert(out[outn-2]==1); write_cfg(&c); }
  assert(led(0)=='R');
  /* quick tap: ON at once, OFF on release, then blue: knobs edit it while it is OFF */
  outn=0; press(0); assert(cc3(102,127)&&led(0)=='G'); outn=0; ms(30); release(0); assert(cc3(102,0)); outn=0; ms(1000); assert(outn==0&&led(0)=='B'&&!on[0]);
  encoder_update_user(0,true); assert(cc3(106,65));
  /* double tap: ON and OFF twice, still selected */
  outn=0; press(0); ms(50); release(0); ms(50); press(0); ms(50); release(0); ms(300); assert(outn==12&&led(0)=='B'&&!on[0]);
  /* hold: ON until release, knobs still edit it, OFF on release, then blue */
  outn=0; press(0); assert(cc3(102,127)&&led(0)=='G'); outn=0; encoder_update_user(1,false); assert(cc3(107,63));
  outn=0; ms(40000); assert(outn==0&&led(0)=='G'); release(0); assert(cc3(102,0)&&led(0)=='B');
  /* 30 s after the last use: red, knobs do nothing. A knob turn restarts the 30 s, also at the end of its range */
  outn=0; ms(29000); assert(led(0)=='B'); encoder_update_user(0,true); outn=0; ms(29000); assert(led(0)=='B'); enc_value[0][2]=127; encoder_update_user(2,false); assert(outn==0); ms(29000); assert(led(0)=='B'); ms(1100); assert(led(0)=='R'&&outn==0);
  encoder_update_user(0,true); assert(outn==0);
  /* hold straight from red */
  press(0); ms(300); assert(cc3(102,127)&&led(0)=='G'); outn=0; release(0); assert(cc3(102,0)&&led(0)=='B');
  /* with an On/Off FX: it stays ON (green) while the Hold FX is edited; its own rules do not change */
  outn=0; press(1); release(1); assert(cc3(103,127)&&led(1)=='B'&&led(0)=='R'); outn=0; press(0); ms(20); release(0); ms(400); assert(outn==6&&led(1)=='G'&&led(0)=='B');
  outn=0; ms(30000); assert(led(0)=='R'&&led(1)=='G'&&on[1]&&outn==0);
  press(1); release(1); ms(400); assert(led(1)=='B'); ms(40000); assert(led(1)=='B'); /* no timeout in On/Off mode */
  press(1); release(1); ms(50); press(1); release(1); assert(cc3(103,0)&&led(1)=='R');
  /* two Hold keys together; page changed while a page key is held: its release still turns it off */
  outn=0; press(0); press(4); ms(250); assert(on[0]&&on[4]&&led(0)=='G'&&led(4)=='G'); push(1); assert(page==1); outn=0; release(4); assert(cc3(50,0)&&!on[4]&&on[0]); outn=0; release(0); assert(cc3(102,0)); push(0); assert(page==0);
  /* FX group: turns the Hold FX on and off with the others; holding it meanwhile changes nothing */
  outn=0; push(2); assert(on[0]&&on[1]&&on[2]&&!on[4]&&outn==9); outn=0; press(0); ms(300); release(0); ms(10); assert(outn==0&&on[0]); push(2); assert(!on[0]&&!on[1]&&!on[2]&&outn==9);
  /* group switched off while the key is held: stays ON until release */
  push(2); press(0); ms(300); outn=0; push(2); assert(outn==6&&on[0]); outn=0; release(0); assert(cc3(102,0));
  /* group ended by a double tap on another FX of it: the Hold FX goes off, the On/Off ones stay on */
  push(2); press(1); release(1); ms(50); press(1); release(1); ms(1); assert(!group_active&&!on[0]&&!on[1]&&on[2]); press(2);release(2);ms(400);press(2);release(2);ms(50);press(2);release(2); assert(!on[2]);
  /* settings changed while held: OFF is sent, the later release does nothing */
  press(0); ms(300); assert(on[0]); knobix_cfg_t d=c; d.key[0].flags&=~F_HOLD; write_cfg(&d); assert(!on[0]&&find3(0xB0,102,0)>=0); outn=0; release(0); ms(300); assert(outn==0&&led(0)=='R');
  write_cfg(&c); press(0); ms(300); d=c; d.key[0].cc=60; write_cfg(&d); assert(find3(0xB0,102,0)>=0); outn=0; ms(1); assert(cc3(60,127)); outn=0; release(0); assert(cc3(60,0));
  /* kept after a power cycle */
  write_cfg(&c); sx(0x05,0,0); memset(&cfg,0,sizeof cfg); keyboard_post_init_user(); assert(is_hold(0)&&is_hold(4)&&!is_hold(1));
  selected=NO_SEL; printf("FX HOLD OK\n");
}
static void test_sequencer(void){
  knobix_defaults(&cfg); staging=cfg; seq_reindex(); for(int s=0;s<NUM_SLOTS;s++){sq_state[s]=SQ_IDLE;sq_count[s]=0;}
  knobix_cfg_t c=cfg;
  uint8_t*r=load_sample(&c); int roff=r-c.seq_pool;
  c.key[1].flags=F_SEQ; c.key[1].cc=0; c.key[1].knob[0]=2; c.key[1].knob[1]=0; c.key[1].knob[2]=0; c.key[1].own=4; /* top row key 2, channel 3, cyan */
  write_cfg(&c); assert(is_seq(1)&&seq_total==1);
  /* invalid: channel 16 */
  { int off=16+1*6+2; uint8_t w[4]={off&0x7F,off>>7,1,16}; sx(0x03,w,4); sx(0x04,0,0); assert(out[outn-2]==1); }
  /* idle LED: dim cyan */
  rgb_matrix_indicators_user(); printf("seq idle led: %d,%d,%d\n",ledc[1][0],ledc[1][1],ledc[1][2]); assert(ledc[1][0]==0&&ledc[1][2]>0&&ledc[1][2]<60);
  /* press: bank select + program change on channel 3, then waiting */
  outn=0; press(1); dump("seq press (PC)"); assert(outn==8&&find3(0xB2,0,0)==0&&find3(0xB2,32,0)==3&&out[6]==0xC2&&out[7]==24&&sq_state[1]==SQ_WAIT);
  /* no clock yet: blinks red */
  { int red=0,dark=0; for(int t=0;t<1000;t+=50){now+=50;rgb_matrix_indicators_user(); if(ledc[1][0]>0)red++; else dark++;} printf("no clock blink red=%d dark=%d\n",red,dark); assert(red&&dark); }
  /* clock running while stopped: nothing plays */
  outn=0; clocks(30); assert(outn==0&&sq_state[1]==SQ_WAIT); clocknum=-1;
  /* Start: plays from the first clock (bar 1), velocity 88 */
  outn=0; rt(0xFA); clocks(1); dump("clock 0"); assert(find3(0x92,29,88)==0&&sq_state[1]==SQ_PLAY);
  /* step 1 slide: at clock 6 note 17 (octave down) starts before note 29 stops */
  outn=0; clocks(6); dump("clocks 1-6"); { int on=find3(0x92,17,88),off=find3(0x82,29,0); assert(on>=0&&off>on); }
  /* gate 50 %: note 17 off at clock 9 */
  outn=0; clocks(2); assert(find3(0x82,17,0)<0); clocks(1); dump("clock 9"); assert(find3(0x82,17,0)>=0);
  /* LED blinks cyan in time while playing */
  rgb_matrix_indicators_user(); int l1=ledc[1][2]; clocks(12); rgb_matrix_indicators_user(); printf("play blink %d -> %d (clock %d)\n",l1,ledc[1][2],clocknum); assert((l1==0)!=(ledc[1][2]==0));
  /* degree 7 = the octave row: step 4 = 41 */
  outn=0; while(clocknum<24) clocks(1); assert(find3(0x92,41,88)>=0);
  /* rest of the bar, then bar 2: accent at step 15 (clock 84), velocity 124 */
  outn=0; while(clocknum<84) clocks(1); dump("to clock 84"); assert(find3(0x92,24,124)>=0);
  outn=0; while(clocknum<96) clocks(1); dump("bar 2 starts"); assert(find3(0x92,29,88)>=0);
  /* press while playing: keeps playing to the end of the bar, then stops */
  outn=0; press(1); assert(sq_state[1]==SQ_STOP_AT_BAR&&outn==0);
  rgb_matrix_indicators_user(); printf("stopping led: %d,%d,%d\n",ledc[1][0],ledc[1][1],ledc[1][2]);
  while(clocknum<191) clocks(1); assert(sq_state[1]==SQ_STOP_AT_BAR);
  outn=0; clocks(1); dump("bar 3: stopped"); assert(sq_state[1]==SQ_IDLE&&find3(0x92,29,88)<0);
  /* press again mid-bar (clock 200): waits for bar 4 (clock 288), PC sent at press time */
  outn=0; clocks(8); press(1); assert(sq_state[1]==SQ_WAIT&&out[6]==0xC2);
  outn=0; while(clocknum<287) clocks(1); assert(find3(0x92,29,88)<0);
  rgb_matrix_indicators_user(); printf("waiting led (clock %d): %d,%d,%d\n",clocknum,ledc[1][0],ledc[1][1],ledc[1][2]);
  clocks(1); assert(find3(0x92,29,88)>=0&&sq_state[1]==SQ_PLAY);
  /* live edit while playing: keeps playing, the new notes are used */
  { knobix_cfg_t e=c; uint8_t*er=e.seq_pool+roff; rec_set(er,3,DEG(4),0); write_cfg(&e); assert(sq_state[1]==SQ_PLAY);
    outn=0; while(clocknum<288+18) clocks(1); dump("edited step 3"); assert(find3(0x92,36,88)>=0&&find3(0x92,34,88)<0); write_cfg(&c); }
  /* MIDI Stop: note off, idle */
  outn=0; rt(0xFC); dump("MIDI stop"); assert(sq_state[1]==SQ_IDLE);
  /* waiting keys start on the next Start; cancel with a second press */
  press(1); assert(sq_state[1]==SQ_WAIT); press(1); assert(sq_state[1]==SQ_IDLE);
  /* swing 75 %: step 1 at clock 6 + 3 = 9; gate 10 % = 0.6 clock, between two clocks */
  r[20]=75; r[21]=10; rec_set(r,0,DEG(0),0); write_cfg(&c);
  press(1); clocknum=-1; outn=0; rt(0xFA); clocks(1); assert(find3(0x92,29,88)>=0);
  outn=0; for(int t=0;t<12;t++){now++;housekeeping_task_user();} dump("gate 10% inside clock 0-1"); assert(find3(0x82,29,0)>=0);
  outn=0; clocks(8); assert(find3(0x92,17,88)<0); clocks(1); dump("swing: clock 9"); assert(find3(0x92,17,88)>=0);
  /* changing the key's channel while playing stops it (note off) */
  c.key[1].knob[0]=5; outn=0; write_cfg(&c); assert(sq_state[1]==SQ_IDLE);
  /* no Program Change when the sequence has none; channel 6 */
  r[14]=0; write_cfg(&c); outn=0; press(1); assert(outn==0&&sq_state[1]==SQ_WAIT);
  /* only a program and an LSB: no CC 0 */
  rt(0xFC); press(1); r[14]=SQF_PC|SQF_LSB; r[16]=1; r[17]=65; write_cfg(&c); outn=0; press(1); dump("PC with LSB only"); assert(outn==5&&find3(0xB5,32,1)==0&&out[3]==0xC5&&out[4]==65);
  r[14]=0; write_cfg(&c);
  /* song position pointer: bar 2 = 16 sixteenths; Continue; next clock is a bar start */
  rt(0xFC); press(1); press(1); { uint8_t spp[3]={0xF2,16,0}; feed(spp,3); } outn=0; rt(0xFB); clocks(1); dump("continue at bar 2"); assert(find3(0x95,29,88)>=0);
  /* probability: step 13 (25 %) plays roughly a quarter of the time */
  r[20]=50; r[21]=50; write_cfg(&c); rt(0xFC); press(1); clocknum=-1; rt(0xFA);
  { int hits=0; for(int bar=0;bar<200;bar++){ for(int k=0;k<96;k++){outn=0;clocks(1); if(k==78&&find3(0x95,46,88)>=0)hits++;} } printf("proba 25%%: %d / 200\n",hits); assert(hits>25&&hits<80); }
  /* key pointing past the last sequence: press does nothing */
  rt(0xFC); c.key[2].flags=F_SEQ; c.key[2].cc=5; c.key[2].knob[0]=0; c.key[2].knob[1]=0; c.key[2].knob[2]=0; c.key[2].own=3; write_cfg(&c);
  press(2); assert(sq_state[2]==SQ_IDLE);
  /* invalid sequences refused: swing 90, wrong size, scale 6, byte over 127 */
  { knobix_cfg_t b=c; b.seq_pool[roff+20]=90; write_raw(&b); assert(out[outn-2]==1); }
  { knobix_cfg_t b=c; b.seq_pool[roff]++; write_raw(&b); assert(out[outn-2]==1); }
  { knobix_cfg_t b=c; b.seq_pool[roff+SEQ_HEAD+1]=6; write_raw(&b); assert(out[outn-2]==1); }
  /* saved and read back after a power cycle */
  sx(0x05,0,0); memset(&cfg,0,sizeof cfg); seq_total=0; keyboard_post_init_user(); assert(is_seq(1)&&seq_total==1&&!memcmp(cfg.seq_pool+2,"Did it Good",11));
  /* second sequence: 2 bars of 4 steps, chords. Bar 1 C minor octave 3 (48 50 51 53 55 56 58 60), bar 2 G major octave 2 (43 45 47 48 50 52 54 55).
     step 0 = 48 51 55; step 1 = 53 56 60 slide -> step 2 = 50 53 56 (53, 56 held, 50 new, 60 released); step 3 rest; bar 2 step 0 = 43 47 50 */
  { knobix_cfg_t d=cfg; uint8_t*q=rec_new(&d,"Chords",SQF_CHORD,0,0,0,4,2,50,50); rec_bar(q,0,0,0,3); rec_bar(q,1,7,1,2);
    rec_set(q,0,DEG(0)|DEG(2)|DEG(4),0); rec_set(q,1,DEG(3)|DEG(5)|DEG(7),STF_SLIDE); rec_set(q,2,DEG(1)|DEG(3)|DEG(5),0); rec_set(q,4,DEG(0)|DEG(2)|DEG(4),0);
    d.key[3].flags=F_SEQ; d.key[3].cc=1; d.key[3].knob[0]=0; d.key[3].knob[1]=0; d.key[3].knob[2]=0; d.key[3].own=5;
    write_cfg(&d); assert(seq_total==2); rt(0xFC); press(3); clocknum=-1; outn=0; rt(0xFA); clocks(1); dump("chord step 0");
    assert(find3(0x90,48,88)>=0&&find3(0x90,51,88)>=0&&find3(0x90,55,88)>=0&&sq_count[3]==3);
    outn=0; clocks(6); dump("chord step 1"); assert(find3(0x80,55,0)>=0&&find3(0x90,53,88)>=0&&find3(0x90,56,88)>=0&&find3(0x90,60,88)>=0);
    outn=0; clocks(6); dump("chord slide to step 2"); { int on=find3(0x90,50,88),off=find3(0x80,60,0); assert(on>=0&&off>on&&find3(0x90,53,88)<0&&find3(0x90,56,88)<0&&find3(0x80,53,0)<0); }
    outn=0; clocks(4); dump("gate end"); assert(find3(0x80,50,0)>=0&&find3(0x80,53,0)>=0&&find3(0x80,56,0)>=0&&sq_count[3]==0);
    outn=0; while(clocknum<24) clocks(1); dump("bar 2, G major"); assert(find3(0x90,43,88)>=0&&find3(0x90,47,88)>=0&&find3(0x90,50,88)>=0);
    outn=0; while(clocknum<48) clocks(1); dump("loop after 8 steps"); assert(find3(0x90,48,88)>=0&&find3(0x90,55,88)>=0);
    /* full pool: 3 sequences of 8 bars x 16 steps fit (425 bytes each) */
    { knobix_cfg_t f=cfg; pool_end=0; memset(f.seq_pool,0,sizeof f.seq_pool); for(int k=0;k<3;k++){uint8_t*x=rec_new(&f,"Long",0,0,0,0,16,8,50,50); rec_set(x,127,DEG(0),0);} write_cfg(&f); assert(seq_total==3); printf("3 x 8 bars: %d / %d bytes\n",pool_end,(int)sizeof f.seq_pool); }
    write_cfg(&d); rt(0xFC); }
  test_v15_launch();
  printf("SEQUENCER OK\n");
}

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
  sx(0x05,0,0); dump("save"); assert(ee_valid && ee[3]==3 && !memcmp(ee,&cfg,sizeof cfg));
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
  { int o=16+5*6+2; uint8_t w[4]={o&0x7F,o>>7,1,4}; sx(0x03,w,4); sx(0x04,0,0); assert(out[outn-2]==0); }
  rgb_matrix_indicators_user(); printf("p1k2 on, own active cyan: %d,%d,%d\n",ledc[5][0],ledc[5][1],ledc[5][2]); assert(ledc[5][0]==0&&ledc[5][2]==160);
  { int o=16+6*6+2; uint8_t w[4]={o&0x7F,o>>7,1,10}; sx(0x03,w,4); sx(0x04,0,0); dump("bad own active colour"); assert(out[outn-2]==1); }
  /* v1.4: bottom row belongs to the page; same CC on every page = same toggle state */
  assert(slot_for_key(13)==13); outn=0; push(1); assert(page==1); assert(slot_for_key(13)==4+12+9);
  rgb_matrix_indicators_user(); printf("page 2 bottom key 2 (CC %d, on from page 1): %d,%d,%d\n",cfg.key[4+12+9].cc,ledc[13][0],ledc[13][1],ledc[13][2]); assert(on[4+12+9]&&cfg.key[4+12+9].cc==29);
  outn=0; press(13); dump("page 2: CC 29 off"); assert(!on[13]&&!on[4+12+9]&&out[2]==0);
  outn=0; push(0); assert(page==0);
  /* hello reports 2000 bytes, layout 6 */
  sx(0x01,0,0); dump("hello v1.5"); assert(out[7]==6&&(out[8]|(out[9]<<7))==2000);
  /* v1.3 settings (layout 2, 320 bytes): bottom row copied to every page with its Playing/Muted colours */
  { static uint8_t o[320]; memset(o,0,320); o[0]=0x4B;o[1]=2;o[3]=2;o[4]=8;o[5]=6;o[9]=1;o[10]=8;o[11]=1;o[12]=1;o[13]=2;o[14]=3;
    for(int i=0;i<48;i++){o[16+i*6+5]=127;o[16+i*6+1]=i<4?102+i:i<8?28+i-4:50+i;}
    o[16]=1; memcpy(o+304,"Old rig",7);
    memset(ee,0,sizeof ee); memcpy(ee,o,320); ee_valid=true; memset(&cfg,0,sizeof cfg); keyboard_post_init_user();
    printf("migrated 2->4 layout=%d name=%.16s pc=%d p2 bottom cc=%d own=%d on=%d p1k1 cc=%d on=%d\n",cfg.layout,cfg.name,cfg.page_count,cfg.key[4+12+8].cc,cfg.key[4+12+8].own,cfg.key[4+12+8].knob[0],cfg.key[4].cc,cfg.key[4].knob[0]);
    assert(cfg.layout==CFG_LAYOUT&&!strcmp(cfg.name,"Old rig")&&cfg.page_count==2&&is_fx(0)&&cfg.key[4+12+8].cc==28&&cfg.key[4+12+8].own==8&&cfg.key[4+12+8].knob[0]==1&&cfg.key[4].cc==58&&cfg.key[4].knob[0]==127&&cfg.key[4+12].cc==66); }
  { static uint8_t o[320]; memset(o,0,320); o[0]=0x4B;o[1]=1;o[3]=1;o[10]=8;o[11]=1;for(int i=0;i<48;i++)o[16+i*6+5]=127;
    memset(ee,0,sizeof ee); memcpy(ee,o,320); memset(&cfg,0,sizeof cfg); keyboard_post_init_user(); printf("migrated 1->4 layout=%d name=%.16s\n",cfg.layout,cfg.name); assert(cfg.layout==CFG_LAYOUT&&!strcmp(cfg.name,"Knobix")); }
  /* v1.4 settings (layout 4) and v1.5 test builds (layout 5): first 416 bytes kept, no sequences */
  for(int lay=4;lay<=5;lay++){ knobix_cfg_t c4; knobix_defaults(&c4); c4.layout=lay; c4.page_count=4; memset(c4.seq_pool,0x55,sizeof c4.seq_pool);
    memcpy(ee,&c4,sizeof c4); memset(&cfg,0,sizeof cfg); keyboard_post_init_user();
    printf("migrated %d->6 layout=%d pc=%d seqs=%d\n",lay,cfg.layout,cfg.page_count,seq_total); assert(cfg.layout==6&&cfg.page_count==4&&seq_total==0&&cfg.seq_pool[0]==0); }
  test_hold();
  test_sequencer();
  printf("ALL OK\n");
}
