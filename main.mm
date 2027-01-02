#include "Audio.hpp"
#include "Power.hpp"
#include "Midi.hpp"
#include "Storage.hpp"
#include "Terminal.hpp"
#include <mach-o/dyld.h>
#include <spawn.h>
#include <sys/wait.h>
#include <chrono>
#include <Security/AuthSession.h>
extern char**environ;
static volatile sig_atomic_t ending=0;
static void finish(int sig){ending=sig;}
static char exe[PATH_MAX];
using Clock=chrono::steady_clock;
long long millis(){return chrono::duration_cast<chrono::milliseconds>(Clock::now().time_since_epoch()).count();}
pid_t spawn(const char*mode,const char*path=exe){
 posix_spawn_file_actions_t actions;posix_spawn_file_actions_init(&actions);
 for(int i=0;i<3;i++)posix_spawn_file_actions_addopen(&actions,i,"/dev/null",O_RDWR,0);
 posix_spawnattr_t attr;posix_spawnattr_init(&attr);
 posix_spawnattr_setflags(&attr,POSIX_SPAWN_SETPGROUP);
 posix_spawnattr_setpgroup(&attr,0);
 const char*args[]={path,mode,nullptr};pid_t pid;
 int err=posix_spawn(&pid,path,&actions,&attr,(char*const*)args,environ);
 posix_spawn_file_actions_destroy(&actions);posix_spawnattr_destroy(&attr);
 return err?-1:pid;
}
NSString* session(){
 SecuritySessionId id=0;SessionAttributeBits bits=0;
 SessionGetInfo(callerSecuritySession,&id,&bits);
 return [NSString stringWithFormat:@"%u",id];
}
void suppress(){[session() writeToFile:@"stopped" atomically:YES encoding:NSUTF8StringEncoding error:nil];}
bool stopped(){return [[NSString stringWithContentsOfFile:@"stopped" encoding:NSUTF8StringEncoding error:nil] isEqual:session()];}
int engine(){
 Lock lock("engine.lock");if(!lock)return 0;
 ftruncate(lock.fd,0);
 dprintf(lock.fd,"%d\n",getpid());
 View v;if(!loadState(v.state))return 3;
 int control=open("command",O_RDWR|O_NONBLOCK|O_CLOEXEC);
 if(control<0)return 4;
 Audio audio;Power power(audio,v);Midi midi;Analysis analysis;
 fill_n(v.spectrum,bins,-100);
 auto update=[&]{
  audio.dsp.publish(Plan(v.state,v.rate));
 };
 update();
 long long scan=0,check=0,store=0,saved=0,clip=0,visible=0,frame=0;
 bool dirty=false,want=false,failed=false;
 while(!ending)@autoreleasepool{
  auto now=millis();
  if(now>=visible||power.sleeping||power.woke)midi.setFocus(false);
  bool refreshLEDs=false,displayRequest=false;
  int action=0;
  char data[128];int n=read(control,data,sizeof data);
  for(int i=0;i<n;i++){
   int k=data[i];
   if(k=='x'){suppress();ending=SIGTERM;break;}
   if(k=='b')midi.setFocus(false);
   if(k=='v'||k=='V'){
    // Uppercase requests renew MIDI ownership. Older displays send only 'v'.
    displayRequest=true;
    refreshLEDs|=midi.setFocus(k=='V'&&!power.sleeping&&!power.woke);
    if(!visible){
     for(auto&meter:audio.dsp.peak)meter.exchange(0);
     fill_n(v.levels,2,-100);
    }
    want=true;visible=now+250;
   }
   if(k=='+'||k=='-'){
    v.state.p.manual=clamp(v.state.p.manual+(k=='+'?.5:-.5),-18.,0.);
    action|=1;
   }
  }
  if(power.woke){power.woke=false;check=now+750;scan=0;}
  if(now>=scan){
   refreshLEDs|=midi.scan();
   scan=now+(midi.client?1000:4000);
  }
  // A fresh focus confirmation must follow queued input before it can affect sound.
  int mask=v.state.p.mask,solo=v.state.solo;
  if(displayRequest)action|=midi.drain(v.state,v.midi);
  if(action&1)update();
  if(refreshLEDs||mask!=v.state.p.mask||solo!=v.state.solo)midi.leds(v.state);
  if(action){dirty=true;store=(action&6)?now:now+250;}
  if(dirty&&now>=store){
   failed=!save(v.state);dirty=failed;store=now+1000;
   if(!failed&&(action&2))saved=now+1500;
  }
  if(now>=check&&!ending&&!power.sleeping){
   audio.check(v);
   check=millis()+(audio.agg?500:2000);
  }
  if(audio.dsp.clips.exchange(0))clip=now+2000;
  audio.dsp.visible=now<visible&&samplesNeeded(v.state.style);
  if(now>=visible){
   if(visible){analysis.detach();visible=0;}
   audio.dsp.tail=audio.dsp.head.load();want=false;
  }
  if(want&&now>=frame){
   frame=now+48;want=false;
   int fd=open("screen",O_WRONLY|O_NONBLOCK|O_CLOEXEC);
   if(fd>=0){
    analysis.frame(audio.dsp,v);v.clip=now<clip;v.saved=now<saved;
    View result=v;
    if(failed)strcpy(result.status,"State write failed");
    write(fd,&result,sizeof result);close(fd);
   }
  }
  CFRunLoopRunInMode(kCFRunLoopDefaultMode,0,true);
  pollfd io{control,POLLIN,0};
  poll(&io,1,now<visible?25:250);
 }
 audio.close();close(control);
 return dirty&&!save(v.state)?5:0;
}
int guard(){
 Lock guardLock("guard.lock");if(!guardLock||running())return 0;
 for(int attempt=0;attempt<3&&!ending;attempt++){
  if(stopped())return 0;
  pid_t pid=spawn("--engine");if(pid<=0)return 1;
  int status=0;
  while(true){
   auto result=waitpid(pid,&status,WNOHANG);
   if(result==pid)break;
   if(result<0){if(errno==EINTR)continue;return 1;}
   if(ending)kill(pid,SIGTERM);
   usleep(250000);
  }
  if(!running())restore();
  if(WIFEXITED(status)||stopped())return WIFEXITED(status)?WEXITSTATUS(status):1;
  sleep(1);
 }
 return 1;
}
bool start(){
 if(!running()){
  State stored;
  if(!loadState(stored)){
   fprintf(stderr,"Cannot read settings in ~/Library/Application Support/macOS EQ/state. Back up the file before resetting.\n");
   return false;
  }
  for(int i=0;i<50&&!Lock("guard.lock")&&!running();i++)usleep(20000);
  if(!running()&&spawn("--guard")<0)return false;
 }
 for(int i=0;i<160;i++){if(running()&&message('p'))return true;usleep(50000);}
 return false;
}
int watch(){
 Lock singleton("watch.lock");if(!singleton)return 0;
 // A login app runs outside launchd's legacy agent. Exit after uninstall.
 NSString *command=[NSHomeDirectory() stringByAppendingPathComponent:@".local/bin/eq"];
 bool installed=access(command.fileSystemRepresentation,X_OK)==0;
 Midi midi;bool launched=false;
 while(!ending)@autoreleasepool{
  if(installed&&access(command.fileSystemRepresentation,X_OK)!=0)break;
  if(!running()&&Lock("guard.lock")){
   restore();
   if(!stopped()&&!launched){
    if(midi.init()&&Midi::endpoint(false,false)&&start()){
     NSString*path=[[[NSString stringWithUTF8String:exe] stringByDeletingLastPathComponent] stringByAppendingPathComponent:@"macOS EQ.command"];
     launched=spawn(path.fileSystemRepresentation,"/usr/bin/open")>0;
    }
   }
  }
  while(waitpid(-1,nullptr,WNOHANG)>0){}
  CFRunLoopRunInMode(kCFRunLoopDefaultMode,.02,true);sleep(2);
 }
 return 0;
}
int stopEngine(){
 suppress();
 for(int i=0;i<160;i++){
  bool active=running();
  if(!active&&Lock("guard.lock"))break;
  if(active&&i%10==0)message('x');
  usleep(50000);
 }
 if(running()||!Lock("guard.lock")){fprintf(stderr,"Engine did not stop.\n");return 1;}
 return restore()?0:1;
}
int tui(){
 if(!isatty(0)||!isatty(1)){fprintf(stderr,"Open eq in Terminal.\n");return 1;}
 Lock one("display.lock");if(!one){fprintf(stderr,"Terminal already attached.\n");return 1;}
 unlink("stopped");
 if(!start()){fprintf(stderr,"Cannot start engine. Check saved state and permissions.\n");return 1;}
 int fd=open("screen",O_RDWR|O_NONBLOCK|O_CLOEXEC);if(fd<0)return 1;
 bool stop=false,help=false,checked=false;
 {
  Terminal term;TerminalFocus focus;Screen screen;View view;
  long long next=0,received=millis();size_t used=0;
  while(!ending)@autoreleasepool{
   auto now=millis();if(now-received>7000)break;
   pollfd fds[]={{0,POLLIN,0},{fd,POLLIN,0}};
   if(poll(fds,2,int(max(0LL,next-now)))<0)continue;
   if(fds[0].revents){
    char keys[128];
    ssize_t n=read(0,keys,sizeof keys);
    if(n<=0)break;
    bool quit=false;
    for(int i=0;i<n;i++){
     char key=keys[i];
     if(focus.event(key)){
      if(!focus.active)message('b');
      next=0;
     }
     if(key==3||key=='q'||key=='Q'){stop=key==3;quit=true;break;}
     if(key=='h'||key=='H')help=!help;
     if(key=='+'||key=='-')message(key);
    }
    if(quit)break;
   }
   now=millis();
   if(now>=next){
    bool active=checked&&focus.current(now,view.midi!=0);
    message(active?'V':'v');
    next=now+50;
   }
   if(fds[1].revents&POLLIN){
    auto n=read(fd,(char*)&view+used,sizeof view-used);
    if(n>0)used+=n;
    if(used==sizeof view){
     // A detached engine can predate the installed display protocol.
     // Upgrade once, only when attaching to a known earlier version.
     if(!checked&&view.state.valid()){
      checked=true;
      if(view.protocolVersion>=1&&view.protocolVersion<View{}.protocolVersion){
       close(fd);
       if(stopEngine())return 1;
       unlink("stopped");
       if(!start()){fprintf(stderr,"Could not restart updated engine.\n");return 1;}
       fd=open("screen",O_RDWR|O_NONBLOCK|O_CLOEXEC);
       if(fd<0)return 1;
       used=0;received=millis();next=0;
       continue;
      }
     }
     if(view.state.valid())term.paint(screen,view,help);
     received=millis();used=0;
    }
   }
  }
 }
 message('b');
 close(fd);return stop||ending==SIGINT?stopEngine():0;
}
int main(int argc,char**argv){@autoreleasepool{
 uint32_t len=sizeof exe;char path[PATH_MAX];
 if(_NSGetExecutablePath(path,&len)||!realpath(path,exe))return 1;
 umask(077);signal(SIGPIPE,SIG_IGN);signal(SIGTERM,finish);signal(SIGINT,finish);signal(SIGHUP,finish);
 NSString*dir=[NSHomeDirectory() stringByAppendingPathComponent:@"Library/Application Support/macOS EQ"];
 if(![[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil]||chdir(dir.fileSystemRepresentation)||chmod(".",0700)||!channels())return 1;
 string cmd=argc>1?argv[1]:"";
 if(cmd=="--probe"){
  Devices d(true);Midi m;m.scan(true);
  if(!d.enumerated)puts("No Core Audio device list available to this process.");
  else if(auto reason=d.unavailable())puts(reason);
  if(d.enumerated&&!d.bh&&!access("/Library/Audio/Plug-Ins/HAL/BlackHole2ch.driver",F_OK))
   puts("BlackHole is installed but not enumerated. Reload Core Audio or restart the Mac.");
  printf("BlackHole %s | Output %s | Korg %s\n",
   !d.enumerated?"unknown":d.bh?"yes":"no",
   !d.enumerated?"unknown":d.target?"yes":"no",
   m.src?"yes":m.client?"no":"unknown");
  return 0;
 }
 if(cmd=="--watch")return watch();
 if(cmd=="--guard")return guard();
 if(cmd=="--engine")return engine();
 if(cmd=="--stop")return stopEngine();
 if(cmd=="--buffer"&&argc==3){
  Lock lock("engine.lock");if(!lock){fprintf(stderr,"Stop the engine first.\n");return 1;}
  State s;if(!loadState(s))return 1;
  for(int frames:{64,128,256,512,1024})if(to_string(frames)==argv[2]){
   s.frames=frames;return !save(s);
  }
 }
 if(!cmd.empty()){fprintf(stderr,"eq [--stop | --probe | --buffer 64/128/256/512/1024]\n");return 2;}
 return tui();
}}
