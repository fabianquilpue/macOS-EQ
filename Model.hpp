#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstring>
#include <cstdint>
#include <iterator>
using namespace std;
constexpr int hz[]={63,125,250,500,1000,2000,4000,8000};
constexpr const char* names[]={"Flat","Classical","Jazz","Acoustic","Rock","Metal","Pop","Electronic","Hip-Hop","R&B","Reggae","Latin","Cinema","Custom"};
// Fixed centers in Hz: 63, 125, 250, 500, 1000, 2000, 4000, 8000.
constexpr double factory[][8]={
 {},                                      // Flat
 { 1,   .5,   0,    0,  0,   .5,  .5,  1}, // Classical
 { 1.5, 1.5,  .5,   0,  0,   .5,  .5,  1}, // Jazz
 {  .5,  .5,  0,  -.5, .5,    1, 1.5,  1}, // Acoustic
 { 2,    2,   0,   -1,  0,    1, 1.5,  1}, // Rock
 { 2.5,  1,  -.5,  -1,  0,  1.5,   2,  1}, // Metal
 { 1.5,  1,  -.5,   0,  1,  1.5,   1,  1}, // Pop
 { 3,  1.5,   0,   -1,-.5,    0, 1.5,  2}, // Electronic
 { 3,    2,   0,  -.5,  0,    1,  .5,  1}, // Hip-Hop
 { 2,  1.5,  .5,    0, .5,    1,   0,  1}, // R&B
 { 2.5,2.5,  .5,    0,  0,  -.5,   0, .5}, // Reggae
 { 1.5,1.5,   0,  -.5,  0,    1, 1.5,1.5}, // Latin
 { 3,    2,  -.5, -.5, .5,    2, 1.5, .5}  // Cinema
};
constexpr int factoryCount=size(factory);
constexpr int customIndex=factoryCount;
static_assert(size(names)==factoryCount+1);
struct Patch {
 double g[8]{},q[8]{1.4,1.4,1.4,1.4,1.4,1.4,1.4,1.4},manual=-6;
 int mask=255;
 bool valid()const{
  for(int i=0;i<8;i++)if(!(abs(g[i])<=12&&q[i]>=.3&&q[i]<=4))return false;
  return manual>=-18&&manual<=0&&mask>=0&&mask<256;
 }
};
enum DisplayStyle : int {Classic, Vintage, Spectrum, Studio, Minimal, Analog, Compact, Master, StyleCount};
constexpr const char* styles[StyleCount]={"Classic","Vintage Hi-Fi","Spectrum","Studio","Minimal","Analog","Compact","Master"};
bool spectrumNeeded(int style){return style==Classic||style==Vintage||style==Spectrum||style==Master;}
bool samplesNeeded(int style){return spectrumNeeded(style)||style==Analog;}
struct State {
 Patch p,custom;
 int index=0,has=0,bypass=0,solo=-1;
 // Share the old 32-bit buffer-size slot to preserve the disk and FIFO layouts.
 uint16_t frames=256;
 int16_t pan=0;
 int style=Classic;
 Patch original()const{
  if(index==customIndex)return custom;
  Patch a;copy_n(factory[index],8,a.g);return a;
 }
 bool modified()const{
  auto a=original();
  return p.mask!=a.mask||p.manual!=a.manual||!equal(p.g,p.g+8,a.g)||!equal(p.q,p.q+8,a.q);
 }
 bool valid()const{
  return style>=0&&style<StyleCount&&p.valid()&&custom.valid()&&(has==0||has==1)&&index>=0&&index<factoryCount+has&&
    solo>=-1&&solo<8&&frames>=64&&frames<=1024&&!(frames&(frames-1))&&
    pan>=-100&&pan<=100&&(bypass==0||bypass==1);
 }
};
double relative(int p,int n,double v){
 if(p<0||p==n)return v;
 if(n==0||n==127)return n/127.;
 return clamp(n>p?v+(n-p)*(1-v)/(127-p):v-(p-n)*v/p,0.,1.);
}
struct Control {
 int pos[128]; bool down[128]{};
 Control(){fill_n(pos,128,-1);}
 // Action bits: 1 audio, 2 Custom, 4 display only.
 int cc(State&s,int c,int n){
  if(unsigned(c)>127||unsigned(n)>127)return 0;
  int i=c&7,b=1<<i;
  auto&a=s.p;
  if(c<8||(c>=16&&c<24)){
   int old=pos[c];pos[c]=n;
   if(old<0||old==n)return 0;
   if(c<8)a.g[i]=24*relative(old,n,(a.g[i]+12)/24)-12;
   else if(n==0||n==127)a.q[i]=n==0?.3:4.;
   else a.q[i]=clamp(.3*pow(4/.3,relative(old,n,log(a.q[i]/.3)/log(4/.3))),.3,4.);
   return 1;
  }
  bool was=down[c];down[c]=n!=0;if(!n||was)return 0;
  if(c>=32&&c<=39)s.solo=s.solo==i?-1:i;
  else if(c>=48&&c<=55)a.mask^=b;
  else if(c>=64&&c<=71)a.g[i]=0;
  else switch(c){
   case 58:case 59:
    s.style=(s.style+StyleCount+(c==58?-1:1))%StyleCount;
    return 4;
   case 41:s.bypass=0;break;
   case 42:s.bypass=1;break;
   case 60:s.pan=0;break;
   case 61:s.pan=max(-100,s.pan-10);break;
   case 62:s.pan=min(100,s.pan+10);break;
   case 43:case 44:s.index=(s.index+factoryCount+s.has+(c==43?-1:1))%(factoryCount+s.has);
    s.p=s.original();s.solo=-1;break;
   case 45:s.custom=a;s.has=1;s.index=customIndex;return 2;
   default:return 0;
  }
  return 1;
 }
};
struct Coef {
 float b0=1,b1=0,b2=0,a1=0,a2=0;
 static Coef make(double f,double g,double q,double rate,bool solo){
  double w=2*M_PI*f/rate,A=pow(10.,g/40),a=sin(w)/(2*q),c=-2*cos(w);
  double d=1+a/(solo?1:A);
  if(solo)return {float(a/d),0,float(-a/d),float(c/d),float((1-a)/d)};
  if(!g)return {};
  return {float((1+a*A)/d),float(c/d),float((1-a*A)/d),float(c/d),float((1-a/A)/d)};
 }
 // Squared magnitude after rotating by one sample.
 double power(double c)const{
  auto mag=[&](double x,double y,double z){double h=(x+z)*c+y;return h*h+(x-z)*(x-z)*(1-c*c);};
  return mag(b0,b1,b2)/mag(1,a1,a2);
 }
};
struct Plan {
 Coef f[9];int count=0;double rate=48000;
 float scale=1;
 float balanceL=1,balanceR=1;
 double db(double freq)const{
  double c=cos(2*M_PI*freq/rate),p=1;
  for(int i=0;i<count;i++)p*=f[i].power(c);
  return 10*log10(max(p,1e-16));
 }
 // Display only. The signal path never compensates for filter boosts.
 double maxBoost()const{
  if(count){
   double peak=0,at=1;
   for(double x=1;x<rate/2;x*=1.01){
    double y=db(x);if(y>peak){peak=y;at=x;}
   }
   double l=at/1.01,h=min(at*1.01,rate/2);
   for(int i=0;i<24;i++){
    double d=(h-l)/3;if(db(l+d)>db(h-d))l+=d;else h-=d;
   }
   peak=max(peak,db((l+h)/2));
   return peak;
  }
  return 0;
 }
 Plan()=default;
 Plan(const State&s,double r=48000):rate(r){
  for(int i=0;i<8;i++)if((s.p.mask>>i&1)&&s.p.g[i]){
   f[count++]=Coef::make(hz[i],s.p.g[i],s.p.q[i],r,false);
  }
  if(s.solo>=0)f[count++]=Coef::make(hz[s.solo],0,s.p.q[s.solo],r,true);
  scale=pow(10.,s.p.manual/20);
  if(s.bypass){count=0;scale=1;}
  else{
   balanceL=(100-max(0,int(s.pan)))/100.f;
   balanceR=(100+min(0,int(s.pan)))/100.f;
  }
 }
};
