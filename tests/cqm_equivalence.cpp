// Compare the current CQM core against a separately built reference.
// Both output and every byte of the original chip state must match.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <stdint.h>
#include <time.h>
#include <algorithm>
struct API {
 void *dll;
 void (*reset)(void*,uint32_t,uint32_t),(*write)(void*,uint16_t,uint8_t),(*buffered)(void*,uint16_t,uint8_t),(*generate)(void*,int16_t*),(*stream)(void*,int16_t*,uint32_t);
 size_t (*size)();
 template<class T> void get(T &p,const char*n){
#ifdef _WIN32
 p=(T)GetProcAddress((HMODULE)dll,n);
#else
 p=(T)dlsym(dll,n);
#endif
 if(!p){fprintf(stderr,"Missing symbol: %s\n",n);exit(1);}}
 API(const char*path){
#ifdef _WIN32
 dll=(void*)LoadLibraryA(path);
#else
 dll=dlopen(path,RTLD_NOW|RTLD_LOCAL);
#endif
 if(!dll){fprintf(stderr,"Cannot load: %s\n",path);exit(1);}get(reset,"CQM_Reset");get(write,"CQM_WriteReg");get(buffered,"CQM_WriteRegBuffered");get(generate,"CQM_Generate");get(stream,"CQM_GenerateStream");get(size,"CQM_TestSize");}
};
static uint32_t next(uint32_t &s){s^=s<<13;s^=s>>17;s^=s<<5;return s;}
static void verify(API &a,API &b,int seeds) {
 const int rates[]={8000,22050,44100,49716,96000,192000};
 unsigned long frames=0,writes=0,checks=0;
 for(int seed=1;seed<=seeds;seed++)for(int ri=0;ri<6;ri++){
  std::vector<uint64_t> aa((a.size()+7)/8),bb((b.size()+7)/8);void*x=&aa[0],*y=&bb[0];
  a.reset(x,rates[ri],49716);b.reset(y,rates[ri],49716);uint32_t rnd=seed*719+ri+1;
  a.write(x,0x105,1);b.write(y,0x105,1);
  for(int step=0;step<512;step++){
   if(step%17==0){uint16_t reg=(step%34)?0x104:0xbd;uint8_t v=next(rnd);a.write(x,reg,v);b.write(y,reg,v);writes++;}
   if(step%53==0){uint8_t v=next(rnd)&1;a.write(x,0x105,v);b.write(y,0x105,v);writes++;}
   unsigned count=step==255?3000:1+next(rnd)%24;
   for(unsigned k=0;k<count;k++){
    uint16_t reg=next(rnd)&511;uint8_t v=next(rnd);
    bool buffered=(seed+step)&1;
    if(buffered){a.buffered(x,reg,v);b.buffered(y,reg,v);}else{a.write(x,reg,v);b.write(y,reg,v);}writes++;
   }
   int n=1+next(rnd)%257;std::vector<int16_t> sa(n*2),sb(n*2);
   if(seed&1){a.stream(x,&sa[0],n);b.stream(y,&sb[0],n);}else for(int i=0;i<n;i++){a.generate(x,&sa[i*2]);b.generate(y,&sb[i*2]);}
   if(std::memcmp(&sa[0],&sb[0],n*4)){fprintf(stderr,"AUDIO MISMATCH seed=%d rate=%d step=%d\n",seed,rates[ri],step);exit(2);}
   if(std::memcmp(x,y,a.size())){const unsigned char*p=(unsigned char*)x,*q=(unsigned char*)y;for(size_t i=0;i<a.size();i++)if(p[i]!=q[i]){fprintf(stderr,"STATE MISMATCH seed=%d rate=%d step=%d byte=%lu %02x/%02x\n",seed,rates[ri],step,(unsigned long)i,p[i],q[i]);break;}exit(3);}
   frames+=n;checks++;
  }
 }
 printf("Bit identical: %lu output frames, %lu register writes, %lu complete original-state checks\n",frames,writes,checks);fflush(stdout);
}
static void setup(API&a,void*x,bool notes){a.reset(x,49716,49716);a.write(x,0x105,1);if(!notes)return;static const int off[]={0,1,2,8,9,10,16,17,18};for(int c=0;c<18;c++){int bank=c/9*256,o=off[c%9];const int regs[]={0x20,0x23,0x40,0x43,0x60,0x63,0x80,0x83,0xe0,0xe3};const int val[]={0x21,0x21,0x10,0,0xf2,0xf2,0x45,0x45,c%8,(c+1)%8};for(int k=0;k<10;k++)a.write(x,bank+regs[k]+o,val[k]);a.write(x,bank+0xc0+c%9,0x36);a.write(x,bank+0xa0+c%9,0x40+c*3);a.write(x,bank+0xb0+c%9,0x31);}}
volatile int checksum;
static double bench(API&a,bool notes){std::vector<uint64_t>s((a.size()+7)/8);setup(a,&s[0],notes);int16_t out[1024];clock_t t=clock();for(int i=0;i<2048;i++){a.stream(&s[0],out,512);checksum+=out[(i%512)*2];}return double(clock()-t)/CLOCKS_PER_SEC;}
int main(int argc,char**argv){if(argc<3){fprintf(stderr,"Usage: cqm_equivalence reference-library candidate-library [seeds]\n");return 1;}API a(argv[1]),b(argv[2]);verify(a,b,argc>3?atoi(argv[3]):2);for(int notes=0;notes<2;notes++){double x[5],y[5];for(int i=0;i<5;i++){if(i&1){y[i]=bench(b,notes);x[i]=bench(a,notes);}else{x[i]=bench(a,notes);y[i]=bench(b,notes);}}std::sort(x,x+5);std::sort(y,y+5);printf("%s: baseline %.6f s, candidate %.6f s, CPU reduction %.1f%%, speed %.3fx\n",notes?"18 channels":"Idle",x[2],y[2],100*(1-y[2]/x[2]),x[2]/y[2]);fflush(stdout);}}
