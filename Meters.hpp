#pragma once
// Included by Terminal.hpp after the ANSI and text helpers.
const string amber="\033[38;5;215m",cream="\033[38;5;230m",cyan="\033[96m";
struct Dial {
 int w,h;bool circular=false;
 int radius()const{return min(w-7,h*4-9);}
 vector<unsigned char> dots,ink;
 vector<string> labels;
 Dial(int width,int height):w(width),h(height),dots(w*h),ink(w*h),labels(h,string(w,' ')){}
 void point(int x,int y,int color){
  if(x<0||y<0||x>=2*w||y>=4*h)return;
  static constexpr int bit[]={1,2,4,64,8,16,32,128};
  int i=y/4*w+x/2;
  dots[i]|=bit[(x%2)*4+y%4];ink[i]=max<int>(color,ink[i]);
 }
 void ray(double angle,double from,double to,int color){
  double dx=(circular?radius():w-5)*sin(angle),dy=(circular?radius():h*4-10)*cos(angle);
  int n=1+int(2*hypot(dx,dy)*(to-from));
  for(int k=0;k<=n;k++){
   double t=from+(to-from)*k/n;
   point(round(w-1+dx*t),round(h*4-4-dy*t),color);
  }
 }
 void render(float position){
  // The pointer follows linear amplitude. Zero VU is -18 dBFS RMS.
  double arc=circular?1.46:1.06;
  auto angle=[arc](double db){return arc*(2*pow(10.,(db-3)/20)-1);};
  for(int k=0;k<=w*5;k++){
   double a=arc*(2.*k/(w*5)-1);
   ray(a,1,1,a>=angle(0)?2:1);
  }
  for(int db:{-20,-15,-10,-7,-5,-3,-2,-1,0,1,2,3}){
   double a=angle(db);bool major=db==-20||db==-10||db==-5||db==0||db==3;
   ray(a,major?.86:.94,1,db>=0?2:1);
   if(!major||(!circular&&h<8&&(db==-10||db==-5)))continue;
   string text=db>0?"+3":to_string(db);
   int x=clamp(int((w-1+(w-5)*sin(a))/2)-int(text.size())/2,0,w-int(text.size()));
   int y=max(0,int((h*4-4-(h*4-10)*cos(a))/4)-1);
   if(circular){
    x=clamp(int((w-1+(radius()+5)*sin(a))/2)-int(text.size())/2,0,w-int(text.size()));
    y=clamp(int((h*4-4-(radius()+5)*cos(a))/4),0,h-1);
   }
   labels[y].replace(x,text.size(),text);
  }
  ray(arc*(2*position-1),0,circular?.91:.85,3);
  labels[h-1][(w-1)/2]='o';
 }
 string row(int y){
  string out;int color=-1;
  for(int x=0;x<w;x++){
   int i=y*w+x;
   if(labels[y][x]!=' '){
    if(color!=3)out+=cream;
    out+=labels[y][x];color=3;continue;
   }
   if(!dots[i]){out+=' ';continue;}
   if(color!=ink[i]){color=ink[i];out+=color==1?amber:color==2?red:cream;}
   unsigned u=0x2800+dots[i];
   out+=char(0xe2);out+=char(0x80|((u>>6)&63));out+=char(0x80|(u&63));
  }
  return out;
 }
};
struct Needles {
 float position[2]{},velocity[2]{};
 void draw(Lines&lines,const View&v,int w,int h,bool master=false){
  int width=(w-2)/2;
  Dial d[2]={{width,h},{width,h}};
  for(int j=0;j<2;j++){
   float target=clamp(powf(10,(v.levels[j]+15)/20),0.f,1.f);
   velocity[j]=.34f*velocity[j]+.32f*(target-position[j]);
   position[j]=clamp(position[j]+velocity[j],0.f,1.f);
   d[j].circular=master;d[j].render(position[j]);
  }
  if(master){
   for(int j=0;j<2;j++)d[j].labels[0].replace(0,4,j?"R VU":"L VU");
   for(int y=0;y<h;y++)lines.push_back(d[0].row(y)+"  "+d[1].row(y));
   string stats;
   for(int j=0;j<2;j++){
    float pk=v.readings.peak[j],rms=v.levels[j];
    string numbers=pk<=-100?"RMS  --    PK  --    CREST  --":
     fmt("RMS %5.1f  PK %5.1f  CREST %4.1f",rms,pk,max(0.f,pk-rms));
    if(j)stats+="  ";
    stats+=(pk>=0?red:cream)+center(numbers,width);
   }
   lines.push_back(stats);
   return;
  }
  lines.push_back(amber+center("LEFT   /   VU",width)+"  "+center("RIGHT   /   VU",width));
  for(int y=0;y<h;y++)lines.push_back(d[0].row(y)+"  "+d[1].row(y));
  string levels;
  for(int j=0;j<2;j++){
   if(j)levels+="  ";
   levels+=(v.levels[j]>=0?red:cream)+center(fmt("%.1f dBFS RMS",v.levels[j]),width);
  }
  lines.push_back(levels);
  lines.push_back(amber+center("0 VU = -18 dBFS RMS",w));
 }
};

string stereoLine(const MasterReadings&m,int w){
 bool valid=abs(m.correlation)<=1,signal=m.headroom()<100;
 auto gauge=[](float value,int length,bool active){
  string track(length,'-');track[length/2]='|';
  if(active)track[lround((length-1)*(clamp(value,-1.f,1.f)+1)/2)]='o';
  return track;
 };
 int half=(w-52)/4;
 string line=(valid&&m.correlation<0?yellow:green)+string("CORR -1 ")+
  gauge(m.correlation,2*half+1,valid)+" +1 "+(valid?fmt("%+.2f",m.correlation):"  -- ");
 line+=cyan+"   BAL L "+gauge(m.balance,2*half+1,signal)+" R";
 line+=(m.headroom()<=0?red:amber)+string("   HEADROOM ")+(signal?fmt("%5.1f",m.headroom()):"   --")+" dB";
 return line;
}
