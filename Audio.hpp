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

struct Devices {
 ID bh=0,scar=0,internal=0;
 bool enumerated=false;
 const char* unavailable()const{
  if(!enumerated)return "Core Audio returned no devices - run eq --probe";
  if(!bh){
   if(access("/Library/Audio/Plug-Ins/HAL/BlackHole2ch.driver",F_OK))
    return "Missing BlackHole 2ch";
   return "BlackHole installed but not listed - reload Core Audio";
  }
  return scar?nullptr:"Missing Scarlett 2i2";
 }
 Devices(bool show=false){
  for(auto id:ids()){
   enumerated=true;
   NSString*n=label(id);
   if(show)printf("Audio: %s %.0f Hz\n",n.UTF8String,get<double>(id,rateKey));
   if([uid(id) isEqual:@"BlackHole2ch_UID"]||[n isEqual:@"BlackHole 2ch"])bh=id;
   if([n localizedCaseInsensitiveContainsString:@"Scarlett 2i2"])scar=id;
   if(get<UInt32>(id,kAudioDevicePropertyTransportType)==kAudioDeviceTransportTypeBuiltIn&&!ids(id,kAudioDevicePropertyStreams,output).empty())internal=id;
  }
 }
};
NSString* const journal=@"route";
bool restore(){
 NSString*old=[NSString stringWithContentsOfFile:journal encoding:NSUTF8StringEncoding error:nil];
 if(!old)return true;
 Devices d;ID now=get<ID>(sys,def);
 if(!now)return false;
 if(now==d.bh){
  ID target=d.scar?:d.internal;
  for(auto i:ids())if([uid(i) isEqual:old])target=i;
  if(!target||target==d.bh||!put(sys,def,target))return false;
  for(int i=0;i<40&&get<ID>(sys,def)==d.bh;i++)usleep(10000);
  if(get<ID>(sys,def)==d.bh)return false;
 }
 unlink("route");return true;
}
struct Audio {
 DSP dsp;
 ID agg=0,bh=0,scar=0;AudioDeviceIOProcID proc=nullptr;
 unsigned last=0,stale=0;
 atomic<bool> bad{false};
 bool routed=false,paused=false;
 NSString* expected=nil;
 void remember(){
  ID current=get<ID>(sys,def);
  if(current&&current!=bh)expected=uid(current);
 }
 bool outputChanged(){
  if(!expected)return false;
  NSString*current=uid(get<ID>(sys,def));
  if(!current||[current isEqual:expected])return false;
  // If the expected device vanished, Core Audio may have selected a fallback.
  for(ID id:ids())if([uid(id) isEqual:expected])return true;
  return false;
 }
 static OSStatus render(ID,const AudioTimeStamp*,const AudioBufferList*in,const AudioTimeStamp*,AudioBufferList*out,const AudioTimeStamp*,void*ctx){
  auto&a=*static_cast<Audio*>(ctx);
  for(unsigned i=0;i<out->mNumberBuffers;i++){
   auto&b=out->mBuffers[i];if(b.mData)memset(b.mData,0,b.mDataByteSize);
  }
  if(in->mNumberBuffers==2&&out->mNumberBuffers==2){
   auto&src=in->mBuffers[0];auto&dst=out->mBuffers[1];
   if(src.mData&&dst.mData&&src.mData!=dst.mData&&src.mNumberChannels==2&&dst.mNumberChannels==2&&src.mDataByteSize==dst.mDataByteSize){
    a.dsp.process((float*)src.mData,(float*)dst.mData,src.mDataByteSize/8);return 0;
   }
  }
  a.bad=true;return 0;
 }
 void close(){
  if(routed)restore();
  routed=false;
  if(proc){AudioDeviceStop(agg,proc);AudioDeviceDestroyIOProcID(agg,proc);proc=nullptr;}
  if(agg)AudioHardwareDestroyAggregateDevice(agg);
  agg=0;
 }
 ~Audio(){close();}
 bool start(View&v){
  Devices d;bh=d.bh;scar=d.scar;
  auto fail=[&](const char*s){strlcpy(v.status,s,sizeof v.status);close();return false;};
  if(auto reason=d.unavailable()){v.bits=0;return fail(reason);}
  ID old=get<ID>(sys,def);
  if(!old)return fail("No default output");
  double rate=v.rate;
  for(auto id:{scar,bh}){
   if(get<double>(id,rateKey)!=rate&&!put(id,rateKey,rate))return fail("Sample rate unavailable");
   for(int i=0;i<60&&get<double>(id,rateKey)!=rate;i++)usleep(10000);
   if(get<double>(id,rateKey)!=rate)return fail("Waiting for sample rate");
  }
  NSString*b=uid(bh),*s=uid(scar);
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
   if(i==49)return fail("Scarlett clock selection failed");
   usleep(10000);
  }
  auto drift=configureDrift(agg,b);
  if(drift==Drift::Disabled)return fail("BlackHole drift correction disabled");
  // Some HAL versions accept the creation dictionary but omit readback.
  v.unverifiedClock=drift==Drift::Unknown;
  for(auto scope:{input,output}){
   auto streams=ids(agg,kAudioDevicePropertyStreams,scope);
   if(streams.size()!=2)return fail("Unsupported stream layout");
   for(auto i:streams){
    auto f=get<AudioStreamBasicDescription>(i,kAudioStreamPropertyVirtualFormat);
    if(f.mFormatID!=kAudioFormatLinearPCM||!(f.mFormatFlags&kAudioFormatFlagIsFloat)||f.mChannelsPerFrame!=2||f.mBytesPerFrame!=8)return fail("Expected stereo Float32");
   }
  }
  auto outs=ids(scar,kAudioDevicePropertyStreams,output);
  v.bits=outs.empty()?0:get<AudioStreamBasicDescription>(outs.front(),kAudioStreamPropertyPhysicalFormat).mBitsPerChannel;
  if(get<UInt32>(agg,sizeKey)!=unsigned(v.state.frames)&&!put(agg,sizeKey,UInt32(v.state.frames)))return fail("Buffer size unavailable");
  for(int i=0;i<40&&get<UInt32>(agg,sizeKey)!=unsigned(v.state.frames);i++)usleep(10000);
  if(get<UInt32>(agg,sizeKey)!=unsigned(v.state.frames))return fail("Buffer size mismatch");
  bad=false;last=dsp.ticks;stale=0;
  if(AudioDeviceCreateIOProcID(agg,render,this,&proc))return fail("IO registration failed");
  // Keep the physical input and virtual output disabled.
  for(auto scope:{input,output}){
   struct Usage{void* id;UInt32 n,on[2];} u{(void*)proc,2,{scope==input,scope==output}};
   AudioObjectPropertyAddress a{kAudioDevicePropertyIOProcStreamUsage,scope,0};
   UInt32 bytes=offsetof(Usage,on)+sizeof u.on;
   if(AudioObjectSetPropertyData(agg,&a,0,nullptr,bytes,&u))return fail("Cannot isolate audio streams");
  }
  if(AudioDeviceStart(agg,proc))return fail("Cannot start audio");
  for(int i=0;i<80&&dsp.ticks==last&&!bad;i++)usleep(10000);
  if(bad||dsp.ticks==last||get<double>(agg,rateKey)!=rate)return fail("No valid audio callbacks");
  if(get<ID>(sys,def)!=old){paused=true;return fail("Output changed");}
  if(old!=bh){
   if(![uid(old) writeToFile:journal atomically:YES encoding:NSUTF8StringEncoding error:nil])return fail("Route backup failed");
   routed=true;
   if(!put(sys,def,bh))return fail("Cannot select BlackHole");
   for(int i=0;i<40&&get<ID>(sys,def)!=bh;i++)usleep(10000);
   if(get<ID>(sys,def)!=bh)return fail("Route failed");
  }
  v.status[0]=0;return true;
 }
 void check(View&v){
  if(paused)return;
  if(!agg){
   if(!restore()){strcpy(v.status,"Waiting for default output");return;}
   if(outputChanged()){
    paused=true;strcpy(v.status,"Output changed - restart to resume");return;
   }
   remember();start(v);return;
  }
  auto now=dsp.ticks.load();stale=now==last?stale+1:0;last=now;
  double rate=get<double>(scar,rateKey);
  auto current=get<ID>(sys,def);
  if(current&&current!=bh&&get<UInt32>(bh,kAudioDevicePropertyDeviceIsAlive)){
   paused=true;close();strcpy(v.status,"Output changed - restart to resume");return;
  }
  if(!current||bad||stale>=2||get<UInt32>(agg,sizeKey)!=unsigned(v.state.frames)||rate!=v.rate||get<double>(bh,rateKey)!=rate||get<double>(agg,rateKey)!=rate||
     !get<UInt32>(scar,kAudioDevicePropertyDeviceIsAlive)){
   close();remember();strcpy(v.status,"Reconnecting audio");
   if(rate==44100||rate==48000||rate==88200||rate==96000){v.rate=rate;dsp.publish(Plan(v.state,rate));}
  }
 }
};
