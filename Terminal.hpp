#pragma once
#include "DSP.hpp"
#include <string>
#include <vector>
#include <termios.h>
#include <sys/ioctl.h>
#include <poll.h>
#include <unistd.h>
using Lines=vector<string>;
const string green="\033[32m",bright="\033[92m",grey="\033[90m",yellow="\033[93m",red="\033[91m";
template<class...T>string fmt(const char*f,T...v){
 char b[256];snprintf(b,sizeof b,f,v...);return b;
}
string center(string s,int w){
 int n=max(0,w-int(s.size()));return string(n/2,' ')+s+string(n-n/2,' ');
}
const char* bar[]={" ","▁","▂","▃","▄","▅","▆","▇","█"};
// Half-dot steps on a four-dot grid preserve eight positions per row.
// The center and edges share the same axis as the rail.
string classicFader(double gain,int row,int height,int width){
 int center=3+lround((12-gain)*(height-1)*8/24);
 int pad=(width-5)/2;
 string wing=row==height/2?"─":" ";
 string line=string(pad,' ')+wing;
 constexpr unsigned left[]={1,2,4,64},right[]={8,16,32,128};
 unsigned l=0,r=0;
 for(int dot=0;dot<4;dot++){
  if(abs(row*8+2*dot-center)<=2){l|=left[dot];r|=right[dot];}
 }
 if(!l)line+=row==height/2?"─┼─":" │ ";
 else for(unsigned mask:{r,l|r,l}){
  line+=char(0xe2);line+=char(0xa0|(mask>>6));line+=char(0x80|(mask&63));
 }
 return line+wing+string(width-5-pad,' ');
}
#include "Meters.hpp"
struct Screen {
 Needles needles;
 int previousStyle=-1,previousWidth=0;
 float peaks[bins]{};
 int life[bins]{};
 Plan curve{};double peakGain=0;
 State last;double rate=0;int width=0;
 vector<float> response;
 float held[2]{-90,-90};int hold[2]{};
 Lines draw(const View&v,int cols,int rows,bool help){
  Lines a;int w=min(192,cols-1);
  const auto&s=v.state;auto&p=s.p;
  int style=s.style;
  bool master=style==Master,rails=style==Classic||master;
  bool compact=style==Compact,vintage=style==Vintage,studio=style==Studio;
  int minWidth=compact?56:72,minRows=compact?6:style==Minimal?12:style==Spectrum?10:style==Analog?16:24;
  if(w<minWidth||rows<minRows){
   if(cols>1&&rows>0)a.push_back(yellow+fmt("Resize to %d x %d",minWidth+1,minRows).substr(0,cols-1));
   return a;
  }
  if(previousStyle!=style||previousWidth!=w){
   previousWidth=w;
   previousStyle=style;needles={};fill_n(held,2,-100);fill_n(hold,2,0);
   fill_n(peaks,bins,-100);fill_n(life,bins,0);
  }
  rows=min(80,rows);
  string accent=style==Analog?amber:studio?cyan:vintage?cyan:bright;
  string state=v.status[0]?red+"NO AUDIO":s.bypass?yellow+"BYPASS":bright+"EQ ACTIVE";
  string preset=accent+names[s.index]+(s.modified()?"*":"")+(v.saved?"   Custom saved":"")+(v.clip?red+"   CLIP":"");
  string pan=cyan+(s.pan?fmt("Pan %c%d%%",s.pan<0?'L':'R',abs(s.pan)):string("Pan C"));
  int mode=v.midi&255,cc=((v.midi>>8)&255)-1;
  string midi=yellow+"MIDI offline";
  if(mode==5)midi=grey+"MIDI standby";
  if(mode==1)midi=yellow+"nanoKONTROL2 / move a fader";
  if(mode==3)midi=yellow+"Korg: reconnect with SET + CYCLE";
  if(mode==2||mode==4){
   midi=(mode==2?green:yellow)+"nanoKONTROL2";
   if(cc>=0)midi+=fmt(" CC %d = %d",cc,(v.midi>>16)&127);
   int pickup=v.midi>>24;
   if(pickup)midi+=yellow+string(pickup==1?" Pick ↑":" Pick ↓");
   else if(mode==4)midi+=" / fader?";
  }
  if(compact){
   a.push_back(accent+"Compact  "+state+"  "+preset);
   a.push_back(pan+"  "+(v.status[0]?red+string(v.status).substr(0,w-12):
    green+fmt("Preamp %+.1f dB  %.0f Hz  ",p.manual,v.rate)+(mode==5?"MIDI standby":mode?"MIDI":"MIDI offline")));
  }else{
   a.push_back(accent+"macOS EQ  "+styles[style]+"  "+state+"  "+midi);
   if(style!=Spectrum||v.status[0]){
    a.push_back(v.status[0]?red+v.status:green+(v.status[1]?string(v.status+1):"Stereo output")+fmt("  %.0f Hz  %u frames",v.rate,v.actualFrames())+(v.bits?fmt("  %d bit",v.bits):""));
    if(!v.status[0]&&v.unverifiedClock)a.back()+=yellow+"  Drift ?";
   }
  }
  int sh=0,ch=0,fh=0;
  if(style==Classic){
   // Keep zero on a dedicated row and split the usable space evenly.
   fh=((rows-11)/2)|1;
   sh=rows-11-fh;
  }
  if(vintage){sh=(rows-11)*3/5;fh=rows-11-sh;}
  if(style==Spectrum)sh=rows-int(a.size())-2;
  if(style==Minimal)fh=rows-8;
  if(studio)ch=rows-12;
  int n=w-5;
  if(master){
   // The FFT and response share a row, with the same logarithmic scale.
   int extra=rows-24;
   fh=3+2*(extra/6);
   ch=sh=5+extra/3;
   int dialRows=rows-9-fh-ch;
   needles.draw(a,v,w,dialRows,true);
   a.push_back(stereoLine(v.readings,w));
   n=(w-2)/2-5;
  }
  size_t graphStart=a.size();
  if((rails||studio)&&(rate!=v.rate||width!=w||memcmp(&last,&s,sizeof s))){
   rate=v.rate;width=w;last=s;curve=Plan(s,rate);if(!master)peakGain=curve.maxBoost()+p.manual;
   response.resize(n);
   if(studio||master)for(int i=0;i<n;i++)response[i]=curve.db(20*pow(1000.,double(i)/(n-1)));
  }
  if(spectrumNeeded(style)){
   int step=vintage?3:1;
   bool floatPeaks=vintage||style==Spectrum;
   float db[bins];
   bool over[bins]{},hasOver=false;
   for(int i=0;i<n;i+=step){
    db[i]=-100;
    for(int k=i*bins/n;k<min(i+step,n)*bins/n;k++){
     db[i]=max(db[i],v.spectrum[k]);
     over[i]|=v.spectrumOver(k);
    }
    hasOver|=over[i];
    if(floatPeaks){
     if(db[i]>=peaks[i]){peaks[i]=db[i];life[i]=13;}
     else if(life[i]>0)life[i]--;
     else peaks[i]=max(db[i],peaks[i]-1.2f);
    }
   }
  for(int j=sh-1;j>=0;j--){
   const string& ink=vintage?(j>=sh*.9?red:j>=sh*.68?yellow:bright):green;
   string line=(j==sh-1&&hasOver?red+"CLIP ":grey+
    (j==sh-1?string(" dB  "):fmt("%3d  ",int(round(-72.*(sh-1-j)/(sh-1))))))+ink;
   for(int i=0;i<n;i+=step){
    int b=clamp(int(round((db[i]+72)*sh/9))-8*j,0,8);
    bool cap=floatPeaks&&peaks[i]>-72&&j==clamp(int((peaks[i]+72)*sh/72),0,sh-1);
    if(j==sh-1&&over[i]){
     line+=red+"!"+ink+string(min(step,n-i)-1,' ');
    }else if(vintage){
     int span=min(3,n-i);
     for(int k=0;k<span;k++)line+=k==2?" ":cap?"▀":b?"▪":" ";
    }else if(cap)line+=bright+"▔"+green;
    else line+=bar[b];
   }
   a.push_back(line);
  }
  }
  if(spectrumNeeded(style)||studio){
  string axis(n,' ');
  for(int f:{20,50,100,200,500,1000,2000,5000,10000,20000}){
   if(n<56&&(f==50||f==200||f==5000))continue;
   if(n<40&&(f==500||f==10000))continue;
   string t=f>=1000?to_string(f/1000)+"k":to_string(f);
   int x=clamp(int(round(log(f/20.)/log(1000.)*(n-1))-t.size()*.5),0,n-int(t.size()));
   axis.replace(x,t.size(),t);
  }
  if(master)a.push_back(green+"FFT  "+axis+"  "+cyan+"EQ   "+axis);
  else a.push_back(grey+" Hz  "+axis);
  }
  if(studio||master){
  int mid=ch/2;
  double span=12;
  for(float y:response)span=max(span,ceil(abs(y)/6.)*6);
  if(s.solo>=0)span=24;
  for(int j=0;j<ch;j++){
   string line=grey+fmt("%4d ",int(round((mid-j)*span/(j<=mid?mid:ch-1-mid))));
   for(float y:response){
    double u=mid+.5-y*(y>=0?mid:ch-1-mid)/span;
    int row=clamp(int(floor(u)),0,ch-1);
    if(row==j)line+=accent+bar[clamp(int((j+1-u)*8),1,8)]+grey;
    else line+=j==mid?"─":" ";
   }
   if(master)a[graphStart+j]+="  "+line;
   else a.push_back(line);
  }
  }
  if(master)n=w-5;
  if(style==Analog)needles.draw(a,v,w,rows-7);
  if(rails||vintage||style==Minimal||studio||compact){
  int col=rails?n/8:w/8;
  for(int j=-1;j<fh+3;j++){
   if((studio||compact)&&j>=0&&j<fh)continue;
   if((compact&&j>fh)||(master&&j>fh+1))break;
   string line;
   if(rails){
    line=grey+(j==-1?string(" Hz  "):j==0?" +12 ":j==fh/2?"   0 ":j==fh-1?" -12 ":j==fh?" dB  ":"     ");
   }
   for(int i=0;i<8;i++){
    bool on=p.mask>>i&1,solo=s.solo==i;
    line+=solo?yellow:on?accent:grey;
    int cell=rails?((i+1)*n/8-i*n/8):col;
    if(rails&&j>=0&&j<fh){
     line+=classicFader(p.g[i],j,fh,cell);
     continue;
    }
    string text;
    if(j==-1)text=to_string(hz[i])+((compact||master)&&solo?" S":"");
    else if(j==fh)text=compact&&!on?"OFF":fmt(studio?"%+.2f":"%+.1f",p.g[i]);
    else if(j==fh+1)text=master&&!on?"OFF":fmt("Q %.2f",p.q[i]);
    else if(j==fh+2)text=string(on?"ON":"OFF")+(solo?" S":"");
    else text=j==round((12-p.g[i])*(fh-1)/24)?(vintage?"[###]":"[===]"):j==fh/2?"-|-":vintage?" : ":" | ";
    line+=center(text,cell);
   }
   a.push_back(line);
  }
  }
  if(master){
   a.push_back(preset+"  "+pan+green+fmt("  Preamp %+.1f dB",p.manual)+grey+"  0 VU=-18");
  }else if(!compact)a.push_back(preset+"   "+pan);
  if(!master&&!compact&&style!=Spectrum){
  string preamp=green+fmt("Fixed preamp %+.1f dB",p.manual);
  if(s.bypass)preamp+=yellow+"   BYPASSED";
  else if((style==Classic||studio)&&s.solo<0)preamp+=(peakGain>.05?yellow:green)+fmt("   Max EQ + preamp %+.1f dB",peakGain);
  if(v.protocolVersion<3)preamp=yellow+"Old engine: press Ctrl+C and run eq again";
  a.push_back(preamp);
  }
  if(studio){
   string scale(w-16,' ');
   for(int db:{-60,-36,-18,-12,-9,-6,-3,0}){
    string tag=to_string(db);
    int x=round((db<-12?(db+60)/96.:1+db/24.)*(w-17));
    scale.replace(clamp(x-int(tag.size())/2,0,w-16-int(tag.size())),tag.size(),tag);
   }
   a.push_back(grey+"  "+scale+"    dBFS");
  }
  if(style==Classic||vintage||studio||compact)
  for(int i=0;i<2;i++){
   float level=v.levels[i];
   if(level>=held[i]){held[i]=level;hold[i]=18;}
   else if(hold[i]>0)hold[i]--;
   else held[i]=max(level,held[i]-1.5f);
   string line=bright+(i?string("R "):string("L "));
   for(int k=0;k<w-16;k++){
    double t=double(k+1)/(w-16);
    double db=studio?(t<=.5?-60+96*t:-24+24*t):-60+60*t;
    if(k==0)line+=green;
    if(db>=-6&&db-60./(w-16)<-6)line+=yellow;
    if(db>=0)line+=red;
    line+=db<=level?(vintage?"▪":"█"):abs(db-held[i])<(studio&&db>=-12?12.:30.)/(w-16)?"│":" ";
   }
   a.push_back(line+bright+fmt(" %6.1f dBFS",level));
  }
  if(help){
   const char*h[]={"Keyboard  +/- preamp   H help   Q detach   ^C quit",
     "TRACK < >  view    REW / FF  preset    REC save Custom",
     "Fader gain   Knob Q   S solo   M mute   R reset",
     "MARKER < >  pan    SET center    PLAY EQ    STOP bypass"};
   for(int i=0;i<4;i++)a[2+i]=yellow+h[i];
  }
  return a;
 }
};
// CSI I / CSI O may arrive one byte at a time, including between screen frames.
struct TerminalFocus {
 int prefix=0;
 bool active=false,reported=false;
 NSAppleScript* query=nil;
 long long nextCheck=0;

 bool event(char key){
  if(key==27){prefix=1;return false;}
  if(prefix==1&&key=='['){prefix=2;return false;}
  bool focus=prefix==2&&(key=='I'||key=='O');
  prefix=0;
  if(focus){reported=true;active=key=='I';}
  return focus;
 }
 // Some terminals report only transitions. Until the first event, verify
 // the exact Apple Terminal tab, including when EQ was launched by --watch.
 bool current(long long now,bool connected){
  if(reported)return active;
  if(!connected){active=false;nextCheck=0;return false;}
  if(now<nextCheck)return active;
  nextCheck=now+200;
  const char* program=getenv("TERM_PROGRAM");
  const char* device=ttyname(STDIN_FILENO);
  if(!program||strcmp(program,"Apple_Terminal")||!device)return false;
  if(!query)query=[[NSAppleScript alloc] initWithSource:
   @"with timeout of 1 second\n"
    " tell application \"/System/Applications/Utilities/Terminal.app\"\n"
    "  if not frontmost then return \"\"\n"
    "  if (count of windows) is 0 then return \"\"\n"
    "  if miniaturized of front window then return \"\"\n"
    "  return tty of selected tab of front window\n"
    " end tell\n"
    "end timeout"];
  NSString* expected=[NSString stringWithUTF8String:device];
  NSAppleEventDescriptor* tab=[query executeAndReturnError:nil];
  active=[tab.stringValue isEqualToString:expected];
  if(!tab)nextCheck=now+5000;
  return active;
 }
};
struct Terminal {
 termios old{};Lines previous;int x=0,y=0;
 Terminal(){
  // Resize once on entry, never when switching views or after a manual resize.
  winsize initial{};
  if(!ioctl(1,TIOCGWINSZ,&initial)&&(initial.ws_col!=80||initial.ws_row!=24)
     &&!getenv("TMUX")&&!getenv("STY")){
   printf("\033[8;24;80t");fflush(stdout);
  }
  tcgetattr(0,&old);auto t=old;t.c_lflag&=~(ECHO|ICANON|ISIG);t.c_iflag&=~IXON;t.c_cc[VMIN]=1;t.c_cc[VTIME]=0;
  tcsetattr(0,TCSANOW,&t);printf("\033[?1049h\033[?1004h\033[?25l\033[40m\033[2J");fflush(stdout);
 }
 ~Terminal(){
  tcsetattr(0,TCSANOW,&old);printf("\033[?1004l\033[0m\033[?25h\033[?1049l");fflush(stdout);
 }
 void paint(Screen&screen,const View&v,bool help){
  winsize ws{};ioctl(1,TIOCGWINSZ,&ws);
  string diff;
  if(x!=ws.ws_col||y!=ws.ws_row){previous.clear();diff="\033[2J";x=ws.ws_col;y=ws.ws_row;}
  auto lines=screen.draw(v,x,y,help);
  for(unsigned i=0;i<lines.size();i++)if(i>=previous.size()||previous[i]!=lines[i])
   diff+=fmt("\033[%u;1H",i+1)+lines[i]+"\033[K";
  for(size_t i=lines.size();i<previous.size();i++)diff+=fmt("\033[%u;1H\033[2K",unsigned(i+1));
  previous=std::move(lines);fwrite(diff.data(),1,diff.size(),stdout);fflush(stdout);
 }
};
