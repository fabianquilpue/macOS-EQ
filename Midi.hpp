#pragma once
#import <CoreMIDI/CoreMIDI.h>
#include <mutex>
#include "Model.hpp"
struct Parser {
 int status=0,key=-1;
 template<class F>void byte(int x,F send){
  if(x>=248)return;
  if(x&128){status=x;key=-1;}
  else if((status&240)==176){
   if(key<0)key=x;
   else{send(key,x);key=-1;}
  }
 }
};
struct Midi {
 MIDIClientRef client=0;MIDIPortRef in=0,out=0;MIDIEndpointRef src=0,dst=0;
 mutex lock;Parser parser;Control ctl;
 struct Event{int c,n;} events[4096];unsigned count=0;
 // DAW modes also send CC 16–23 from encoders. Those alone do not
 // establish that the faders and transport use the factory map.
 enum Mode {Offline, Waiting, Mapped, Other, Knob, Standby};
 bool focused=false;
 bool pickedUp[24]{};
 int pickupDirection=0;
 Mode mode=Waiting;
 int lastCC=-1,lastValue=0;
 void receive(int x){
  if(!focused)return;
  int type=x&0xf0;
  if(type==0x80||type==0x90||type==0xe0){
   mode=Other;count=0;lastCC=-1;
  }
  parser.byte(x,[&](int c,int n){
   if(mode==Other)return;
   bool knob=c>=16&&c<=23;
   if(!(c<8||knob||(c>=58&&c<=62)||(c>=32&&c<=39)||(c>=41&&c<=45)||
        (c>=48&&c<=55)||(c>=64&&c<=71)))return;
   if(!knob)mode=Mapped;
   else if(mode==Waiting)mode=Knob;
   lastCC=c;lastValue=n;
   if(count==size(events)){
    // A dropped button-up must never latch a key. Re-anchor analog inputs
    // and keep the newest complete CC when the producer outruns the UI.
    count=0;ctl=Control();fill_n(pickedUp,24,false);
   }
   events[count++]={c,n};
  });
 }
 static void read(const MIDIPacketList*l,void*ctx,void*conn){
  Midi&m=*(Midi*)ctx;lock_guard<mutex> guard(m.lock);
  if(uintptr_t(conn)!=m.src)return;
  auto p=l->packet;
  for(unsigned i=0;i<l->numPackets;i++,p=MIDIPacketNext(p)){
   for(int j=0;j<p->length;j++)m.receive(p->data[j]);
  }
 }
 bool init(){
  if(!client&&MIDIClientCreate(CFSTR("macOS EQ"),nullptr,nullptr,&client))return false;
  if(!in&&MIDIInputPortCreate(client,CFSTR("CC"),read,this,&in))return false;
  if(!out)MIDIOutputPortCreate(client,CFSTR("LED"),&out);
  return true;
 }
 static MIDIEndpointRef endpoint(bool destination,bool show){
  MIDIEndpointRef found=0;
  for(unsigned i=0;i<(destination?MIDIGetNumberOfDestinations():MIDIGetNumberOfSources());i++){
   auto e=destination?MIDIGetDestination(i):MIDIGetSource(i);
   CFStringRef text=nullptr;SInt32 offline=0;
   MIDIObjectGetStringProperty(e,kMIDIPropertyDisplayName,&text);
   NSString*n=CFBridgingRelease(text);
   MIDIObjectGetIntegerProperty(e,kMIDIPropertyOffline,&offline);
   if(show)printf("MIDI %s: %s\n",destination?"out":"in",n.UTF8String);
   if(!offline&&[n localizedCaseInsensitiveContainsString:@"nanoKONTROL2"])found=e;
  }
  return found;
 }
 void clearInput(){
  parser={};ctl=Control();count=0;lastCC=-1;
  fill_n(pickedUp,24,false);pickupDirection=0;
 }
 bool setFocus(bool active){
  if(active==focused)return false;
  lock_guard<mutex> g(lock);
  focused=active;
  clearInput();
  return active;
 }
 // Re-anchor at the saved gain or logarithmic Q before applying relative motion.
 int apply(State&s,Event e){
  int c=e.c,i=c&7;
  bool analog=c<8||(c>=16&&c<24);
  if(analog&&!pickedUp[c]){
   double value=c<8?(s.p.g[i]+12)/24:log(s.p.q[i]/.3)/log(4/.3);
   int target=lround(value*127);
   int previous=ctl.pos[c];
   ctl.pos[c]=e.n;
   bool crossed=previous>=0&&(previous-target)*(e.n-target)<=0;
   pickedUp[c]=crossed||abs(e.n-target)<=1;
   pickupDirection=pickedUp[c]?0:(e.n<target?1:2);
   return 0;
  }
  pickupDirection=0;
  return ctl.cc(s,c,e.n);
 }
 bool scan(bool show=false){
  if(!init())return false;
  auto e=endpoint(false,show),d=endpoint(true,show);
  bool changed=d!=dst;dst=d;
  if(e==src)return changed;
  if(src)MIDIPortDisconnectSource(in,src);
  {
   lock_guard<mutex> g(lock);
   src=e;mode=Waiting;
   clearInput();
  }
  if(e&&MIDIPortConnectSource(in,e,(void*)uintptr_t(e))){lock_guard<mutex> g(lock);src=0;}
  return true;
 }
 int drain(State&s,int&display){
  lock_guard<mutex> g(lock);int action=0;
  display=!src?Offline:focused?mode:Standby;
  for(unsigned i=0;i<count;i++)action|=apply(s,events[i]);
  if(src&&lastCC>=0)display|=((lastCC+1)<<8)|(lastValue<<16)|(pickupDirection<<24);
  count=0;return action;
 }
 void leds(const State&s){
  if(!focused||!dst||!out)return;
  MIDIPacketList list{};auto p=MIDIPacketListInit(&list);
  Byte data[48];int n=0;
  for(int base:{32,48})for(int i=0;i<8;i++){
   data[n++]=176;data[n++]=base+i;data[n++]=(base==32?s.solo==i:!(s.p.mask>>i&1))?127:0;
  }
  if(MIDIPacketListAdd(&list,sizeof list,p,0,n,data))MIDISend(out,dst,&list);
 }
 ~Midi(){if(client)MIDIClientDispose(client);}
};
