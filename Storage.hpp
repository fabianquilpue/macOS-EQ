#pragma once
#import <Foundation/Foundation.h>
#include "Model.hpp"
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
struct Record {
 uint32_t version=6;
 State state;
 uint32_t checksum=0;
 uint32_t sum()const{
  uint32_t h=2166136261;
  auto b=reinterpret_cast<const unsigned char*>(&state);
  for(size_t i=0;i<sizeof state;i++)h=(h^b[i])*16777619;
  return h;
 }
};
bool save(const State&s){
 Record r{};r.state=s;r.checksum=r.sum();
 return [[NSData dataWithBytes:&r length:sizeof r] writeToFile:@"state" atomically:YES];
}
// Upgrade only untouched factory gain curves. Preserve adjusted gains,
// all other controls and the user's saved Custom patch.
constexpr double previousFactory[][8]={
 {},{0,1,.5,-.5,0,0,1,1.5},{1,2,1,0,-1,0,1,1.5},{.5,1,0,-.5,0,1,2,1},
 {1,3,1,-1,-1,1,2,2},{1,3,0,-2,-1,2,3,1},{-1,0,1,2,3,2,0,-1},
 {1,3,1,-2,-1,0,2,3},{1,3,2,0,-1,1,0,1},{1,3,2,0,-1,1,1,1},
 {1,3,2,1,0,-1,-1,0},{1,2,0,-1,0,1,2,2},
 {0,-.5,-1.5,-.5,1,2.5,1.5,0}};
bool loadState(State&s){
 NSData*d=[NSData dataWithContentsOfFile:@"state"];
 if(!d)return access("state",F_OK)!=0;
 Record r{};
 if(d.length!=sizeof r)return false;
 [d getBytes:&r length:sizeof r];
 if(r.version<1||r.version>6||r.checksum!=r.sum())return false;
 // The style occupies the last four bytes of the old State alignment padding.
 static_assert(sizeof(Record)==328 && offsetof(State,style)==308 && offsetof(State,frames)==304);
 if(r.version<6)r.state.pan=0;
 if(r.version<3)r.state.style=Classic;
 // Before Cinema, the optional Custom preset occupied slot 12.
 if(r.version<=3&&r.state.index>=12){
  if(r.state.index!=12||r.state.has!=1)return false;
  r.state.index=customIndex;
 }
 if(!r.state.valid())return false;
 s=r.state;
 if(r.version<5&&s.index!=customIndex&&s.index<int(size(previousFactory))&&
    equal(begin(s.p.g),end(s.p.g),previousFactory[s.index]))
  copy_n(factory[s.index],8,s.p.g);
 // Preserve Custom and explicit attenuation from pre-auto-removal sessions.
 if(r.version==1&&s.index!=customIndex&&s.p.manual==0)s.p.manual=Patch{}.manual;
 return true;
}
struct Lock {
 int fd;
 Lock(const char*name){
  fd=open(name,O_CREAT|O_RDWR|O_CLOEXEC|O_NOFOLLOW,0600);
  if(fd>=0&&flock(fd,LOCK_EX|LOCK_NB)){close(fd);fd=-1;}
 }
 ~Lock(){if(fd>=0)close(fd);}
 explicit operator bool()const{return fd>=0;}
};
bool running(){return !Lock("engine.lock");}
bool channels(){
 for(auto path:{"command","screen"}){
  struct stat st{};
  if(mkfifo(path,0600)&&errno!=EEXIST)return false;
  if(lstat(path,&st)||!S_ISFIFO(st.st_mode)||st.st_uid!=getuid())return false;
 }
 return true;
}
bool message(char c){
 int fd=open("command",O_WRONLY|O_NONBLOCK|O_CLOEXEC);
 if(fd<0)return false;
 bool ok=write(fd,&c,1)==1;close(fd);return ok;
}
