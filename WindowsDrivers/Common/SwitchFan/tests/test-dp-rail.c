/* Actual SwitchFan DP rail owner with a faulting SPB/MAX77620 model. */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
typedef uint8_t UCHAR;typedef uint32_t ULONG;typedef uint64_t ULONGLONG;
typedef int32_t NTSTATUS;typedef int64_t LONGLONG;typedef bool BOOLEAN;
typedef void VOID;typedef void *WDFIOTARGET;typedef uintptr_t ULONG_PTR;
typedef struct {int64_t QuadPart;} LARGE_INTEGER;
typedef struct {ULONG address,reg,write,value;} BRIDGE_REQUEST;
typedef struct {const void *buffer;size_t bytes;} WDF_MEMORY_DESCRIPTOR;
typedef struct {int Timeout;} WDF_REQUEST_SEND_OPTIONS;
#define TRUE true
#define FALSE false
#define NT_SUCCESS(s) ((s)>=0)
#define STATUS_SUCCESS 0
#define STATUS_DEVICE_PROTOCOL_ERROR -1
#define STATUS_DEVICE_DATA_ERROR -2
#define STATUS_DEVICE_BUSY -3
#define STATUS_NOT_SUPPORTED -4
#define STATUS_INVALID_DEVICE_STATE -5
#define STATUS_DEVICE_CONFIGURATION_ERROR -6
#define STATUS_DEVICE_NOT_READY -7
#define STATUS_INVALID_PARAMETER -8
#define IO_ERROR -9
#define KernelMode 0
#define WDF_REQUEST_SEND_OPTION_TIMEOUT 1
#define WDF_REL_TIMEOUT_IN_MS(n) (n)
#define WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(m,p,n) (*(m)=(WDF_MEMORY_DESCRIPTOR){p,n})
#define WDF_REQUEST_SEND_OPTIONS_INIT(o,f) ((o)->Timeout=0)
static UCHAR regs[256];static ULONG l,x,y;
static unsigned ops,fail_at,effect,writes,delays,last_delay,forbid_off;
static bool BridgeReadWord(ULONGLONG p,ULONG *v){if(++ops==fail_at)return false;switch(p){case 0x60006004:*v=l;break;case 0x6000628c:*v=x;break;case 0x600062a4:*v=y;break;default:assert(false);}return true;}
static NTSTATUS SwFanReadReg(void *target,UCHAR reg,UCHAR *v){assert(target==regs);if(++ops==fail_at)return IO_ERROR;*v=regs[reg];return 0;}
static NTSTATUS WdfIoTargetSendWriteSynchronously(void *t,void *r,WDF_MEMORY_DESCRIPTOR *mem,void *off,WDF_REQUEST_SEND_OPTIONS *opt,ULONG_PTR *written){
 assert(t==regs&&!r&&!off&&opt->Timeout==200&&mem->bytes==2);const UCHAR *b=mem->buffer;assert(b[0]==0x33||b[0]==0x4e);
 if(forbid_off&&b[0]==0x33)assert(b[1]&0xc0);bool fail=++ops==fail_at;++writes;
 if(!fail||effect)regs[b[0]]=b[1];*written=2;return fail?IO_ERROR:0;
}
static void KeDelayExecutionThread(int mode,BOOLEAN alert,LARGE_INTEGER *t){assert(!mode&&!alert);assert(t->QuadPart==-500||t->QuadPart==-1000||t->QuadPart==-40000);++delays;last_delay=(unsigned)(-t->QuadPart/10);}
#include "../dp_rail.h"
static void init(unsigned board,bool enabled){
 memset(&g_dpRail,0,sizeof(g_dpRail));for(unsigned i=0;i<256;++i)regs[i]=(UCHAR)(i^0xa0);
 regs[0x19]=96;regs[0x14]=0;regs[0x39]=9;regs[0x40]=0x80;regs[0x33]=enabled?(0xc0|(board==0?5:4)):0x11;regs[0x34]=8;regs[0x4e]=0x1b;
 l=1u<<26;x=1u<<23;y=1u<<15;ops=fail_at=effect=writes=delays=last_delay=forbid_off=0;
}
static NTSTATUS op(unsigned b,unsigned reg,ULONG addr,ULONG value){BRIDGE_REQUEST r={addr,reg,1,value};return SwDpRailRequest(regs,b,&r);}
static ULONG claim(unsigned b){BRIDGE_REQUEST r={7,DP_RAIL_CLAIM,1,DP_RAIL_ABI};assert(SwDpRailRequest(regs,b,&r)==0&&(r.address&DP_RAIL_ACK));return r.address&0xffff;}
int main(void){
 unsigned controls=0;
 for(unsigned b=0;b<4;++b)if(b!=1)for(unsigned en=0;en<2;++en){
  init(b,en);UCHAR saved[256];memcpy(saved,regs,256);ULONG token=claim(b);assert(!writes);
  assert(op(b,DP_RAIL_ENABLE,0x3c,token<<16)==0&&g_dpRail.enabled&&regs[0x33]==(b==0?0xc5:0xc4)&&last_delay==(b==0?100:50));
  BRIDGE_REQUEST q={DP_RAIL_MAGIC,DP_RAIL_QUERY,0,0};assert(SwDpRailRequest(regs,b,&q)==0&&q.address==(DP_RAIL_ACK|DP_RAIL_OWNED|DP_RAIL_ISOLATED)&&q.write==(token<<16|token)&&(q.value>>16)==b);
  unsigned old=writes;x=0;assert(op(b,DP_RAIL_RELEASE,0x3c,token<<16)==STATUS_DEVICE_BUSY&&g_dpRail.owned&&writes==old);x=1u<<23;
  assert(op(b,DP_RAIL_RELEASE,0x3c,(token+1)<<16)==STATUS_INVALID_DEVICE_STATE&&g_dpRail.owned);
  forbid_off=en;assert(op(b,DP_RAIL_RELEASE,0x3c,token<<16)==0&&!g_dpRail.owned&&!memcmp(saved,regs,256));
  old=writes;assert(op(b,DP_RAIL_RELEASE,0x3c,token<<16)==0&&writes==old);
  ULONG next=claim(b);assert(next!=token);assert(op(b,DP_RAIL_ENABLE,0x3c,token<<16)==STATUS_INVALID_DEVICE_STATE);assert(op(b,DP_RAIL_RELEASE,0x3c,next<<16)==0);
 }
 for(unsigned bad=0;bad<7;++bad){
  init(2,0);if(bad==0)regs[0x19]=95;if(bad==1)regs[0x14]=0x10;if(bad==2)regs[0x39]=0;if(bad==3)regs[0x40]|=8;if(bad==4)regs[0x33]=0xc5;if(bad==5)l=0;if(bad==6)y=0;
  BRIDGE_REQUEST r={1,DP_RAIL_CLAIM,1,DP_RAIL_ABI};assert(SwDpRailRequest(regs,2,&r)<0&&!g_dpRail.owned&&!writes);
 }
 init(2,0);BRIDGE_REQUEST r={1,DP_RAIL_CLAIM,1,DP_RAIL_ABI};assert(SwDpRailRequest(NULL,2,&r)==STATUS_NOT_SUPPORTED);assert(SwDpRailRequest(regs,1,&r)==STATUS_NOT_SUPPORTED&&!ops);
 init(2,0);ULONG t=claim(2);regs[0x34]=0;assert(op(2,DP_RAIL_ENABLE,0x3c,t<<16)==STATUS_DEVICE_NOT_READY&&g_dpRail.owned&&g_dpRail.changed);assert(SwDpReleaseOwned()==0&&!g_dpRail.owned);
 init(2,0);t=claim(2);assert(op(2,DP_RAIL_ENABLE,0x3c,t<<16)==0);assert(SwDpReleaseOwned()==0);unsigned total=ops;
 for(unsigned e=0;e<2;++e)for(unsigned f=1;f<=total;++f){
  init(2,0);UCHAR saved[256];memcpy(saved,regs,256);fail_at=f;effect=e;
  r=(BRIDGE_REQUEST){7,DP_RAIL_CLAIM,1,DP_RAIL_ABI};NTSTATUS s=SwDpRailRequest(regs,2,&r);
  if(s==0)s=op(2,DP_RAIL_ENABLE,0x3c,(r.address&0xffff)<<16);
  if(s==0)s=SwDpReleaseOwned();assert(s<0);fail_at=0;
  if(g_dpRail.owned)assert(SwDpReleaseOwned()==0);
  assert(!g_dpRail.owned&&!memcmp(saved,regs,256));++controls;
 }
 printf("DP rail: Icosa/Iowa/Aula voltage+ramps, readonly shared supplies, reset proof, tokens, no inherited off pulse, POK and %u partial I/O failures PASS (model)\n",controls);
 return 0;
}
