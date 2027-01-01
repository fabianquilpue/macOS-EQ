#include "Audio.hpp"
#include "Midi.hpp"
#include "Storage.hpp"
#include "Terminal.hpp"
#include <cassert>
#include <sys/resource.h>
#include <random>
#include <locale.h>
#include <thread>
void focusTests(){
 TerminalFocus focus;
 assert(!focus.active&&!focus.event('I'));
 for(char key:string("\033[A"))assert(!focus.event(key));
 Midi m;m.src=1;
 State st;
 int display=0;
 auto send=[&](int cc,int value){
  m.receive(176);m.receive(cc);m.receive(value);
  return m.drain(st,display);
 };
 auto changeFocus=[&](char key){
  assert(!focus.event(27)&&!focus.event('[')&&focus.event(key));
  return m.setFocus(focus.current(0,true));
 };
 assert(!send(42,127)&&display==Midi::Standby&&!st.bypass);
 assert(changeFocus('I'));
 assert(!send(46,127)&&display==Midi::Waiting);
 assert(!send(0,0)&&!send(0,20)&&(display>>24)==1);
 assert(!send(0,64)&&!st.modified());
 assert(send(0,70)&&st.p.g[0]>0);
 double gain=st.p.g[0];
 assert(send(32,127)&&st.solo==0);
 for(int x:{176,42,127,45,127,59,127,0})m.receive(x);
 assert(!changeFocus('O')&&!m.focused);
 assert(!m.drain(st,display)&&display==Midi::Standby);
 assert(!st.bypass&&!st.has&&st.style==Classic);
 assert(!send(0,127)&&!send(44,127)&&!send(32,0));
 assert(changeFocus('I')&&!changeFocus('I'));
 m.receive(127);
 assert(!m.drain(st,display)&&display==Midi::Mapped&&st.index==0);
 assert(send(32,127)&&st.solo==-1);
 assert(!send(0,126)&&!send(0,110)&&(display>>24)==2);
 assert(!send(0,60)&&st.p.g[0]==gain);
 assert(send(0,59)&&st.p.g[0]<gain);
 assert(!send(16,20)&&!send(16,30)&&st.p.q[0]==1.4);
 assert(!send(16,76)&&send(16,85)&&st.p.q[0]>1.4);
 assert(!changeFocus('O'));
 assert(!send(42,127)&&display==Midi::Standby&&!st.bypass);
 puts("Focus, queued MIDI, CYCLE and pickup PASS");
}
void controls(){
 {
  Midi m;m.src=1;m.setFocus(true);State st;int display=0;
  for(int x:{176,23,65,23,1,224,0,64})m.receive(x);
  assert(!m.drain(st,display)&&display==Midi::Other&&!st.modified());
  m.mode=Midi::Waiting;
  for(int x:{176,46,127})m.receive(x);
  assert(!m.drain(st,display)&&display==Midi::Waiting);
  for(int x:{176,0,32,0,64,44,127,44,0})m.receive(x);
  assert(m.drain(st,display)&&st.index==1&&(display&255)==Midi::Mapped);
  assert(((display>>8)&255)==45);
  for(int x:{176,59,127,59,127,59,0})m.receive(x);
  assert(m.drain(st,display)==4&&st.style==Vintage);
  for(int x:{176,58,127,58,0,42,127,42,0})m.receive(x);
  assert(m.drain(st,display)==5&&st.style==Classic&&st.bypass);
  for(int x:{176,42,127})m.receive(x);
  for(unsigned j=1;j<size(m.events);j++){m.receive(0);m.receive(42);}
  m.receive(42);m.receive(0);m.drain(st,display);
  assert(!m.ctl.down[42]);
  for(int x:{176,42,127,42,0})m.receive(x);
  assert(m.drain(st,display)==1&&st.bypass);
  for(int x:{176,61,127,61,127,61,0,62,127,62,0,62,127,62,0})m.receive(x);
  assert(m.drain(st,display)==1&&st.pan==10);
  for(int x:{176,60,127,60,0})m.receive(x);
  assert(m.drain(st,display)==1&&st.pan==0);
 }
 for(int p=0;p<128;p++)for(int n=0;n<128;n++){
  double v=relative(p,n,.33);
  assert(v>=0&&v<=1&&(p==n?v==.33:p<n?v>.33:v<.33));
  if(p!=n&&(!n||n==127))assert(v==n/127.);
 }
 State s;Control c;
 auto press=[&](int k){assert(c.cc(s,k,127));assert(!c.cc(s,k,127));assert(!c.cc(s,k,0));};
 for(int i=0;i<8;i++){
  assert(!c.cc(s,i,0));assert(!s.p.g[i]);
  for(int n=1;n<=127;n++)c.cc(s,i,n);
  assert(s.p.g[i]==12);c.cc(s,i,126);assert(s.p.g[i]<12);
  c.cc(s,i,0);assert(s.p.g[i]==-12);
  c.cc(s,i+16,64);c.cc(s,i+16,127);assert(abs(s.p.q[i]-4)<1e-10);
  press(64+i);assert(!s.p.g[i]&&s.p.q[i]>3.99);
  c.cc(s,i+16,0);assert(s.p.q[i]==.3);
  press(32+i);assert(s.solo==i);press(32+i);assert(s.solo==-1);
  press(48+i);assert(!(s.p.mask>>i&1));press(48+i);
 }
 press(32);press(33);assert(s.solo==1);
 press(43);assert(s.index==factoryCount-1&&s.solo==-1);
 for(int i=0;i<factoryCount;i++){press(44);assert(s.index==i&&!s.modified());}
 press(44);c.cc(s,0,0);assert(!s.p.g[0]);c.cc(s,0,1);assert(s.modified());
 c=Control();double old=s.p.g[0];c.cc(s,0,88);assert(old==s.p.g[0]);
 assert(!c.cc(s,46,127));
 for(int j=0;j<20;j++)press(61);
 assert(s.pan==-100);
 for(int j=0;j<30;j++)press(62);
 assert(s.pan==100);
 press(60);assert(s.pan==0);
 press(61);
 s.p.manual=-3;press(42);press(32);press(45);assert(s.index==customIndex&&s.bypass);
 press(44);press(41);press(43);assert(s.p.manual==-3&&!s.bypass&&s.solo==-1&&s.pan==-10);
 press(45);assert(s.has==1);
 press(32);press(42);
 State before=s;
 for(int k:{58,59})for(int j=1;j<=StyleCount;j++){
  press(k);
  assert(s.style==(k==59?j:StyleCount-j)%StyleCount);
  State check=s;check.style=before.style;
  assert(!memcmp(&check,&before,sizeof before));
 }
 press(58);assert(s.style==Master);
 press(44);press(43);assert(s.style==Master&&s.index==customIndex);
 Parser parser;int count=0;
 for(int x:{144,41,127,176,0,248,3,0,5,240,41,127,247})parser.byte(x,[&](int k,int n){assert(k==0&&n==3+2*count++);});
 assert(count==2);
 char path[]="/tmp/eq-test.XXXXXX";assert(mkdtemp(path)&&!chdir(path));
 assert(save(s));State read;assert(loadState(read)&&read.index==customIndex&&read.style==Master&&read.pan==-10&&!read.modified());
 Record legacy{};legacy.version=1;legacy.state.p.manual=0;
 legacy.state.has=1;legacy.state.custom.manual=-4;legacy.checksum=legacy.sum();
 assert(([[NSData dataWithBytes:&legacy length:sizeof legacy] writeToFile:@"state" atomically:YES]));
 assert(loadState(read)&&read.p.manual==-6&&read.custom.manual==-4);
 legacy.version=2;legacy.state.style=999;legacy.checksum=legacy.sum();
 assert(([[NSData dataWithBytes:&legacy length:sizeof legacy] writeToFile:@"state" atomically:YES]));
 assert(loadState(read)&&read.style==Classic);
 legacy.version=3;legacy.state=s;legacy.state.index=12;legacy.checksum=legacy.sum();
 assert(([[NSData dataWithBytes:&legacy length:sizeof legacy] writeToFile:@"state" atomically:YES]));
 assert(loadState(read)&&read.index==customIndex&&read.custom.manual==-3&&read.pan==0&&!read.modified());
 read.index=12;read.p=read.original();
 assert(save(read)&&loadState(read)&&string(names[read.index])=="Cinema"&&!read.modified());
 Record prior{};prior.version=4;prior.state.index=12;prior.state.p.manual=-4;
 prior.state.has=1;prior.state.custom.g[3]=3.25;
 copy_n(previousFactory[12],8,prior.state.p.g);
 for(bool edited:{false,true}){
  if(edited)prior.state.p.g[0]=1.25;
  prior.checksum=prior.sum();
  assert(([[NSData dataWithBytes:&prior length:sizeof prior] writeToFile:@"state" atomically:YES]));
  assert(loadState(read)&&read.p.manual==-4&&read.custom.g[3]==3.25);
  assert(read.p.g[0]==(edited?1.25:3)&&read.p.g[1]==(edited?-.5:2));
 }
 read.p.manual=0;assert(save(read)&&loadState(read)&&read.p.manual==0);
 assert([@"bad" writeToFile:@"state" atomically:YES encoding:NSUTF8StringEncoding error:nil]);
 assert(!loadState(read));unlink("state");chdir("/");rmdir(path);
}
void routingTests(){
 using U=UInt32;
 constexpr U usb=kAudioDeviceTransportTypeUSB,internal=kAudioDeviceTransportTypeBuiltIn;
 vector<Sink> available={{7,@"usb",usb},{8,@"built-in",internal}};
 assert(physicalTransport(usb)&&physicalTransport(internal)&&physicalTransport(kAudioDeviceTransportTypeHDMI));
 assert(!physicalTransport(kAudioDeviceTransportTypeAggregate)&&!physicalTransport(kAudioDeviceTransportTypeVirtual));
 assert(findSink(available,8,11,@"usb",true)==8);
 assert(findSink(available,7,11,nil,false)==7);
 assert(findSink(available,11,11,@"usb",true)==7);
 assert(!findSink(available,11,11,nil,false));
 assert(!findSink(available,14,11,@"usb",true));
 available.erase(available.begin());
 assert(findSink(available,11,11,@"usb",true)==8);
 assert(!findSink(available,11,11,@"usb",false));
 assert(!findSink({},11,11,@"usb",true));
 assert(supportedRate(44100)&&supportedRate(96000)&&!supportedRate(16000));
 StereoRoute map;
 assert(!map.map({1},1,2)&&!map.map({2},1,1)&&!map.map({8},0,1));
 assert(map.map({4,2},5,6)&&map.left.stream==2&&map.right.offset==1);
 assert(map.enabled(input,0)&&!map.enabled(input,1)&&!map.enabled(output,0));
 assert(!map.enabled(output,1)&&map.enabled(output,2));
 // Output-only device: the aggregate exposes only BlackHole on input.
 Audio a;a.route.inputs=1;
 float tone[]={.2f,-.4f,.5f,-.6f},loop[4]{},left[2]{},right[2]{},multi[12]{};
 struct Buffers{U n;AudioBuffer b[3];};
 Buffers src{1,{{2,sizeof tone,tone}}},dst{3,{{2,sizeof loop,loop},{1,sizeof left,left},{1,sizeof right,right}}};
 auto render=[&]{
  Audio::render(0,nullptr,(AudioBufferList*)&src,nullptr,(AudioBufferList*)&dst,nullptr,&a);
  assert(!a.bad&&all_of(loop,loop+4,[](float v){return v==0;}));
 };
 assert(a.route.map({1,1},1,2));render();
 assert(left[0]==tone[0]&&right[0]==tone[1]&&left[1]==tone[2]&&right[1]==tone[3]);
 AudioStreamBasicDescription planar{};
 planar.mFormatID=kAudioFormatLinearPCM;
 planar.mFormatFlags=kAudioFormatFlagIsFloat|kAudioFormatFlagIsNonInterleaved;
 planar.mChannelsPerFrame=2;planar.mBytesPerFrame=4;planar.mBitsPerChannel=32;
 assert(a.route.configure({planar},2,1));
 assert(a.route.enabled(output,1)&&!a.route.enabled(output,2));
 render();
 assert(left[0]==tone[1]&&right[0]==tone[0]&&left[1]==tone[3]&&right[1]==tone[2]);
 planar.mBitsPerChannel=24;assert(!a.route.configure({planar},1,2));
 planar.mBitsPerChannel=32;planar.mFormatFlags=kAudioFormatFlagIsFloat;
 assert(!a.route.configure({planar},1,2));
 planar.mBytesPerFrame=8;assert(a.route.configure({planar},1,2));
 dst.n=2;dst.b[1]={6,sizeof multi,multi};
 assert(a.route.map({6},5,3));render();
 for(int i=0;i<12;i++)assert(multi[i]==(i%6==4?tone[i/6*2]:i%6==2?tone[i/6*2+1]:0));
 dst.b[1].mDataByteSize-=4;
 Audio::render(0,nullptr,(AudioBufferList*)&src,nullptr,(AudioBufferList*)&dst,nullptr,&a);
 assert(a.bad);
 puts("Output selection, recovery, isolation and channel mapping PASS");
}
void continuity(){
 DSP a,b;State s;s.p.g[0]=12;s.p.q[0]=4;
 Plan p(s);a.prepare(p);b.prepare(p);
 float x[512],y[512],z[512];
 for(int j=0;j<100;j++){
  for(int k=0;k<512;k++)x[k]=.25*sin(2*M_PI*63*(j*256+k/2)/48000.);
  if(j==80)a.publish(p);
  auto control=_mm_getcsr();
  a.process(x,y,256);b.process(x,z,256);
  assert(!memcmp(y,z,sizeof y)&&control==_mm_getcsr());
 }
 s.bypass=1;a.publish(p);a.prepare(Plan(s,96000));a.process(x,y,256);
 assert(!memcmp(x,y,sizeof y));
 puts("Filter continuity, routing reset and floating point control PASS");
}
void signalTests(){
 NSDictionary* composition=@{@"subdevices":@[
  @{@"uid":@"Scarlett",@"drift":@0},@{@"uid":@"BH",@"drift":@1}]};
 assert(compositionDrift(composition,@"BH")==Drift::Enabled);
 assert(compositionDrift(composition,@"Scarlett")==Drift::Disabled);
 assert(compositionDrift(composition,@"Other")==Drift::Unknown);
 assert(compositionDrift(nil,@"BH")==Drift::Unknown);
 DSP d;State s;float x[2048],y[2048];mt19937 rng(7);
 for(float&a:x)a=float(int32_t(rng()))/2147483648.f;
 d.process(x,y,1024);assert(!memcmp(x,y,sizeof x));
 s.index=4;s.p=s.original();s.bypass=1;s.p.manual=-6;
 d.publish(Plan(s));d.process(x,y,1024);d.process(x,y,1024);assert(!memcmp(x,y,sizeof x));
 x[33]=1.01;d.process(x,y,1024);assert(d.clips>0&&d.peak[1]>1);
 {
  DSP balance;State centered;centered.p.manual=0;
  fill_n(x,2048,.5f);
  balance.prepare(Plan(centered));
  centered.pan=-100;balance.publish(Plan(centered));
  balance.process(x,y,1024);
  assert(y[0]==.5f&&y[1]>.49f&&y[2047]>0);
  balance.process(x,y,1024);
  assert(y[2046]==.5f&&y[2047]==0);
  centered.pan=40;balance.prepare(Plan(centered));balance.process(x,y,1024);
  assert(y[0]==.3f&&y[1]==.5f);
  centered.bypass=1;balance.prepare(Plan(centered));balance.process(x,y,1024);
  assert(!memcmp(x,y,sizeof x));
 }
 s={};assert(s.p.manual==-6);
 for(double gain:{-12.,-3.,0.,.01,1.,3.,6.,12.}){
  s.p.g[1]=gain;Plan fixed(s);
  assert(abs(20*log10(fixed.scale)+6)<.0001);
  assert(abs(fixed.db(125)-gain)<.03&&abs(fixed.db(8000))<.01);
 }
 s.p.g[1]=0;s.p.manual=0;d.publish(Plan(s));
 d.process(x,y,1024);d.process(x,y,1024);d.process(x,y,1024);
 assert(!memcmp(x,y,sizeof x));
 double maxErr=0;
 for(int i=0;i<8;i++){
  s={};s.p.g[i]=9;
  Plan p(s);assert(abs(p.db(hz[i])-9)<.08&&abs(20*log10(p.scale)+6)<.001);
  d.publish(p);fill_n(x,2048,0);d.process(x,y,1024);d.process(x,y,1024);
  double real=0,imag=0;
  for(int j=0;j<16;j++){
   x[0]=!j;d.process(x,y,1024);
   for(int k=0;k<1024;k++){
    assert(!y[2*k+1]);double w=2*M_PI*hz[i]*(1024*j+k)/48000;
    real+=cos(w)*y[2*k];imag-=sin(w)*y[2*k];
   }
  }
  maxErr=max(maxErr,abs(20*log10(hypot(real,imag))-p.db(hz[i])-20*log10(p.scale)));
  s.solo=i;Plan band(s);assert(band.db(hz[i])>band.db(hz[i]*2)+6);
 }
 printf("Impulse max error %.4f dB\n",maxErr);assert(maxErr<.08);
 for(double rate:{44100,48000,88200,96000})for(int i=0;i<factoryCount;i++){
  s={};s.index=i;s.p=s.original();Plan p(s,rate);
  if(string(names[i])=="Cinema"){
   assert(p.db(63)>3&&p.db(125)>2&&abs(p.db(250))<.5);
   assert(p.db(2000)>2&&p.db(4000)>1.5&&abs(p.db(8000))<1&&abs(p.db(16000))<.25);
   if(rate==48000)printf("Cinema 63/125/250/2000/8000/16000 Hz: %.2f %.2f %.2f %.2f %.2f %.2f dB\n",p.db(63),p.db(125),p.db(250),p.db(2000),p.db(8000),p.db(16000));
  }
  double peak=0;
  for(double f=1;f<rate/2;f*=1.0005)peak=max(peak,p.db(f));
  assert(abs(peak-p.maxBoost())<.002&&peak<3.5&&s.p.manual==-6);
 }
 s={};fill_n(s.p.g,8,12);fill_n(s.p.q,8,.3);assert(Plan(s).maxBoost()>30&&abs(20*log10(Plan(s).scale)+6)<.001);
 double phase=0,jump=0,prev=0;
 for(int j=0;j<1500;j++){
  if(j%7==0){s.index=(j/7)%factoryCount;s.p=s.original();d.publish(Plan(s));}
  for(int i=0;i<256;i++){
   phase+=2*M_PI*20*pow(1000.,(j+i/256.)/1500)/48000;
   x[2*i]=x[2*i+1]=.4*sin(phase);
  }
  d.process(x,y,256);
  for(int i=0;i<256;i++){
   assert(isfinite(y[2*i])&&y[2*i]==y[2*i+1]);
   if(j<300)jump=max(jump,abs(y[2*i]-prev));prev=y[2*i];
  }
 }
 assert(jump<.02);
 Analysis fft;View v;DSP clean;clean.visible=true;fill_n(v.spectrum,bins,-100);
 for(int j=0;j<8;j++){
  for(int i=0;i<1024;i++){x[2*i]=.5*sin(2*M_PI*i/64);x[2*i+1]=-x[2*i];}
  clean.process(x,y,1024);
 }
 fft.frame(clean,v);
 int peak=max_element(v.spectrum,v.spectrum+bins)-v.spectrum;
 assert(abs(v.spectrum[peak]+6.02)<.1&&abs(peak-bins*log(750./20)/log(1000))<2);
 for(int k=0;k<bins;k++)assert(!v.spectrumOver(k));
 auto feedTones=[&](float left,float right){
  for(int j=0;j<8;j++){
   for(int i=0;i<1024;i++){
    x[2*i]=left*sin(2*M_PI*i/64);
    x[2*i+1]=right*sin(2*M_PI*i/16);
   }
   clean.process(x,y,1024);
  }
  fft.frame(clean,v);
 };
 feedTones(1.25f,.95f);
 int treble=int(bins*log(3000./20)/log(1000));
 assert(v.spectrumOver(peak)&&!v.spectrumOver(treble));
 for(int style:{Classic,Vintage,Spectrum,Master}){
  v.state.style=style;
  Screen screen;
  for(int columns:{73,80,192}){
   auto lines=screen.draw(v,columns,24,false);
   assert(any_of(lines.begin(),lines.end(),[](const string&line){
    return line.find(red+"CLIP ")!=string::npos&&line.find(red+"!")!=string::npos;
   }));
  }
 }
 feedTones(.5f,1.25f);
 assert(v.spectrumOver(treble)&&v.spectrumOver(peak)); // Brief display hold.
 for(int i=0;i<8;i++)feedTones(.5f,.5f);
 for(int k=0;k<bins;k++)assert(!v.spectrumOver(k));
 fft.frame(clean,v);assert(*max_element(v.spectrum,v.spectrum+bins)==-100);
 Audio a;struct Buffers{UInt32 n;AudioBuffer b[2];};
 float loop[2048];fill_n(loop,2048,1);
 Buffers in{2,{{2,sizeof x,x},{2,0,nullptr}}},out{2,{{2,sizeof loop,loop},{2,sizeof y,y}}};
 Audio::render(0,nullptr,(AudioBufferList*)&in,nullptr,(AudioBufferList*)&out,nullptr,&a);
 assert(!memcmp(x,y,sizeof x)&&all_of(loop,loop+2048,[](float z){return z==0;}));
}
void stress(){
 DSP dsp;Analysis fft;View view;
 dsp.visible=true;
 atomic<bool> done{false};
 thread audio([&]{
  float x[2048],y[2048];mt19937 noise(31);
  for(int i=0;i<1024;i++){
   x[2*i]=.1f*int32_t(noise())/2147483648.f;x[2*i+1]=0;
  }
  for(int i=0;i<30000;i++){
   int n=64<<(i%5);dsp.process(x,y,n);
   for(int k=0;k<n;k++)assert(isfinite(y[k*2])&&y[k*2+1]==0);
  }
  done=true;
 });
 int count=0;
 do{
  auto&s=view.state;
  for(int i=0;i<8;i++){
   s.p.g[i]=(i+count)%2?-12:12;
   s.p.q[i]=count%2?.3:4.;
  }
  s.bypass=count%11==0;s.solo=count%13==0?0:-1;
  dsp.publish(Plan(s));fft.frame(dsp,view);count++;
 }while(!done);
 audio.join();assert(dsp.ticks==30000);
 printf("Concurrent stress %d updates, 30000 blocks PASS\n",count);
}
void layout(){
 setlocale(LC_ALL,"en_US.UTF-8");
 View v;v.midi=1;v.state.index=7;v.saved=v.clip=1;v.state.solo=1;
 Screen ui;
 v.midi=Midi::Standby;
 assert(ui.draw(v,80,24,false)[0].find("MIDI standby")!=string::npos);
 v.midi=Midi::Mapped|(1<<8)|(12<<16)|(1<<24);
 assert(ui.draw(v,80,24,false)[0].find("CC 0 = 12")!=string::npos);
 v.midi=1;
 v.protocolVersion=0;
 auto old=ui.draw(v,80,24,false);
 assert(any_of(old.begin(),old.end(),[](auto&line){return line.find("Old engine")!=string::npos;}));
 v.protocolVersion=4;
 v.status[0]=0;v.midi=4|(24<<8)|(127<<16);v.unverifiedClock=true;
 v.state.pan=-100;
 for(int style=0;style<StyleCount;style++){
  v.state.style=style;
  auto lines=ui.draw(v,80,24,false);
  assert(lines.front().find(styles[style])!=string::npos);
  assert(any_of(lines.begin(),lines.end(),[](auto&line){return line.find("CLIP")!=string::npos;}));
  assert(any_of(lines.begin(),lines.end(),[](auto&line){return line.find("Pan L100%")!=string::npos;}));
  if(style==Compact)assert(lines.size()==6);
  if(style==Master){
   assert(lines.size()==24&&lines[2].find("L VU")!=string::npos&&lines[2].find("R VU")!=string::npos);
   assert(lines[9].find("CREST")!=string::npos&&lines[10].find("HEADROOM")!=string::npos);
   assert(lines[16].find("FFT")!=string::npos&&lines[16].find("EQ")!=string::npos);
   assert(lines[17].find("8000")!=string::npos);
  }
 }
 // Classic at 80x24 uses six spectrum rows and seven slider rows.
 View flat;Screen classic;
 auto base=classic.draw(flat,80,24,false);
 assert(base.size()==24&&base[8].find("20k")!=string::npos);
 assert(base[10].find("+12")!=string::npos&&base[13].find("   0 ")!=string::npos);
 assert(base[16].find("-12")!=string::npos&&base[13].find("⠰⠶⠆")!=string::npos);
 string previous;
 for(int k=0;k<=48;k++){
  string thumb;
  for(int j=0;j<7;j++)thumb+=classicFader(-12+k*.5,j,7,9);
  assert(thumb!=previous);previous=thumb;
 }
 flat.state.style=Studio;
 auto detailed=classic.draw(flat,80,24,false);
 assert(detailed[3].find("  12 ")!=string::npos);
 DSP meter;Analysis analyzer;meter.visible=true;
 float in[512],out[512];
 for(int i=0;i<256;i++){in[2*i]=.125f;in[2*i+1]=.25f;}
 v.state.style=Analog;
 meter.process(in,out,256);analyzer.frame(meter,v);
 assert(abs(v.levels[0]+18.062)<.01&&abs(v.levels[1]+12.041)<.01&&!analyzer.hadFFT);
 v.state.style=Master;
 meter.process(in,out,256);analyzer.frame(meter,v);
 assert(analyzer.hadFFT&&abs(v.levels[0]+18.062)<.01&&abs(v.levels[1]+12.041)<.01);
 assert(abs(v.readings.correlation-1)<1e-5&&abs(v.readings.balance-.6)<1e-5);
 assert(abs(v.readings.headroom()-12.041)<.01);
 for(int scenario=0;scenario<5;scenario++){
  analyzer.detach();
  for(int i=0;i<256;i++){
   float x=.5f*sin(2*M_PI*i/32);
   in[2*i]=scenario==4?0:x;
   in[2*i+1]=scenario==0?x:scenario==1?-x:scenario==2?.5f*cos(2*M_PI*i/32):0;
  }
  meter.process(in,out,256);analyzer.frame(meter,v);
  auto&m=v.readings;
  if(scenario<3){
   assert(abs(m.correlation-(scenario==0?1:scenario==1?-1:0))<.0001);
   assert(abs(m.peak[0]-v.levels[0]-3.0103)<.001);
   assert(abs(m.headroom()-6.0206)<.001&&abs(m.balance)<.0001);
  }else assert(m.correlation>1&&m.balance==(scenario==3?-1:0));
 }
 MasterWindow history;StereoBlock pulse;pulse.add({1.25f,0});
 history.push(pulse,v);
 for(int j=0;j<5;j++)history.push({},v);
 assert(v.readings.headroom()<0);
 history.push({},v);assert(v.readings.headroom()==100);
 v.readings={ {-99.9,-99.9},-1,-.5 };
 v.levels[0]=v.levels[1]=-100;
 assert(!samplesNeeded(Minimal)&&!samplesNeeded(Studio)&&!samplesNeeded(Compact));
 for(v.state.style=0;v.state.style<StyleCount;v.state.style++)for(int w:{10,57,72,73,80,91,128,200,240})for(int h=1;h<82;h+=3)for(bool help:{false,true}){
  auto lines=ui.draw(v,w,h,help);assert(lines.size()<=unsigned(h));
  for(auto&s:lines){
   int width=0;
   for(unsigned i=0;i<s.size();i++){
    if(s[i]==27){while(s[i]!='m')i++;continue;}
    if((s[i]&192)!=128)width++;
   }
   if(width>=w)fprintf(stderr,"Overflow %s, %d x %d, %d cells: %s\n",styles[v.state.style],w,h,width,s.c_str());
   assert(width<w);
  }
 }
}
void bench(int mode){
 DSP dsp;Analysis fft;View v;Screen screen;Control ctl;
 v.state.index=4;v.state.p=v.state.original();v.state.bypass=mode==1;
 dsp.publish(Plan(v.state));dsp.visible=mode>=3;
 float x[512],y[512];for(int i=0;i<512;i++)x[i]=.15*sin(i);
 int frames=0,blocks=0;double maxTime=0;
 auto start=clock();
 for(int j=0;j<18750;j++)@autoreleasepool{
  if(mode==4){
   ctl.cc(v.state,j%8,j/8%128);dsp.publish(Plan(v.state));
  }
  if(mode){
   auto t=clock();dsp.process(x,y,256);maxTime=max(maxTime,double(clock()-t));blocks+=dsp.ticks.load()>0;
  }
  if(mode>=3&&j*256>=2400*frames){fft.frame(dsp,v);screen.draw(v,100,32,false);frames++;}
 }
 double seconds=double(clock()-start)/CLOCKS_PER_SEC;
 rusage usage{};getrusage(RUSAGE_SELF,&usage);
 printf("mode %d, CPU %.3f%% core equivalent, peak RSS %.1f MiB, blocks %d max %.2f ms\n",mode,seconds,usage.ru_maxrss/1048576.,blocks,maxTime*1000/CLOCKS_PER_SEC);
}
int main(int argc,char**argv){@autoreleasepool{
 if(argc==2&&string(argv[1])=="--terminal"){
  Terminal terminal;Screen screen;View v;
  for(int i=0;i<StyleCount;i++){
   v.state.style=i;
   terminal.paint(screen,v,false);
  }
 }else if(argc==2&&string(argv[1])=="--views"){
  View v;v.state.index=4;v.state.p=v.state.original();v.midi=2;v.bits=24;v.setOutput("USB Stereo",256);
  v.levels[0]=-20;v.levels[1]=-16;v.readings={{-5.2,-3.1},.82,.3};
  for(int i=0;i<bins;i++)v.spectrum[i]=-48+16*sin(.15*i)+10*cos(.34*i);
  Screen screen;
  for(int i=0;i<StyleCount;i++){
   v.state.style=i;
   Lines frame;
   for(int t=0;t<10;t++)frame=screen.draw(v,80,24,false);
   for(auto&line:frame)puts(line.c_str());
   puts("\f");
  }
 }else if(argc>1)bench(atoi(argv[1]));
 else{focusTests();controls();routingTests();continuity();signalTests();stress();layout();puts("PASS");}
}}
