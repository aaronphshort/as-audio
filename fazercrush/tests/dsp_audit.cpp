#ifndef FAZER_DSP_HEADER
#define FAZER_DSP_HEADER "../Source/FazercrushDSP.h"
#endif
#include FAZER_DSP_HEADER
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <atomic>
#include <cstdint>
#if defined(__SSE__)
#include <xmmintrin.h>
#endif
static std::atomic<unsigned long> allocations { 0 };
void* operator new (std::size_t n) { allocations++; if (auto* p = std::malloc(n)) return p; throw std::bad_alloc(); }
void operator delete (void* p) noexcept { std::free(p); }
void operator delete (void* p, std::size_t) noexcept { std::free(p); }
static fz::Params clean() { fz::Params p; p.distOn=p.filterOn=p.compOn=p.pulseOn=p.reverbOn=p.delayOn=p.autoGain=false; p.trimLink=false; p.tube=.3f; p.resonance=.1f; p.amount=.5f; p.reverbAmount=.35f; p.reverbDecay=.45f; p.delayAmount=.3f; return p; }
static double sample (int type, int i, double sr, double peak) {
 double t=i/sr, s=std::sin(2*M_PI*997*t);
 if(type==1) s=(std::sin(2*M_PI*173*t)+.7*std::sin(2*M_PI*431*t)+.5*std::sin(2*M_PI*1031*t))/2.2;
 if(type==2) { double phase=std::fmod(t,.4); s=std::sin(2*M_PI*91*t)*std::exp(-phase/.012)+.035*std::sin(2*M_PI*307*t); }
 return s*peak;
}
static double levels(int type, double peak, double amount, bool punch) {
 auto p=clean();p.compOn=true;p.amount=(float)amount;p.punch=punch;
 fz::Engine e;e.prepare(48000,256);e.snapTo(p);double in=0,out=0;
 float l[256],r[256];float* ch[]={l,r};
 for(int b=0;b<938;b++) { for(int i=0;i<256;i++)l[i]=r[i]=(float)sample(type,b*256+i,48000,peak);
  if(b>188)for(float v:l)in+=v*v;e.process(ch,2,256,p);if(b>188)for(float v:l)out+=v*v; }
 return 10*std::log10(out/in);
}
static void feed(fz::Engine& e,fz::Params& p,float peak,int frames=48000) {
 float l[64],r[64];float* ch[]={l,r};for(int n=0;n<frames;n+=64){for(int i=0;i<64;i++)l[i]=r[i]=peak;e.process(ch,2,64,p);}
}
int main(int argc,char**argv){
#if defined(__SSE__)
 _MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON);
#endif
 const bool benchmarkOnly=argc>1 && std::strcmp(argv[1],"bench")==0;
 const int benchBlock=benchmarkOnly && argc>2 ? std::clamp(std::atoi(argv[2]),1,64):64;
 const bool strict=argc>1 && !benchmarkOnly;int fail=0;
 if(!benchmarkOnly){
 std::puts("Compressor steady RMS gain change (dB), synthetic test signals; 48 kHz, 256 samples:");
 for(int type=0;type<3;type++)for(double peak:{.063,.25,.8})for(double a:{.2,.5,.8,1.0})
  std::printf("type %d peak %.3f amount %.2f: smooth %+.2f dB, punch %+.2f dB\n",type,peak,a,levels(type,peak,a,false),levels(type,peak,a,true));
 const double zero=levels(0,.1,0,false),tiny=levels(0,.1,.000001,false);
 std::printf("Amount zero -> epsilon gain discontinuity %.6f dB\n",tiny-zero);if(std::abs(tiny-zero)>.001)fail++;
 { auto p=clean();p.compOn=true;p.amount=1;fz::Engine e;e.prepare(48000,64);e.snapTo(p);feed(e,p,.8);
   p.compOn=false;feed(e,p,0);p.compOn=true;feed(e,p,.005,512);
   double g=e.getCompGain();std::printf("Re-enable after bypass, quiet below-threshold input: detector gain %.6f (expected 1)\n",g);if(g<.99)fail++;
 }
 { auto p=clean();p.compOn=true;p.amount=1;fz::Engine e;e.prepare(48000,64);e.snapTo(p);feed(e,p,.8);
   p.power=false;feed(e,p,0);p.power=true;feed(e,p,.005,512);
   double g=e.getCompGain();std::printf("Re-enable after power off: detector gain %.6f (expected 1)\n",g);if(g<.99)fail++;
 }
 }
 std::puts("CPU measurements are offline wall time, median of 3 passes; not DAW CPU readings:");
 for(int scene=0;scene<3;scene++) {
  auto p=clean();if(scene==0){p.distOn=true;p.tube=.25;p.autoGain=true;p.trimLink=true;}
  if(scene==1){p.filterOn=p.compOn=true;p.cutoff=.35;p.amount=.8;}
  if(scene==2){p.distOn=p.filterOn=p.compOn=p.pulseOn=p.reverbOn=p.delayOn=p.autoGain=true;p.cutoff=.35;p.tube=.6;p.mag=.2;}
  std::vector<double> timings;double checksum=0;unsigned long hot=0;
  for(int pass=0;pass<3;pass++) {fz::Engine e;e.prepare(48000,64);e.snapTo(p);float l[64],r[64];float*ch[]={l,r};
   const auto count=allocations.load();auto start=std::chrono::steady_clock::now();
   for(int b=0;b<960000/benchBlock;b++){for(int i=0;i<benchBlock;i++)l[i]=r[i]=(float)sample(1,b*benchBlock+i,48000,.3);e.process(ch,2,benchBlock,p);checksum+=l[pass%benchBlock];}
   auto end=std::chrono::steady_clock::now();hot+=allocations.load()-count;
   timings.push_back(std::chrono::duration<double>(end-start).count());}
  std::sort(timings.begin(),timings.end());std::printf("scene %d: %.6f sec / 20 sec audio, checksum %.9f, hot allocations %lu\n",scene,timings[1],checksum,hot);if(hot)fail++;
 }
 // Dry path preserves the impulse at the exact input sample, in mono and stereo.
 for(int chans:{1,2}) {auto p=clean();fz::Engine e;e.prepare(48000,64);e.snapTo(p);float l[64]{},r[64]{};l[7]=r[7]=.25f;float*ch[]={l,r};e.process(ch,chans,64,p);
 for(int i=0;i<64;i++)if(l[i]!=(i==7?.25f:0.f))fail++;}
 std::printf("Dry impulse: zero-sample delay; audit %s (%d failures)\n",fail==0?"PASS":"FAIL",fail);
 return strict&&fail ? 1:0;
}
