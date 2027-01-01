#pragma once
#include "Model.hpp"
#include <Accelerate/Accelerate.h>
#include <xmmintrin.h>
struct Pair{float l,r;};
struct Bank {
 Plan plan{};
 Pair gain{1,1};
 void setPlan(const Plan&p){
  plan=p;
  gain={p.scale*p.balanceL,p.scale*p.balanceR};
 }
 Pair z[9][2]{};
 Pair run(Pair x){
  for(int i=0;i<plan.count;i++){
   auto &a=plan.f[i];auto &u=z[i][0],&v=z[i][1];
   Pair y={a.b0*x.l+u.l,a.b0*x.r+u.r};
   u={a.b1*x.l-a.a1*y.l+v.l,a.b1*x.r-a.a1*y.r+v.r};
   v={a.b2*x.l-a.a2*y.l,a.b2*x.r-a.a2*y.r};
   x=y;
  }
  return {x.l*gain.l,x.r*gain.r};
 }
};
// Single producer and single consumer exchange ownership of a spare slot.
struct DSP {
 Bank banks[2];int active=0,fade=0,length=960;
 Plan plans[3]{};
 atomic<int> spare{1};int writer=2,reader=0;
 static constexpr unsigned N=8192;
 Pair tap[N]{};
 atomic<unsigned> head{0},tail{0},ticks{0};
 atomic<bool> visible{false};
 atomic<float> peak[2]{};
 atomic<unsigned> clips{0};
 void publish(const Plan&p){
  plans[writer]=p;writer=spare.exchange(writer|4)&3;
 }
 // Called only with the IOProc stopped. A route change starts with a clean
 // filter history at the new rate, including any pending parameter change.
 void prepare(const Plan&p){
  active=fade=0;reader=0;writer=2;spare=1;
  banks[0].setPlan(p);memset(banks[0].z,0,sizeof banks[0].z);
  tail=head.load();peak[0]=peak[1]=0;clips=0;
 }
 void begin(){
  if(!fade&&(spare.load()&4)){
   reader=spare.exchange(reader)&3;
   auto&old=banks[active];auto&b=banks[!active];
   b.setPlan(plans[reader]);
   int same=0;
   while(same<min(old.plan.count,b.plan.count)&&
         !memcmp(&old.plan.f[same],&b.plan.f[same],sizeof(Coef)))same++;
   if(same==old.plan.count&&same==b.plan.count&&old.gain.l==b.gain.l&&old.gain.r==b.gain.r)return;
   // Unchanged upstream sections see exactly the same input in both banks.
   memcpy(b.z,old.z,same*sizeof b.z[0]);
   memset(b.z+same,0,sizeof b.z-same*sizeof b.z[0]);
   length=fade=int(b.plan.rate*.025);
  }
 }
 void process(const float*in,float*out,int n,int si=2,int so=2,float*right=nullptr,int sr=0){
  if(!right){right=out+1;sr=so;}
  const unsigned csr=_mm_getcsr();
  _mm_setcsr(csr|0x8040);
  begin();
  float l=0,r=0;unsigned h=head.load(),t=tail.load();
  bool capture=visible.load();
  for(int i=0;i<n;i++,in+=si){
   Pair x{in[0],in[1]},y=banks[active].run(x);
   if(fade){
    Pair b=banks[!active].run(x);
    float w=1-float(--fade)/length;w=w*w*(3-2*w);
    y={y.l+(b.l-y.l)*w,y.r+(b.r-y.r)*w};
    if(!fade)active=!active;
   }
   out[i*so]=y.l;right[i*sr]=y.r;
   l=max(l,abs(y.l));r=max(r,abs(y.r));
   if(capture&&h-t<N)tap[h++%N]=y;
  }
  if(capture)head.store(h);
  if(max(l,r)>=1)clips.fetch_add(1);
  for(int i=0;i<2;i++){
   float p=i?r:l,a=peak[i].load();
   if(p>a&&!peak[i].compare_exchange_strong(a,p)&&a<p)peak[i].store(p);
  }
  ticks.fetch_add(1);
  _mm_setcsr(csr);
 }
};
static_assert(atomic<float>::is_always_lock_free&&atomic<unsigned>::is_always_lock_free);
// Four former spectrum slots carry Master readings. The largest graph
// uses 187 columns. Keep the previous IPC packet size during upgrades.
constexpr int bins=188;
constexpr int spectrumClipProtocol=9;
struct MasterReadings {
 float peak[2]{-100,-100},correlation=2,balance=0;
 float headroom()const{return -max(peak[0],peak[1]);}
};
struct View {
 State state;
 double rate=48000;
 // Reuse the former automatic trim field. Older engines send zero or less.
 double protocolVersion=11;
 int bits=0,midi=0,clip=0,saved=0;
 // The name and effective buffer size occupy the unused success payload.
 char status[64]="Waiting for audio";
 void setOutput(const char*name,uint32_t frames){
  status[0]=0;
  strlcpy(status+1,name,59);
  memcpy(status+60,&frames,sizeof frames);
 }
 uint32_t actualFrames()const{
  uint32_t frames;
  memcpy(&frames,status+60,sizeof frames);
  return !status[0]&&frames?frames:state.frames;
 }
 float spectrum[bins]{};MasterReadings readings;float levels[2]{-90,-90};
 // Reserve the low mantissa bit for the warning, retaining the FIFO layout.
 void setSpectrum(int bin,float db,bool over){
  uint32_t bits;
  memcpy(&bits,&db,sizeof bits);
  bits=(bits&~1u)|unsigned(over);
  memcpy(&spectrum[bin],&bits,sizeof bits);
 }
 bool spectrumOver(int bin)const{
  uint32_t bits;
  memcpy(&bits,&spectrum[bin],sizeof bits);
  return protocolVersion>=spectrumClipProtocol&&(bits&1u);
 }
 bool unverifiedClock=false;
};
static_assert(sizeof(View)==1192);
struct StereoBlock {
 double energy[2]{},cross=0;
 float peak[2]{};
 unsigned count=0;
 void add(Pair x){
  energy[0]+=double(x.l)*x.l;energy[1]+=double(x.r)*x.r;
  cross+=double(x.l)*x.r;
  peak[0]=max(peak[0],abs(x.l));peak[1]=max(peak[1],abs(x.r));
  count++;
 }
};
// Six display intervals, about 300 ms. All readings share one sample window.
struct MasterWindow {
 StereoBlock blocks[6]{};
 unsigned next=0;
 void push(const StereoBlock&block,View&v){
  blocks[next++%size(blocks)]=block;
  StereoBlock sum;
  for(auto&b:blocks){
   for(int i=0;i<2;i++){
    sum.energy[i]+=b.energy[i];sum.peak[i]=max(sum.peak[i],b.peak[i]);
   }
   sum.cross+=b.cross;sum.count+=b.count;
  }
  auto&m=v.readings;
  for(int i=0;i<2;i++){
   v.levels[i]=10*log10(max(1e-10,sum.energy[i]/max(1u,sum.count)));
   m.peak[i]=20*log10f(max(1e-5f,sum.peak[i]));
  }
  double l=sum.energy[0],r=sum.energy[1],floor=sum.count*1e-10;
  m.correlation=min(l,r)>floor?clamp(sum.cross/sqrt(l*r),-1.,1.):2;
  m.balance=l+r>floor?(r-l)/(l+r):0;
 }
};
struct Analysis {
 MasterWindow windowStats;
 bool wasMaster=false;
 void detach(){wasMaster=false;hadFFT=false;lastStyle=-1;}
 int lastStyle=-1;
 double previousRate=0;
 static constexpr int N=8192;
 FFTSetup fft=vDSP_create_fftsetup(13,kFFTRadix2);
 float window[N],samples[2][N]{},temp[N],re[N/2],im[N/2],mag[N/2];
 int overHold[bins]{};
 unsigned pos=0;bool hadFFT=false;
 Analysis(){vDSP_hann_window(window,N,vDSP_HANN_DENORM);}
 ~Analysis(){if(fft)vDSP_destroy_fftsetup(fft);}
 void frame(DSP&d,View&v){
  const int style=v.state.style;
  const bool spectral=spectrumNeeded(style),rms=style==Analog||style==Master;
  if(previousRate!=v.rate){detach();previousRate=v.rate;}
  if(lastStyle<0||lastStyle==Analog||lastStyle==Master)
   fill_n(v.levels,2,-100);
  lastStyle=style;
  if(spectral&&!hadFFT){
   memset(samples,0,sizeof samples);pos=0;fill_n(v.spectrum,bins,-100);
   fill_n(overHold,bins,0);
  }
  hadFFT=spectral;
  unsigned t=d.tail.load(),h=d.head.load(),count=h-t;
  double energy[2]{};
  StereoBlock block;
  while(t!=h){
   auto x=d.tap[t++%N];
   if(spectral){
    samples[0][pos]=x.l;samples[1][pos]=x.r;pos=(pos+1)%N;
   }
   if(style==Master)block.add(x);
   else if(rms){
    energy[0]+=x.l*x.l;energy[1]+=x.r*x.r;
   }
  }
  d.tail.store(t);
  if(style==Master){
   if(!wasMaster)windowStats={};
   windowStats.push(block,v);
  }
  wasMaster=style==Master;
  for(int j=0;j<2;j++){
   float peak=d.peak[j].exchange(0);
   if(style==Master)continue;
   if(rms)v.levels[j]=10*log10(max(1e-10,energy[j]/max(1u,count)));
   else if(style!=Minimal)v.levels[j]=max(v.levels[j]-2.5f,20*log10f(max(1e-5f,peak)));
  }
  if(!spectral)return;
  if(!count){
   // No callbacks means there is no new spectrum to transform.
   hadFFT=false;
   fill_n(v.spectrum,bins,-100);
   return;
  }
  float power[bins]{};
  for(int& hold:overHold)if(hold>0)--hold;
  for(int j=0;j<2;j++){
   if(!fft)continue;
   for(int i=0;i<N;i++)temp[i]=samples[j][(pos+i)%N]*window[i];
   // Use the central half of the Hann window so the spectrum represents
   // the samples around an overload without analyzing a clipped waveform.
   bool over=false;
   for(int i=N/4;i<3*N/4&&!over;i++)over=abs(samples[j][(pos+i)%N])>=1;
   DSPSplitComplex z{re,im};
   vDSP_ctoz((DSPComplex*)temp,2,&z,1,N/2);
   vDSP_fft_zrip(fft,&z,1,13,FFT_FORWARD);
   vDSP_zvmags(&z,1,mag,1,N/2);
   mag[0]=0; // DC and Nyquist share the first slot of the real FFT.
   const float threshold=over?*max_element(mag+1,mag+N/2)*.06309573f:0;
   double f=20*N/v.rate;
   const double ratio=pow(1000.,1./bins);
   for(int i=0;i<bins;i++){
    double next=f*ratio;
    for(int k=max(1,int(round(f)));k<min(N/2,max(int(round(f))+1,int(round(next))));k++)
    {
     power[i]=max(power[i],mag[k]);
     // Mark bands within 12 dB of this channel's strongest FFT bin.
     if(threshold>0&&mag[k]>=threshold)overHold[i]=8;
    }
    f=next;
   }
  }
  for(int i=0;i<bins;i++)
   v.setSpectrum(i,max(v.spectrum[i]-2.f,10*log10f(1e-12f+power[i]*4/(N*N))),overHold[i]>0);
 }
};
