#include "platform.h"
#include "main.h"
#include "radio.h"
#include "timer_if.h"
#include "sys_app.h"
#include "usart_if.h"
#include "subghz_phy_app.h"
#include "pair_key.h"
#include <string.h>

typedef struct {
  uint16_t khz, interval, preamble; // frequency offset from 900 MHz
  uint8_t sf,bw,cr,size,power[2],gain,mute,ldro,reserved;
} Config;
_Static_assert(sizeof(Config)==16,"wire layout");
static const Config balanced={15000,1000,8,7,0,1,28,{0,0},0,0,0,0};
static Config cfg,old,proposed;
static unsigned releaseResetButtons;
static int saveFailed,peerSaveFailed;
static const uint8_t levels[]={0,5,10,14,17,20,22};
static unsigned self,normalGain;
int pairLdro=-1;
enum {TOGGLE=1,ACK,PROBE,REPORT,QUERY=10,INFO,OFFER,READY,CHECK,PROOF,COMMIT,ACCEPT};
enum {IDLE,ASK,PREPARE,RESPOND,TRIAL,VERIFY,FINALIZE,SEARCH};
static unsigned state,tries,afterReady,replyKind,appReply,attempts,queued,waiting;
static uint32_t serialNo,transaction,challenge,committed,committedChallenge,stamp,phaseAt,replyAt,replyId;
static uint32_t appAt,appId,probeAt,probeId,buttonAt,buttonId,lastButton;
static int haveButton,probePower,appRssi,appSnr;
static volatile unsigned busy,listen,received;
static unsigned length;
static int rxRssi,rxSnr;
static uint8_t inbox[255],out[255];
static RadioEvents_t events;
volatile uint32_t virtualSW1,virtualSW2,virtualSW3,testing,sent,replies,lost,running,steps,toggles,confirmed,missed;
#ifdef DEBUG
volatile uint32_t suppressProof; // bench fault injection via debugger only
#endif
static uint16_t pulse;
static unsigned step;
static uint32_t pulseAt,stepAt;
static const uint16_t pattern[]={LED1_Pin,LED2_Pin,LED3_Pin,LED2_Pin};
static int elapsed(uint32_t now,uint32_t then,uint32_t ms){return now-then>=TIMER_IF_Convert_ms2Tick(ms);}
static void display(void){
  uint32_t mask=LED1_Pin|LED2_Pin|LED3_Pin,on=running?pattern[step]:pulse;
  GPIOB->BSRR=((mask&~on)<<16)|on;
}
static void indicate(uint32_t now,int rssi,int timeout){
  pulse=timeout?(LED1_Pin|LED2_Pin|LED3_Pin):rssi>=-80?LED2_Pin:rssi>=-100?LED1_Pin:LED3_Pin;
  pulseAt=now;display();
}
static int powerOK(unsigned p){for(unsigned i=0;i<sizeof levels;i++)if(levels[i]==p)return 1;return 0;}
static int valid(Config c){
  return c.khz>=2500 && c.khz<=27500 && c.interval>=250 && c.interval<=60000 &&
    c.preamble>=8 && c.preamble<=64 && c.sf>=7 && c.sf<=12 && c.bw<=2 &&
    c.cr>=1 && c.cr<=4 && c.size>=20 && powerOK(c.power[0]) && powerOK(c.power[1]) &&
    c.gain<4 && c.mute<4 && c.ldro<=2 && !c.reserved;
}
static unsigned air(Config c,unsigned n){
  int bw=125<<c.bw, sf=c.sf;
  int de=c.ldro?c.ldro==2:(1<<sf)>=16*bw;
  int den=4*(sf-2*de);
  int symbols=8+((8*(int)n-4*sf+44+den-1)/den)*(4+c.cr);
  return (((4*(c.preamble+symbols)+17)<<sf)+4*bw-1)/(4*bw);
}
static unsigned deadline(Config c,unsigned n){return 2*air(c,n)+300;}
static unsigned period(void){unsigned d=deadline(cfg,cfg.size)+50;return cfg.interval>d?cfg.interval:d;}
static void status(const char *why){
  APP_PRINTF("EVENT,%s\r\n",why);
  if(saveFailed)APP_PRINTF("EVENT,WARNING local flash save failed. Retry before powering off\r\n");
  if(peerSaveFailed)APP_PRINTF("EVENT,WARNING peer flash save failed. Reapply and read pair\r\n");
  APP_PRINTF("CFG,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\r\n",
    self+1,cfg.khz,cfg.interval,cfg.preamble,cfg.sf,cfg.bw,cfg.cr,cfg.size,cfg.power[0],cfg.power[1],
    cfg.gain,cfg.mute,cfg.ldro,air(cfg,cfg.size),deadline(cfg,cfg.size),period(),testing,state);
}
static void clearTraffic(void){waiting=attempts=queued=appReply=0;sent=replies=lost=0;}
static void listenNow(void){
  listen=0;Radio.Standby();
  // Sending replaces the modem's payload length. Restore the RX ceiling.
  Radio.SetMaxPayloadLength(MODEM_LORA,255);
  Radio.Write(0x08ac,(cfg.gain&(1u<<self))?0x97:normalGain);
  Radio.Rx(0);
}
static void configureRadio(Config c){
  Radio.Standby();cfg=c;pairLdro=c.ldro?(int)c.ldro-1:-1;
  Radio.SetChannel(900000000u+1000u*c.khz);
  Radio.SetTxConfig(MODEM_LORA,c.power[self],0,c.bw,c.sf,c.cr,c.preamble,false,true,0,0,false,40000);
  Radio.SetRxConfig(MODEM_LORA,c.bw,c.sf,c.cr,0,c.preamble,0,false,0,true,0,0,false,true);
  received=0;listenNow();
}
static void tune(Config c){
  clearTraffic();configureRadio(c);
}

// SipHash-2-4 over the wire bytes. A fresh responder challenge binds the
// commit to this exchange. This is a paired bench link, without encryption.
static uint64_t rot(uint64_t x,int n){return (x<<n)|(x>>(64-n));}
static uint64_t tag(const uint8_t *p,unsigned n){
  uint64_t a=KEY0^0x736f6d6570736575ULL,b=KEY1^0x646f72616e646f6dULL;
  uint64_t c=KEY0^0x6c7967656e657261ULL,d=KEY1^0x7465646279746573ULL;
  #define ROUND() do { a+=b;b=rot(b,13)^a;a=rot(a,32);c+=d;d=rot(d,16)^c; \
    a+=d;d=rot(d,21)^a;c+=b;b=rot(b,17)^c;c=rot(c,32); } while(0)
  uint64_t v=(uint64_t)n<<56;
  while(n>=8){uint64_t x;memcpy(&x,p,8);d^=x;ROUND();ROUND();a^=x;p+=8;n-=8;}
  for(unsigned i=0;i<n;i++)v|=(uint64_t)p[i]<<(8*i);
  d^=v;ROUND();ROUND();a^=v;c^=255;
  for(int i=0;i<4;i++)ROUND();
  return a^b^c^d;
  #undef ROUND
}
#include "settings_store.h"

static void done(void){busy=0;listen=1;}
static void again(void){listen=1;}
static void receive(uint8_t *p,uint16_t n,int16_t rssi,int8_t snr){
  if(!received && n>=20 && n<=255 && p[0]==0xb7 && p[1]==1-self){
    memcpy(inbox,p,n);length=n;rxRssi=rssi;rxSnr=snr;__DMB();received=1;
  }
  listen=1;
}
static unsigned txSize(unsigned k){return k>=QUERY?40:(k==PROBE||k==REPORT?cfg.size:28);}
static void sendPacket(unsigned k,uint32_t id){
  unsigned n=txSize(k);
  memset(out,0,n);out[0]=0xb7;out[1]=self;out[2]=k;out[3]=cfg.power[self];
  memcpy(out+4,&id,4);
  if(k>=QUERY){
    uint32_t nonce=k==ACCEPT?committedChallenge:challenge;
    memcpy(out+8,&nonce,4);
    memcpy(out+12,(k==OFFER||k==READY)?&proposed:&cfg,16);
    // Only replies use the reserved byte to signal a storage failure.
    if(k==INFO||k==ACCEPT)out[27]=(uint8_t)saveFailed;
  }else if(k==REPORT){
    int16_t r=appRssi;memcpy(out+8,&r,2);out[10]=(uint8_t)appSnr;
  }
  uint64_t mac=tag(out,n-8);memcpy(out+n-8,&mac,8);
  Radio.Standby();busy=1;Radio.Send(out,n);
}
static void answer(unsigned k,uint32_t id,uint32_t now){replyKind=k;replyId=id;replyAt=now;}
static void finish(const char *why){state=IDLE;replyKind=afterReady=0;tries=0;status(why);}
static void phase(unsigned s,uint32_t now){state=s;phaseAt=now;tries=0;}
// OFFER and READY use the current profile. The responder retunes after
// READY finishes transmitting. CHECK and PROOF test both directions before
// COMMIT. Until COMMIT arrives, the responder has an independent rollback timer.
static void control(unsigned k,uint32_t id,uint32_t nonce,Config remote,uint32_t now){
  if((k==INFO||k==ACCEPT) && id==transaction && remote.reserved<=1){
    peerSaveFailed=remote.reserved;
    remote.reserved=0;
  }
  if(!valid(remote))return;
  if(k==QUERY && state==IDLE){answer(INFO,id,now);return;}
  if(k==INFO && id==transaction && (state==ASK||state==SEARCH)){
    // A power-only change can leave the old and new modulation identical.
    // Compare the peer's actual configuration before declaring a rollback.
    if(state==SEARCH){
      if(!memcmp(&remote,&proposed,sizeof remote)){
        tune(proposed);confirmSettings();finish("New settings confirmed after lost acknowledgment");
      }else if(!memcmp(&remote,&old,sizeof remote)){
        finish("Previous link restored");
      }else{
        finish("Peer differs. Apply a shared profile");
      }
      return;
    }
    cfg.power[1-self]=remote.power[1-self];
    finish(memcmp(&cfg,&remote,sizeof cfg)?"Peer differs. Apply a shared profile":"Both boards confirmed");return;
  }
  if(k==OFFER && state==IDLE){
    old=cfg;proposed=remote;transaction=id;challenge=++serialNo;
    clearTraffic();phase(RESPOND,now);answer(READY,id,now);return;
  }
  if(k==COMMIT && state==IDLE && id==committed && nonce==committedChallenge && committed){
    answer(ACCEPT,id,now);return;
  }
  if(id!=transaction)return;
  if(state==PREPARE && k==READY && !memcmp(&remote,&proposed,sizeof remote)){
    challenge=nonce;tune(proposed);phase(VERIFY,now);status("Trying new link");return;
  }
  if(nonce!=challenge || memcmp(&remote,&cfg,sizeof cfg))return;
  if(state==TRIAL && k==CHECK){
#ifdef DEBUG
    if(suppressProof)return;
#endif
    answer(PROOF,id,now);return;
  }
  if(state==VERIFY && k==PROOF){phase(FINALIZE,now);return;}
  if(state==TRIAL && k==COMMIT){
    committed=id;committedChallenge=nonce;confirmSettings();finish("Applied from peer");answer(ACCEPT,id,now);return;
  }
  if(state==FINALIZE && k==ACCEPT){confirmSettings();finish("Applied and verified on both boards");}
}
static void manage(uint32_t now){
  if(replyKind){
    if(elapsed(now,replyAt,35)){
      unsigned k=replyKind;replyKind=0;afterReady=(k==READY);sendPacket(k,replyId);
    }
    return;
  }
  if(afterReady){afterReady=0;tune(proposed);phase(TRIAL,now);return;}
  if(state==TRIAL){
    if(elapsed(now,phaseAt,7*deadline(cfg,40)+1500)){tune(old);finish("Trial expired. Previous settings restored");}
    return;
  }
  if(state==RESPOND||state==IDLE)return;
  if(!elapsed(now,phaseAt,80))return;
  if(tries && !elapsed(now,stamp,deadline(cfg,40)))return;
  if(tries>=3){
    if(state==ASK){finish("No peer reply");return;}
    if(state==PREPARE){finish("No ready reply. Local unchanged. Peer trial will expire");return;}
    if(state==VERIFY){tune(old);finish("Trial failed. Rolled back. Allow peer timeout before retrying");return;}
    // A lost final acknowledgment is ambiguous. Search both profiles until
    // the committed peer answers again or the reverted peer answers QUERY.
    if(state==FINALIZE){
      if(!elapsed(now,phaseAt,8*deadline(cfg,40)+2000))return;
      tune(old);phase(SEARCH,now);status("Checking previous link");return;
    }
    if(state==SEARCH){tune(proposed);phase(FINALIZE,now);status("Retrying final confirmation");return;}
  }
  unsigned k=(state==ASK||state==SEARCH)?QUERY:state==PREPARE?OFFER:state==VERIFY?CHECK:COMMIT;
  stamp=now;tries++;sendPacket(k,transaction);
}

// UART interrupt only queues bytes. All radio operations run in the main loop.
static volatile uint8_t fifo[256],wr,rd;
static void serialRx(uint8_t *data,uint16_t n,uint8_t err){
  if(err)return;
  while(n--){uint8_t next=wr+1;if(next!=rd){fifo[wr]=*data;wr=next;}data++;}
}
static void runTest(unsigned on){
  testing=on;waiting=0;saveSettings();
  if(on)sent=replies=lost=0;
  status(on?"Range started":"Range stopped");
}
static int parse(char *s,Config *c){
  unsigned v[12];
  for(unsigned i=0;i<12;i++){
    unsigned x=0;
    if(*s<'0'||*s>'9')return 0;
    while(*s>='0'&&*s<='9'){x=10*x+(*s++-'0');if(x>(i<3?65535u:255u))return 0;}
    if(i<11 && *s++!=',')return 0;
    v[i]=x;
  }
  *c=(Config){v[0],v[1],v[2],v[3],v[4],v[5],v[6],{v[7],v[8]},v[9],v[10],v[11],0};
  return !*s && valid(*c);
}
static void command(char *s,uint32_t now){
  if(!strcmp(s,"GET")){status("Local status");return;}
  if(!strcmp(s,"STOP")){runTest(0);return;}
  if(!strcmp(s,"START")){runTest(1);return;}
  // Recovery stays available if a power cycle interrupts final confirmation.
  if((state!=IDLE||replyKind) && strncmp(s,"LOCAL,",6)){
    status("Busy. Wait for confirmation");return;
  }
  if(!strcmp(s,"QUERY")){transaction=++serialNo;phase(ASK,now);status("Reading peer");return;}
  if(!strncmp(s,"SET,",4)&&parse(s+4,&proposed)){
    old=cfg;transaction=++serialNo;waiting=appReply=attempts=queued=0;
    phase(PREPARE,now);status("Requesting change on current link");return;
  }
  // USB-only recovery when a rebooted peer is back at its boot profile.
  if(!strncmp(s,"LOCAL,",6)&&parse(s+6,&proposed)){
    tune(proposed);finish("Local recovery only. Read peer to verify");return;
  }
  status("Rejected command or out-of-range setting");
}
static void serialPoll(uint32_t now){
  static char line[100];static unsigned used;
  while(rd!=wr){
    char c=fifo[rd++];
    if(c=='\n'){
      if(used && used<sizeof line){line[used]=0;command(line,now);}
      used=0;return;
    }
    if(c!='\r'&&used<sizeof line)line[used++]=c;
  }
}
static unsigned edge(unsigned i,unsigned down,uint32_t now){
  static unsigned sample[3],stable[3];static uint32_t changed[3];
  if(sample[i]!=down){sample[i]=down;changed[i]=now;}
  if(stable[i]==sample[i]||!elapsed(now,changed[i],25))return 0;
  return stable[i]=sample[i];
}
static void handlePacket(uint32_t now){
  __DMB();
  unsigned n=length,k=inbox[2],power=inbox[3];uint32_t id,nonce;uint64_t mac;
  int r=rxRssi,s=rxSnr;Config remote={0};int16_t farR;int8_t farS=inbox[10];
  memcpy(&mac,inbox+n-8,8);memcpy(&id,inbox+4,4);memcpy(&nonce,inbox+8,4);
  memcpy(&farR,inbox+8,2);
  if(n==40)memcpy(&remote,inbox+12,16);
  int ok=n==txSize(k)&&powerOK(power)&&mac==tag(inbox,n-8);
  __DMB();received=0;
  if(!ok)return;
  if(k>=QUERY){control(k,id,nonce,remote,now);return;}
  if(state!=IDLE)return;
  if(cfg.power[1-self]!=power){cfg.power[1-self]=power;status("Peer power updated");}
  if(k==REPORT&&waiting&&id==probeId){
    waiting=0;replies++;indicate(now,r,0);
    APP_PRINTF("RANGE,%u,OK,%d,%d,%d,%d,%u,%u,%d,%d,%u\r\n",sent,r,s,(int)farR,(int)farS,replies,lost,probePower,power,TIMER_IF_Convert_Tick2ms(now-probeAt));
  }else if(k==PROBE||k==TOGGLE){
    if(k==PROBE){indicate(now,r,0);appRssi=r;appSnr=s;}
    else if(!haveButton||lastButton!=id){
      haveButton=1;lastButton=id;toggles++;running=!running;step=0;stepAt=now;display();
    }
    APP_PRINTF("Packet local RX %d dBm SNR %d dB | peer TX %u dBm\r\n",r,s,power);
    if(!(cfg.mute&(1u<<self))){appReply=k==PROBE?REPORT:ACK;appId=id;appAt=now;}
  }else if(k==ACK&&attempts&&id==buttonId){
    confirmed++;attempts=0;APP_PRINTF("ACK local RX %d dBm SNR %d dB\r\n",r,s);
  }
}
void SubghzApp_Init(void){
  if (HAL_GetUIDw0()==B1_0 && HAL_GetUIDw1()==B1_1 && HAL_GetUIDw2()==B1_2) self=0;
  else if (HAL_GetUIDw0()==B2_0 && HAL_GetUIDw1()==B2_1 && HAL_GetUIDw2()==B2_2) self=1;
  else Error_Handler();
  cfg=balanced;
  loadSettings();
  if(!HAL_GPIO_ReadPin(BUT1_GPIO_Port,BUT1_Pin) && !HAL_GPIO_ReadPin(BUT2_GPIO_Port,BUT2_Pin)){
    releaseResetButtons=1;
    cfg=balanced;
    testing=0;
    confirmSettings();
  }
  display();
  events.TxDone=done;events.TxTimeout=done;events.RxDone=receive;
  events.RxTimeout=again;events.RxError=again;
  Radio.Init(&events);serialNo=Radio.Random();normalGain=Radio.Read(0x08ac);
  tune(cfg);vcom_ReceiveInit(serialRx);status(releaseResetButtons?"Balanced reset":activePage>=0?"Restored saved settings":"Balanced defaults");
}
void SubghzApp_Process(void){
  static unsigned nextPower;
  uint32_t now=TIMER_IF_GetTimerValue();
  if(releaseResetButtons){
    if(!HAL_GPIO_ReadPin(BUT1_GPIO_Port,BUT1_Pin)||!HAL_GPIO_ReadPin(BUT2_GPIO_Port,BUT2_Pin))return;
    releaseResetButtons=0;
  }
  if(edge(0,virtualSW1||!HAL_GPIO_ReadPin(BUT1_GPIO_Port,BUT1_Pin),now)&&queued<16)queued++;
  if(edge(1,virtualSW2||!HAL_GPIO_ReadPin(BUT2_GPIO_Port,BUT2_Pin),now))runTest(!testing);
  if(edge(2,virtualSW3||!HAL_GPIO_ReadPin(BUT3_GPIO_Port,BUT3_Pin),now)&&state==IDLE)nextPower++;
  if(pulse&&elapsed(now,pulseAt,160)){pulse=0;display();}
  if(running&&elapsed(now,stepAt,180)){step=(step+1)%4;stepAt=now;steps++;display();}
  if(busy)return;
  if(listen)listenNow();
  if(received)handlePacket(now);
  if(state||replyKind||afterReady){manage(now);if(!busy)serialPoll(now);return;}
  if(appReply){
    if(elapsed(now,appAt,25)){unsigned k=appReply;appReply=0;sendPacket(k,appId);}
    return;
  }
  if(waiting&&elapsed(now,probeAt,deadline(cfg,cfg.size))){
    waiting=0;lost++;indicate(now,0,1);
    APP_PRINTF("RANGE,%u,TIMEOUT,,,,,%u,%u,%d,,\r\n",sent,replies,lost,probePower);
  }
  if(waiting)return;
  serialPoll(now);
  if(state)return;
  if(nextPower){
    unsigned i=0;while(i<sizeof levels&&levels[i]!=cfg.power[self])i++;
    cfg.power[self]=levels[(i+nextPower)%sizeof levels];nextPower=0;
    confirmedRadio.power[self]=cfg.power[self];saveSettings();
    configureRadio(cfg);status("Local power changed");
  }
  if(cfg.mute&(1u<<self)){queued=attempts=0;return;}
  if(attempts&&!elapsed(now,buttonAt,deadline(cfg,28)+self*180))return;
  if(attempts==5){missed++;attempts=0;}
  if(attempts||queued){
    if(!attempts){queued--;buttonId=++serialNo;}
    buttonAt=now;attempts++;sendPacket(TOGGLE,buttonId);return;
  }
  if(testing&&(!sent||elapsed(now,probeAt,period()))){
    probePower=cfg.power[self];probeAt=now;sent++;waiting=1;
    sendPacket(PROBE,probeId=++serialNo);
  }
}
