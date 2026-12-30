#pragma once
#import <Foundation/Foundation.h>
#import <CoreAudio/CoreAudio.h>
#include "DSP.hpp"
#include <vector>
#include <unistd.h>
using ID=AudioObjectID;
using Key=AudioObjectPropertySelector;
constexpr UInt32 sys=kAudioObjectSystemObject,def=kAudioHardwarePropertyDefaultOutputDevice;
constexpr UInt32 input=kAudioDevicePropertyScopeInput,output=kAudioDevicePropertyScopeOutput;
constexpr UInt32 rateKey=kAudioDevicePropertyNominalSampleRate,sizeKey=kAudioDevicePropertyBufferFrameSize;
constexpr UInt32 globalScope=kAudioObjectPropertyScopeGlobal;
template<class T>T get(ID id,Key key,UInt32 scope=globalScope){
 AudioObjectPropertyAddress a{key,scope,0};T v{};UInt32 n=sizeof v;
 if(!id||AudioObjectGetPropertyData(id,&a,0,nullptr,&n,&v))return {};
 return v;
}
template<class T>bool put(ID id,Key key,T v){
 AudioObjectPropertyAddress a{key,globalScope,0};
 return !AudioObjectSetPropertyData(id,&a,0,nullptr,sizeof v,&v);
}
vector<ID> ids(ID id=sys,Key key=kAudioHardwarePropertyDevices,UInt32 scope=globalScope,AudioClassID filter=0){
 AudioObjectPropertyAddress a{key,scope,0};UInt32 n=0;
 UInt32 qsize=filter?sizeof filter:0;
 const void* qualifier=filter?&filter:nullptr;
 if(AudioObjectGetPropertyDataSize(id,&a,qsize,qualifier,&n)||!n)return {};
 vector<ID> v(n/sizeof(ID));
 if(AudioObjectGetPropertyData(id,&a,qsize,qualifier,&n,v.data()))return {};
 v.resize(n/sizeof(ID));return v;
}
NSString* label(ID id,Key key=kAudioObjectPropertyName){
 return CFBridgingRelease(get<CFStringRef>(id,key));
}
NSString* uid(ID id){return label(id,kAudioDevicePropertyDeviceUID);}
enum class Drift { Unknown, Disabled, Enabled };

Drift compositionDrift(NSDictionary* configuration,NSString* target){
 for(id entry in configuration[@"subdevices"]){
  if(![entry isKindOfClass:NSDictionary.class]||![entry[@"uid"] isEqual:target])continue;
  id value=entry[@"drift"];
  if([value isKindOfClass:NSNumber.class])
   return [value boolValue]?Drift::Enabled:Drift::Disabled;
 }
 return Drift::Unknown;
}

// The active list identifies devices. Drift is a property of the aggregate's
// owned AudioSubDevice objects, not of the underlying AudioDevice objects.
Drift configureDrift(ID aggregate,NSString* target){
 constexpr Key key=kAudioSubDevicePropertyDriftCompensation;
 AudioObjectPropertyAddress address{key,globalScope,0};
 for(ID sub:ids(aggregate,kAudioObjectPropertyOwnedObjects,globalScope,kAudioSubDeviceClassID)){
  if(![uid(sub) isEqual:target])continue;
  UInt32 value=0,size=sizeof value;
  if(AudioObjectGetPropertyData(sub,&address,0,nullptr,&size,&value))continue;
  if(value)return Drift::Enabled;
  if(!put(sub,key,UInt32(1)))return Drift::Disabled;
  for(int i=0;i<30;i++){
   usleep(10000);
   if(get<UInt32>(sub,key))return Drift::Enabled;
  }
  return Drift::Disabled;
 }
 NSDictionary* config=CFBridgingRelease(get<CFDictionaryRef>(aggregate,kAudioAggregateDevicePropertyComposition));
 return compositionDrift(config,target);
}

NSString* const journal=@"route";
bool physicalTransport(UInt32 transport){
 switch(transport){
  case kAudioDeviceTransportTypeBuiltIn:
  case kAudioDeviceTransportTypeUSB:
  case kAudioDeviceTransportTypeThunderbolt:
  case kAudioDeviceTransportTypeFireWire:
  case kAudioDeviceTransportTypePCI:
  case kAudioDeviceTransportTypeHDMI:
  case kAudioDeviceTransportTypeDisplayPort:
  case kAudioDeviceTransportTypeBluetooth:
  case kAudioDeviceTransportTypeBluetoothLE:
  case kAudioDeviceTransportTypeAVB:return true;
  default:return false;
 }
}
struct Sink {
 ID id;
 NSString* identity;
 UInt32 transport;
};
ID findSink(const vector<Sink>&sinks,ID current,ID bh,NSString* saved,bool recovering){
 // A deliberate selection always wins. Never bridge an unknown virtual route.
 if(current!=bh){
  for(const auto&d:sinks)if(d.id==current)return d.id;
  return 0;
 }
 if(!saved.length)return 0;
 for(const auto&d:sinks)if([d.identity isEqual:saved])return d.id;
 if(recovering){
  for(const auto&d:sinks)if(d.transport==kAudioDeviceTransportTypeBuiltIn)return d.id;
  if(!sinks.empty())return sinks.front().id;
 }
 return 0;
}
struct Devices {
 ID bh=0,target=0,current=0;
 bool enumerated=false;
 vector<Sink> sinks;
 const char* unavailable()const{
  if(!enumerated)return "No Core Audio devices visible";
  if(!bh){
   if(access("/Library/Audio/Plug-Ins/HAL/BlackHole2ch.driver",F_OK))
    return "Missing BlackHole 2ch";
   return "BlackHole installed but not listed - reload Core Audio";
  }
  return target?nullptr:"Choose a physical stereo output in macOS Sound";
 }
 Devices(bool show=false){
  current=get<ID>(sys,def);
  for(auto id:ids()){
   enumerated=true;
   NSString*n=label(id),*identity=uid(id);
   if(show)printf("Audio: %s %.0f Hz%s\n",n.UTF8String?:"?",get<double>(id,rateKey),current==id?" (default)":"");
   if([identity isEqual:@"BlackHole2ch_UID"]||[n isEqual:@"BlackHole 2ch"]){bh=id;continue;}
   UInt32 transport=get<UInt32>(id,kAudioDevicePropertyTransportType);
   if(!identity.length||!physicalTransport(transport)||!get<UInt32>(id,kAudioDevicePropertyDeviceIsAlive))continue;
   if(!ids(id,kAudioDevicePropertyStreams,output).empty())sinks.push_back({id,identity,transport});
  }
  NSString* saved=current==bh?[NSString stringWithContentsOfFile:journal encoding:NSUTF8StringEncoding error:nil]:nil;
  target=findSink(sinks,current,bh,saved,false);
  if(show&&target)printf("EQ output: %s\n",label(target).UTF8String?:"Audio device");
 }
};
bool restore(){
 NSString*old=[NSString stringWithContentsOfFile:journal encoding:NSUTF8StringEncoding error:nil];
 if(!old)return true;
 Devices d;ID now=get<ID>(sys,def);
 // Do not discard the recovery target while HAL is rebuilding its device list.
 if(!now||!d.enumerated||!uid(now))return false;
 if(now==d.bh){
  ID target=findSink(d.sinks,now,d.bh,old,true);
  if(!target||target==d.bh)return false;
  if(get<ID>(sys,def)==d.bh&&!put(sys,def,target))return false;
  for(int i=0;i<40&&get<ID>(sys,def)==d.bh;i++)usleep(10000);
  if(get<ID>(sys,def)==d.bh)return false;
 }
 unlink("route");return true;
}

struct Channel {
 UInt32 stream,offset,stride;
 UInt32 buffer=0;
};
struct StereoRoute {
 Channel left{1,0,2,1},right{1,1,2,1};
 UInt32 inputs=2,outputs=2;
 bool map(const vector<UInt32>&widths,UInt32 l,UInt32 r){
  if(!l||!r||l==r)return false;
  if(any_of(widths.begin(),widths.end(),[](UInt32 w){return w==0||w>1024;}))return false;
  outputs=1+widths.size(); // stream zero is BlackHole and must remain silent
  auto locate=[&](UInt32 channel,Channel&out){
   for(unsigned i=0;i<widths.size();i++){
    if(channel<=widths[i]){out={i+1,channel-1,widths[i],i+1};return true;}
    channel-=widths[i];
   }
   return false;
  };
  return locate(l,left)&&locate(r,right);
 }
 // Stream usage is indexed by stream, while the callback uses buffers.
 // A non-interleaved stream may contain one mono buffer per channel.
 bool configure(const vector<AudioStreamBasicDescription>&formats,UInt32 l,UInt32 r){
  vector<UInt32> widths;
  for(const auto&f:formats)widths.push_back(f.mChannelsPerFrame);
  if(!map(widths,l,r))return false;
  outputs=1;
  for(unsigned i=0;i<formats.size();i++){
   const auto&f=formats[i];
   bool planar=f.mFormatFlags&kAudioFormatFlagIsNonInterleaved;
   for(auto*c:{&left,&right})if(c->stream==i+1){
    if(f.mFormatID!=kAudioFormatLinearPCM||!(f.mFormatFlags&kAudioFormatFlagIsFloat)||
       (f.mFormatFlags&kAudioFormatFlagIsBigEndian)||f.mBitsPerChannel!=32||
       f.mBytesPerFrame!=4*(planar?1:f.mChannelsPerFrame))return false;
    c->buffer=outputs;
    if(planar){c->buffer+=c->offset;c->stride=1;c->offset=0;}
   }
   outputs+=planar?f.mChannelsPerFrame:1;
  }
  return true;
 }
 bool enabled(UInt32 scope,UInt32 stream)const{
  return scope==input?stream==0:stream==left.stream||stream==right.stream;
 }
};
bool floatStream(const AudioStreamBasicDescription&f){
 return f.mFormatID==kAudioFormatLinearPCM&&(f.mFormatFlags&kAudioFormatFlagIsFloat)&&
  f.mBitsPerChannel==32&&f.mChannelsPerFrame&&f.mBytesPerFrame==4*f.mChannelsPerFrame;
}
bool supportedRate(double r){
 return r==44100||r==48000||r==88200||r==96000;
}
struct Audio {
 DSP dsp;
 ID agg=0,bh=0,target=0;AudioDeviceIOProcID proc=nullptr;
 StereoRoute route;
 unsigned last=0,stale=0,frames=0;
 atomic<bool> bad{false};
 bool routed=false;
 static OSStatus render(ID,const AudioTimeStamp*,const AudioBufferList*in,const AudioTimeStamp*,AudioBufferList*out,const AudioTimeStamp*,void*ctx){
  auto&a=*static_cast<Audio*>(ctx);
  const auto&map=a.route;
  for(unsigned i=0;i<out->mNumberBuffers;i++){
   auto&b=out->mBuffers[i];if(b.mData)memset(b.mData,0,b.mDataByteSize);
  }
  if(in->mNumberBuffers==map.inputs&&out->mNumberBuffers==map.outputs){
   const auto&src=in->mBuffers[0];
   UInt32 n=src.mDataByteSize/8;
   auto destination=[&](Channel c)->float*{
    auto&b=out->mBuffers[c.buffer];
    if(!b.mData||b.mData==src.mData||b.mNumberChannels!=c.stride||b.mDataByteSize!=n*4*c.stride)return nullptr;
    return static_cast<float*>(b.mData)+c.offset;
   };
   float*l=destination(map.left),*r=destination(map.right);
   if(n&&n<=DSP::N&&src.mData&&src.mNumberChannels==2&&src.mDataByteSize==8*n&&l&&r&&l!=r){
    a.dsp.process(static_cast<const float*>(src.mData),l,n,2,map.left.stride,r,map.right.stride);
    return 0;
   }
  }
  a.bad=true;return 0;
 }
 void close(){
  if(proc){AudioDeviceStop(agg,proc);AudioDeviceDestroyIOProcID(agg,proc);proc=nullptr;}
  if(agg)AudioHardwareDestroyAggregateDevice(agg);
  agg=0;
  if(routed)restore();
  routed=false;
 }
 ~Audio(){close();}
 bool start(View&v){
  Devices d;bh=d.bh;target=d.target;
  auto fail=[&](const char*s){strlcpy(v.status,s,sizeof v.status);close();return false;};
  if(auto reason=d.unavailable()){v.bits=0;return fail(reason);}
  ID old=d.current;
  if(!old)return fail("No default output");
  double rate=get<double>(target,rateKey);
  if(!supportedRate(rate))return fail("Set output to 44.1, 48, 88.2 or 96 kHz in Audio MIDI Setup");
  if(get<double>(bh,rateKey)!=rate&&!put(bh,rateKey,rate))return fail("BlackHole sample rate unavailable");
  for(int i=0;i<60&&get<double>(bh,rateKey)!=rate;i++)usleep(10000);
  if(get<double>(bh,rateKey)!=rate)return fail("Waiting for BlackHole sample rate");
  v.rate=rate;
  NSString*b=uid(bh),*s=uid(target);
  if(!b||!s||[s isEqual:b])return fail("Invalid device identity");
  NSDictionary*spec=@{@"name":@"macOS EQ",@"uid":[NSUUID UUID].UUIDString,@"private":@YES,@"stacked":@NO,@"master":s,
   @"subdevices":@[@{@"uid":b,@"drift":@1},@{@"uid":s,@"drift":@0}]};
  if(AudioHardwareCreateAggregateDevice((__bridge CFDictionaryRef)spec,&agg))return fail("Aggregate creation failed");
  for(int i=0;i<50&&ids(agg,kAudioAggregateDevicePropertyActiveSubDeviceList).size()!=2;i++)usleep(10000);
  auto sub=ids(agg,kAudioAggregateDevicePropertyActiveSubDeviceList);
  if(sub.size()!=2||![uid(sub[0]) isEqual:b]||![uid(sub[1]) isEqual:s])return fail("Unsafe device order");
  // Core Audio applies the clock selection asynchronously.
  for(int i=0;i<50;i++){
   if([label(agg,kAudioAggregateDevicePropertyMainSubDevice) isEqual:s])break;
   if(i==49)return fail("Output clock selection failed");
   usleep(10000);
  }
  auto drift=configureDrift(agg,b);
  if(drift==Drift::Disabled)return fail("BlackHole drift correction disabled");
  // Some HAL versions accept the creation dictionary but omit readback.
  v.unverifiedClock=drift==Drift::Unknown;
  auto ins=ids(agg,kAudioDevicePropertyStreams,input);
  auto outs=ids(agg,kAudioDevicePropertyStreams,output);
  auto physical=ids(target,kAudioDevicePropertyStreams,output);
  if(ins.empty()||outs.size()<2||outs.size()!=physical.size()+1||
     ids(bh,kAudioDevicePropertyStreams,input).size()!=1||ids(bh,kAudioDevicePropertyStreams,output).size()!=1)
   return fail("Unexpected aggregate stream order");
  auto format=[](ID id){return get<AudioStreamBasicDescription>(id,kAudioStreamPropertyVirtualFormat);};
  auto src=format(ins.front());
  if(!floatStream(src)||src.mChannelsPerFrame!=2)return fail("Expected BlackHole stereo Float32");
  route.inputs=ins.size();
  vector<AudioStreamBasicDescription> formats;
  for(unsigned i=1;i<outs.size();i++)formats.push_back(format(outs[i]));
  struct Speakers{UInt32 l,r;};
  auto pair=get<Speakers>(target,kAudioDevicePropertyPreferredChannelsForStereo,output);
  if(!pair.l&&!pair.r)pair={1,2};
  if(!route.configure(formats,pair.l,pair.r))return fail("Expected two valid Float32 playback channels");
  auto bits=[&](Channel c){return get<AudioStreamBasicDescription>(physical[c.stream-1],kAudioStreamPropertyPhysicalFormat).mBitsPerChannel;};
  v.bits=bits(route.left)==bits(route.right)?bits(route.left):0;
  UInt32 requested=v.state.frames;
  if(get<UInt32>(agg,sizeKey)!=requested&&put(agg,sizeKey,requested))
   for(int i=0;i<40&&get<UInt32>(agg,sizeKey)!=requested;i++)usleep(10000);
  frames=get<UInt32>(agg,sizeKey);
  if(!frames||frames>DSP::N)return fail("Unsupported output buffer size");
  dsp.prepare(Plan(v.state,rate));
  bad=false;last=dsp.ticks;stale=0;
  if(AudioDeviceCreateIOProcID(agg,render,this,&proc))return fail("IO registration failed");
  // Enable only BlackHole input and the selected physical output streams.
  for(auto scope:{input,output}){
   UInt32 count=scope==input?route.inputs:UInt32(outs.size());
   if(scope==input&&count==1)continue;
   UInt32 bytes=offsetof(AudioHardwareIOProcStreamUsage,mStreamIsOn)+sizeof(UInt32)*count;
   vector<UInt32> data((bytes+3)/4);
   void* token=(void*)proc;
   memcpy(data.data(),&token,sizeof token);
   size_t index=sizeof token/sizeof(UInt32);
   data[index++]=count;
   for(UInt32 i=0;i<count;i++)data[index+i]=route.enabled(scope,i);
   AudioObjectPropertyAddress a{kAudioDevicePropertyIOProcStreamUsage,scope,0};
   if(AudioObjectSetPropertyData(agg,&a,0,nullptr,bytes,data.data()))return fail("Cannot isolate audio streams");
  }
  if(AudioDeviceStart(agg,proc))return fail("Cannot start audio");
  for(int i=0;i<80&&dsp.ticks==last&&!bad;i++)usleep(10000);
  if(bad||dsp.ticks==last||get<double>(agg,rateKey)!=rate)return fail("No valid audio callbacks");
  if(get<ID>(sys,def)!=old){return fail("Output changed - reconnecting");}
  if(old!=bh){
   if(old!=target||![uid(old) isEqual:s])return fail("Output identity changed");
   if(![s writeToFile:journal atomically:YES encoding:NSUTF8StringEncoding error:nil])return fail("Route backup failed");
   if(get<ID>(sys,def)!=old){unlink("route");return fail("Output changed - reconnecting");}
   routed=true;
   if(!put(sys,def,bh))return fail("Cannot select BlackHole");
   for(int i=0;i<40&&get<ID>(sys,def)!=bh;i++)usleep(10000);
   if(get<ID>(sys,def)!=bh)return fail("Route failed");
  }
  NSString*name=label(target)?:@"Stereo output";
  NSMutableString*safe=[NSMutableString string];
  for(unsigned i=0;i<name.length&&i<23;i++){
   unichar c=[name characterAtIndex:i];
   [safe appendFormat:@"%c",c>=32&&c<127?int(c):63];
  }
  v.setOutput(safe.UTF8String,frames);
  return true;
 }
 void check(View&v){
  if(!agg){
   if(!restore()){strcpy(v.status,"Waiting for default output");return;}
   start(v);return;
  }
  auto now=dsp.ticks.load();stale=now==last?stale+1:0;last=now;
  ID current=get<ID>(sys,def);
  if(current&&current!=bh){
   close();start(v);return;
  }
  if(!current||bad||stale>=2||get<UInt32>(agg,sizeKey)!=frames||
     get<double>(target,rateKey)!=v.rate||get<double>(bh,rateKey)!=v.rate||
     get<double>(agg,rateKey)!=v.rate||!get<UInt32>(target,kAudioDevicePropertyDeviceIsAlive)){
   close();strcpy(v.status,"Reconnecting audio");
  }
 }
};
