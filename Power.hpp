#pragma once
#include <IOKit/pwr_mgt/IOPMLib.h>
#include <IOKit/IOMessage.h>
// Power notifications run on the engine's control run loop.
struct Power {
 Audio& audio;
 View& view;
 bool sleeping=false,woke=false;
 IONotificationPortRef port=nullptr;
 io_object_t notifier=0;
 io_connect_t root=0;
 static void notify(void*ctx,io_service_t,natural_t event,void*token){
  Power&p=*static_cast<Power*>(ctx);
  if(event==kIOMessageSystemWillSleep){
   p.sleeping=true;p.audio.close();p.audio.remember();
   strcpy(p.view.status,"Sleeping");
  }
  if(event==kIOMessageSystemWillSleep||event==kIOMessageCanSystemSleep)
   IOAllowPowerChange(p.root,(long)token);
  if(event==kIOMessageSystemHasPoweredOn||event==kIOMessageSystemWillNotSleep){
   p.sleeping=false;p.woke=true;
  }
 }
 Power(Audio&a,View&v):audio(a),view(v){
  root=IORegisterForSystemPower(this,&port,notify,&notifier);
  if(root)CFRunLoopAddSource(CFRunLoopGetCurrent(),IONotificationPortGetRunLoopSource(port),kCFRunLoopDefaultMode);
 }
 ~Power(){
  if(root){
   CFRunLoopRemoveSource(CFRunLoopGetCurrent(),IONotificationPortGetRunLoopSource(port),kCFRunLoopDefaultMode);
   IODeregisterForSystemPower(&notifier);IOServiceClose(root);IONotificationPortDestroy(port);
  }
 }
};
