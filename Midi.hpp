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
 enum Mode {Offline, Waiting, Mapped, Other, Knob};
 Mode mode=Waiting;
 int lastCC=-1,lastValue=0;
 void receive(int x){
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
    count=0;ctl=Control();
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
 void resetInput(){
  lock_guard<mutex> g(lock);
  parser={};ctl=Control();count=0;mode=Waiting;lastCC=-1;
 }
 bool scan(bool show=false){
  if(!init())return false;
  auto e=endpoint(false,show),d=endpoint(true,show);
  bool changed=d!=dst;dst=d;
  if(e==src)return changed;
  if(src)MIDIPortDisconnectSource(in,src);
  {lock_guard<mutex> g(lock);src=e;}
  resetInput();
  if(e&&MIDIPortConnectSource(in,e,(void*)uintptr_t(e))){lock_guard<mutex> g(lock);src=0;}
  return true;
 }
 int drain(State&s,int&display){
  lock_guard<mutex> g(lock);int action=0;
  display=src?int(mode):int(Offline);
  if(src&&lastCC>=0)display|=((lastCC+1)<<8)|(lastValue<<16);
  for(unsigned i=0;i<count;i++)action|=ctl.cc(s,events[i].c,events[i].n);
  count=0;return action;
 }
 void leds(const State&s){
  if(!dst||!out)return;
  MIDIPacketList list{};auto p=MIDIPacketListInit(&list);
  Byte data[48];int n=0;
  for(int base:{32,48})for(int i=0;i<8;i++){
   data[n++]=176;data[n++]=base+i;data[n++]=(base==32?s.solo==i:!(s.p.mask>>i&1))?127:0;
  }
  if(MIDIPacketListAdd(&list,sizeof list,p,0,n,data))MIDISend(out,dst,&list);
 }
 ~Midi(){if(client)MIDIClientDispose(client);}
};
