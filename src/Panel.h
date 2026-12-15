#pragma once
#include "Labels.h"
#include "build/Fonts.h"
#include "plutovg.h"
#include <cstring>
#include <cstdio>
#include <initializer_list>
namespace et {
constexpr int W=960,H=630,strip=90;
constexpr unsigned accent=0x79d0ff,peach=0xa5e2ff,light=0xf7f5ed,ink=0x172638;
constexpr float pi=3.14159265f;
struct Zone{
 int id;
 float x,y,w,h;
 bool contains(float a,float b)const{return a>=x&&a<x+w&&b>=y&&b<y+h;}
};
constexpr Zone buttons[]={
 {Previous,247,16,40,40},{Choose,287,16,266,40},{Next,553,16,40,40},
 {BankA,627,16,41,40},{BankB,668,16,41,40},{Copy,715,16,58,40},
 {Reset,786,16,40,40},{Power,847,14,89,44},{Help,835,501,104,33},{Advanced,536,501,132,32},
 {LockKey,124,84,37,35},{ClassicKey,683,501,65,32},{LiveKey,749,501,69,32}
};
constexpr int big[]={Input,Drive,Body,Mid,Sparkle,Output};
constexpr int small[]={Gate,Tight,Sag,Cab,Presence,Smooth,Touch,Room,Width,Mix};
constexpr int sx[]={52,143,234,333,425,517,618,711,814,907};
constexpr int bx(int i){return 95+i*154;}
constexpr int menuX=18,menuY=64,menuW=W-2*menuX,rowH=68;
constexpr int menuRows=(NP+1)/2,colW=menuW/2;
static_assert(menuY+menuRows*rowH+22<=H);
constexpr Zone menuCell(int i){
 return {Popup+i,float(menuX+7+colW*(i/menuRows)),
         float(menuY+8+rowH*(i%menuRows)),float(colW-14),float(rowH)};
}
constexpr Zone dialog={-1,34,31,892,568};
constexpr Zone details[]={
 {CloseAdvanced,862,46,42,40},{EQSwitch,594,48,94,36},{ResetBands,700,48,146,36},
 {Match,633,99,269,38},{OnlyEQ,168,471,102,37},{WithAmp,270,471,113,37},
 {Learn,596,470,160,39},{ClearTake,770,470,130,39}
};
constexpr float bandX(int i){return 130+56*i;}
constexpr float bandStep=15.f;
constexpr float bandY(float db){return 250-bandStep*db;}
constexpr float matchLeft(bool advanced){return advanced?651.f:432.f;}
constexpr float matchSpan(bool advanced){return advanced?180.f:190.f;}
struct View{
 Patch values=defaults;
 tt::Profile profile;
 bool waiting=false,taking=false;
 int progress=0;
 int hover=-1,drag=-1,bank=0,preset=0,notice=0;
 bool list=false,help=false,advanced=false,modified=false;
 int focusBand=7;
 float db[2]={-90,-90},hold[2]={-90,-90};
 int hit(float x,float y)const{
  if(advanced){
   if(!dialog.contains(x,y))return CloseAdvanced;
   for(auto& b:details)if(b.contains(x,y))return b.id;
   if(y>=142&&y<402&&x>=bandX(0)-28&&x<bandX(tt::bands-1)+28)
    return Band+int((x-bandX(0)+28)/56);
   return -1;
  }
  if(help)return Help;
  if(list){
   for(int i=0;i<NP;i++)if(menuCell(i).contains(x,y))return Popup+i;
   return -1;
  }
  if(y>=70&&y<70+strip){
   if(profile.loaded&&!taking&&!waiting&&x>=270&&x<403&&y>=91&&y<140)return RecallAI;
   if(y>=84&&y<146&&x>=22&&x<411)return LoadFile;
   if(y>=84&&y<146&&x>=419&&x<=636)return Match;
   if(y>=91&&y<139){
    if(x>=654&&x<786)return Learn;
    if(x>=794&&x<882)return SaveVoice;
    if(x>=890&&x<939)return ClearFile;
   }
   return -1;
  }
  if(y>=70+strip)y-=strip;
  for(auto& b:buttons)if(b.contains(x,y))return b.id;
  for(int i=0;i<6;i++)if(fabs(x-bx(i))<=68&&y>=88&&y<279)return big[i];
  for(int i=0;i<10;i++)if(fabs(x-sx[i])<=45&&y>=298&&y<431)return small[i];
  return -1;
 }
};
using Color=plutovg_color_t;
using Stop=plutovg_gradient_stop_t;
inline Color rgba(unsigned c,float a=1){return {((c>>16)&255)/255.f,((c>>8)&255)/255.f,(c&255)/255.f,a};}
inline Stop s(float offset,unsigned c,float a=1){return {offset,rgba(c,a)};}
enum Font {Regular,Bold,Logo,Jp};
struct Panel{
 plutovg_font_face_t* font[4]{};
 plutovg_surface_t *base=nullptr,*buffer=nullptr;
 plutovg_canvas_t* ctx=nullptr;
 int w=0,h=0;
 Panel(){
  font[0]=plutovg_font_face_load_from_data(fontText,sizeof fontText,0,nullptr,nullptr);
  font[1]=plutovg_font_face_load_from_data(fontBold,sizeof fontBold,0,nullptr,nullptr);
  font[2]=plutovg_font_face_load_from_data(fontLogo,sizeof fontLogo,0,nullptr,nullptr);
  font[3]=plutovg_font_face_load_from_data(fontHelp,sizeof fontHelp,0,nullptr,nullptr);
 }
 Panel(const Panel&)=delete;
 ~Panel(){
  plutovg_canvas_destroy(ctx);
  plutovg_surface_destroy(base);plutovg_surface_destroy(buffer);
  for(auto f:font)plutovg_font_face_destroy(f);
 }
 void start(plutovg_surface_t* dst){
  plutovg_canvas_destroy(ctx);
  ctx=plutovg_canvas_create(dst);
  plutovg_canvas_scale(ctx,w/float(W),h/float(H));
  plutovg_canvas_set_line_cap(ctx,PLUTOVG_LINE_CAP_ROUND);
 }
 unsigned char* draw(int width,int height,const View& v){
  if(width<=0||height<=0)return nullptr;
  if(width!=w||height!=h){
   w=width;h=height;
   plutovg_surface_destroy(base);plutovg_surface_destroy(buffer);
   base=plutovg_surface_create(w,h);buffer=plutovg_surface_create(w,h);
   if(!base||!buffer){w=h=0;return nullptr;}
   start(base);frame();start(buffer);
  }
  auto out=plutovg_surface_get_data(buffer);
  std::memcpy(out,plutovg_surface_get_data(base),size_t(h)*plutovg_surface_get_stride(base));
  controls(v);
  return out;
 }
 void color(unsigned c,float a=1){auto q=rgba(c,a);plutovg_canvas_set_color(ctx,&q);}
 void gradient(float x,float y,float u,float v,std::initializer_list<Stop> stops){
  plutovg_canvas_set_linear_gradient(ctx,x,y,u,v,PLUTOVG_SPREAD_METHOD_PAD,stops.begin(),int(stops.size()),nullptr);
 }
 void radial(float x,float y,float r,std::initializer_list<Stop> stops){
  plutovg_canvas_set_radial_gradient(ctx,x,y,r,x,y,0,PLUTOVG_SPREAD_METHOD_PAD,stops.begin(),int(stops.size()),nullptr);
 }
 void fill(){plutovg_canvas_fill(ctx);}
 void stroke(float lw){plutovg_canvas_set_line_width(ctx,lw);plutovg_canvas_stroke(ctx);}
 void move(float x,float y){plutovg_canvas_move_to(ctx,x,y);}
 void to(float x,float y){plutovg_canvas_line_to(ctx,x,y);}
 void line(float x,float y,float u,float v,float lw,unsigned col,float a=1){
  color(col,a);move(x,y);to(u,v);stroke(lw);
 }
 void box(float x,float y,float bw,float bh,float r=0){
  if(r>0)plutovg_canvas_round_rect(ctx,x,y,bw,bh,r,r);else plutovg_canvas_rect(ctx,x,y,bw,bh);
  fill();
 }
 void rect(float x,float y,float bw,float bh,float r,unsigned col,float a=1){
  color(col,a);box(x,y,bw,bh,r);
 }
 void circle(float x,float y,float r){plutovg_canvas_circle(ctx,x,y,r);fill();}
 void dot(float x,float y,float r,unsigned col,float a=1){color(col,a);circle(x,y,r);}
 void arc(float x,float y,float r,float loA,float hiA,float lw,unsigned c){
  if(hiA-loA<.001)return;
  color(c);plutovg_canvas_arc(ctx,x,y,r,loA,hiA,false);stroke(lw);
 }
 void text(const char* t,float x,float y,float size,unsigned col,Font face=Regular,int align=0){
  if(!font[face])return;
  plutovg_canvas_set_font(ctx,font[face],size);
  if(align>=0){
   float adv=plutovg_canvas_text_extents(ctx,t,-1,PLUTOVG_TEXT_ENCODING_UTF8,nullptr);
   x-=align?adv:adv*.5f;
  }
  color(col);plutovg_canvas_fill_text(ctx,t,-1,PLUTOVG_TEXT_ENCODING_UTF8,x,y);
 }
 void hintLine(const char* t,float x,float y,float maxWidth){
  if(!font[Jp])return;
  plutovg_canvas_set_font(ctx,font[Jp],14);
  float width=plutovg_canvas_text_extents(ctx,t,-1,PLUTOVG_TEXT_ENCODING_UTF8,nullptr);
  text(t,x,y,14*std::min(1.f,maxWidth/std::max(width,1.f)),0xd8e2ed,Jp,-1);
 }
 void screw(float x,float y,float a){
  dot(x,y+1,6,0xffffff,.55);dot(x,y,6,0x524c42);
  gradient(x,y-6,x,y+6,{s(0,0x706b62),s(.4,0xebe5d7),s(1,0x9d978d)});circle(x,y,5.2);
  float u=3.6*cos(a),v=3.6*sin(a);
  line(x-u,y-v+.5,x+u,y+v+.5,1.8,0xffffff,.7);
  line(x-u,y-v,x+u,y+v,1.65,0x393734);
 }
 void wheel(float x,float y,float r,int colored,bool mini){
  float dial=r+(mini?6:8),begin=-pi*1.25f;
  if(!mini){
   for(int j=0;j<=30;j++){
    float a=begin+j*pi*.05f,l=dial+6,u=l+(j%3?2:5);
    line(x+l*cos(a),y+l*sin(a),x+u*cos(a),y+u*sin(a),j%3?1:1.5,0x445369,j%3?.56:1);
   }
  }
  arc(x,y,dial,begin,pi*.25,mini?2.6:3,mini?0x101113:0x909ca4);
  radial(x+1,y+r*.15f,r*1.29,{s(0,0,.7),s(.68,0,.54),s(.87,0,.16),s(1,0,0)});
  circle(x+1,y+r*.15f,r*1.29);
  dot(x,y+2,r+1,0x0f1011);
  gradient(x,y-r,x,y+r,{s(0,0x57595b),s(.55,0x2f2f2e),s(1,0x0c0d0e)});
  circle(x,y,r);
  int teeth=mini?44:72;
  for(int j=0;j<teeth;j++){
   float a=j*2*pi/teeth;
   line(x+r*.79*cos(a),y+r*.79*sin(a),x+(r-1)*cos(a),y+(r-1)*sin(a),mini?1.45:1.95,0x0b0b0c,.95);
   a+=.45*2*pi/teeth;
   line(x+r*.79*cos(a),y+r*.79*sin(a),x+(r-1.9)*cos(a),y+(r-1.9)*sin(a),.85,0xffffff,.08f+.07f*(1-sin(a)));
  }
  dot(x,y,r*.89,0x0e0f10);
  if(colored==2)gradient(x,y-r,x,y+r,{s(0,0xfffbed),s(.38,0xfdd498),s(.76,0xcf8738),s(1,0x854d19)});
  else if(colored)gradient(x,y-r,x,y+r,{s(0,0xbbefff),s(.38,0x69c8ff),s(.76,0x237fbb),s(1,0x174e79)});
  else gradient(x,y-r,x,y+r,{s(0,0xaeafb0),s(.21,0x585859),s(.7,0x2e2f30),s(1,0x141516)});
  circle(x,y-1,r*.855);
  if(colored==2)gradient(x,y-r,x,y+r,{s(0,0xffe4a8),s(.55,0xeeba75),s(1,0xdf974c)});
  else if(colored)gradient(x,y-r,x,y+r,{s(0,0x8edcff),s(.55,0x4eace9),s(1,0x267bbb)});
  else gradient(x,y-r,x,y+r,{s(0,0x45474a),s(.56,0x303133),s(1,0x252627)});
  circle(x,y-1,r*.795);
  for(int j=1;j<8;j++)arc(x,y-1,r*j*.095,-pi,pi,.52,colored==2?0xe8ad69:colored?0x49a0d6:0x333436);
 }
 void dialBase(int id,float x,float y,bool mini){
  const char* lab[]={"INPUT","DRIVE","TIGHT","CAB","BODY","SMOOTH","SAG","MIX","OUTPUT","MID","PRESENCE","GATE","WIDTH","","TOUCH","ROOM","","","","SPARKLE"};
  static_assert(sizeof(lab)/sizeof(lab[0])==N);
  text(lab[id],x,y-(mini?44:75),mini?14:17,mini?0xe0e0dc:ink,Bold);
  wheel(x,y,mini?27:45,id==Sparkle?2:id==Drive,mini);
 }
 void value(int id,float x,float y,bool mini,const View& v){
  float z=v.values[id],t=std::clamp((z-lo[id])/(hi[id]-lo[id]),0.f,1.f);
  bool hot=(id==v.hover||id==v.drag);
  float begin=-pi*1.25f,a=begin+t*pi*1.5f;
  float r=mini?27:45,dial=r+(mini?6:8);
  unsigned active=mini?accent:id==Sparkle?0xa05810:0x066698;
  if(v.values[Bypass]>.5)active=mini?0x838384:0x73726e;
  if(hot)arc(x,y,dial,begin,pi*.25,mini?5:6,mini?0x315f80:0x83cef0);
  arc(x,y,dial,begin,a,mini?2.8:3.5,active);
  float l=r*.45f,u=r*.78f,dx=cos(a),dy=sin(a);
  line(x+l*dx,y+l*dy,x+u*dx,y+u*dy,mini?4:5,0,.35);
  line(x+l*dx,y-1+l*dy,x+u*dx,y-1+u*dy,mini?2.8:3.8,(id==Drive||id==Sparkle)?0x13273a:0xfff4da);
  char b[32];if(fabs(z)<.049)z=0;
  if(id==Gate&&z<=-89.9)std::snprintf(b,sizeof b,"OFF");
  else if(id==Cab)std::snprintf(b,sizeof b,"%.2f kHz",z/1000.);
  else if(step[id]>=1)std::snprintf(b,sizeof b,"%.0f %s",z,units[id]);
  else std::snprintf(b,sizeof b,"%.1f %s",z,units[id]);
  float y0=y+(mini?52:80);
  if(hot)rect(x-44,y0-(mini?16:18),88,mini?22:26,5,mini?0x18191b:0xe4f6ff);
  text(b,x,y0,mini?15:18,mini?(hot?peach:0xcdcfce):(hot?0x06537e:0x37342f),Regular);
 }
 void below(){plutovg_canvas_save(ctx);plutovg_canvas_translate(ctx,0,strip);}
 void restore(){plutovg_canvas_restore(ctx);}
 void frame(){
  gradient(0,0,0,H,{s(0,0x213450),s(.126,0x0e192a),s(.52,0x253449),s(.84,0x18283e),s(1,0x101828)});
  box(0,0,W,H);
  below();
  rect(0,70,W,226,0,0x091420);
  gradient(0,75,0,291,{s(0,0xacb5bc),s(.012,0xfffffa),s(.024,0xeef1f1),s(.44,0xd8dee1),s(.94,0xc2cacf),s(.988,0xb3bfc7),s(1,0x899298)});
  box(0,75,W,216);
  unsigned seed=97531;
  for(int y=0;y<h;y++){
   auto* p=plutovg_surface_get_data(base)+y*plutovg_surface_get_stride(base);
   int row=(y*7919%11)/3-1;
   bool metal=(y*H/h>=76+strip&&y*H/h<290+strip);
   for(int x=0;x<w;x++,p+=4){
    seed=1664525u*seed+1013904223u;
    int noise=metal?int(seed>>29)-3+row:int(seed>>30)-1;
    for(int j=0;j<3;j++)p[j]=uint8_t(std::clamp(int(p[j])+noise,0,255));
   }
  }
  restore();
  int lengths[]={8,19,33,13,24,10};
  for(int j=0;j<6;j++){
   float x=23+j*5.3f;
   line(x,36-lengths[j]*.5,x,36+lengths[j]*.5,3.4,accent);
  }
  text("AmpScribe",60,46,32,light,Logo,-1);
  below();
  for(int i=0;i<2;i++){
   float x=i?942:18;
   screw(x,93,i?.82:-.54);screw(x,273,i?-.68:1.1);
  }
  for(int i=0;i<6;i++)dialBase(big[i],bx(i),184,false);
  for(int i=0;i<10;i++)dialBase(small[i],sx[i],363,true);
  for(int x:{283,568,763}){
   line(x,320,x,413,1,0x0e1011);line(x+1,320,x+1,413,1,0x3c3d3f);
  }
  line(0,296,W,296,1,0x525253);line(0,435,W,435,1,0x343537);
  rect(0,436,W,57,0,0x0a1421);
  for(int i=0;i<2;i++){
   int x=29+i*468;
   text(i?"OUT":"IN",x,470,15,light,Bold,-1);
   for(int j:{0,12,24,36,42,48}){
    char b[10];std::snprintf(b,sizeof b,"%d",j-48);
    text(b,x+46+j*6.45,456,11,0x989b9e,Regular);
   }
  }
  line(480,449,480,481,1,0x434447);line(0,493,W,493,1,0x353639);
  dot(32,517,10,0x383a3b);text("i",32,522,16,peach,Bold);restore();
 }
 void key(float x,float y,float bw,float bh,bool hot,bool sel=false){
  rect(x-1,y-1,bw+2,bh+3,7,0x101112);
  if(sel)gradient(x,y,x,y+bh,{s(0,0xaae0ff),s(1,0x60b8f2)});
  else gradient(x,y,x,y+bh,{s(0,hot?0x656567:0x414347),s(1,hot?0x48494b:0x2a2b2d)});
  box(x,y,bw,bh,6);
  line(x+5,y+.5,x+bw-5,y+.5,1,0xffffff,.14);
 }
 void reference(const View& v){
  int hot=v.hover;
  bool active=v.profile.loaded,task=v.waiting||v.taking;
  rect(0,70,W,90,0,0x0c1622);
  line(0,70,W,70,1,0x314359);
  rect(22,84,389,62,8,hot==LoadFile?0x395e7a:0x233f57);
  rect(23,85,387,60,7,hot==LoadFile?0x1c3750:0x142539);
  rect(33,95,40,40,6,hot==LoadFile?0xb4e6ff:0x78cfff);
  // File tray.
  line(53,105,53,118,2.2,0x103045);
  color(0x103045);move(48,113);to(53,118);to(58,113);stroke(2);
  color(0x103045);move(44,118);to(44,124);to(62,124);to(62,118);stroke(2);
  char msg[80];
  if(task){
   text(guide[v.waiting?38:v.progress?45:44],88,111,16,light,Jp,-1);
   if(!v.waiting){
    rect(88,124,292,4,2,0x36464a);
    if(v.progress>0)rect(88,124,v.progress*2.92,4,2,accent);
    snprintf(msg,sizeof msg,"%d%%",v.progress);
    text(msg,380,111,15,accent,Bold,1);
   }else text("WAV    /    MP3    /    FLAC",88,131,13,0x9abbd2,Regular,-1);
  }else if(active){
   std::string name=v.profile.name.empty()?guide[47]:v.profile.name;
   bool ascii=std::all_of(name.begin(),name.end(),[](unsigned char c){return c<127;});
   Font face=ascii?Bold:Jp;float fontSize=ascii?17:15;
   plutovg_canvas_set_font(ctx,font[face],fontSize);
   // Shorten a long basename at UTF-8 boundaries, never in the middle of a glyph.
   auto width=[&](const std::string& s){
    return plutovg_canvas_text_extents(ctx,s.c_str(),-1,PLUTOVG_TEXT_ENCODING_UTF8,nullptr);
   };
   if(width(name)>177){
    while(!name.empty()&&width(name+"...")>177){
     size_t k=name.size()-1;while(k&&(name[k]&0xc0)==0x80)--k;name.resize(k);
    }
    name+="...";
   }
   text(name.c_str(),88,111,fontSize,light,face,-1);
   text(v.profile.tuned()?"EQ+AMP":guide[v.profile.personal?42:43],88,132,13,accent,Jp,-1);
   snprintf(msg,sizeof msg,"/    %.1f s",v.profile.tenths*.1);
   text(msg,155,132,14,0xb4c9c9,Regular,-1);
  }else{
   text(guide[37],88,111,16,light,Jp,-1);
   text("WAV    /    MP3    /    FLAC",88,131,13,0x9abbd2,Regular,-1);
  }
  if(active&&!task){
   int pick=v.profile.estimate.family;
   bool selected=v.preset==pick;
   key(271,92,131,46,hot==RecallAI,selected);
   text(guide[50],336,110,12,selected?0x154367:accent,Jp);
   text(patches[pick].title,336,129,16,selected?ink:light,Bold);
  }else if(!task){
   const int idle[]={5,9,12,23,16,9,31,42,21,15,26,14,9,5};
   for(int i=0;i<tt::bands;i++){
    float h=idle[i];
    rect(282+8*i,115-h*.5,4.5,h,2,0x426784);
   }
  }
  const bool eq=v.profile.hasEQ();
  auto color=eq&&!v.profile.bypassEQ?accent:0x778689;
  text("MATCH",436,105,15,eq?light:0x909b9e,Bold,-1);
  snprintf(msg,sizeof msg,"%.0f %%",v.values[Match]);
  text(v.profile.bypassEQ?"EQ OFF":eq?msg:"-- %",627,105,16,color,Bold,1);
  float pos=432+190*v.values[Match]*.01f;
  line(432,126,622,126,5,0x354146);
  if(eq&&!v.profile.bypassEQ)line(432,126,pos,126,5,accent);
  dot(pos,127,8,0x101719);dot(pos,126,hot==Match?8:6.8,color);
  line(640,92,640,138,1,0x323d40);
  key(657,94,126,42,hot==Learn,task||active);
  text(guide[task?40:39],720,120,15,task||active?ink:0xb6bdbd,Jp);
  key(797,94,82,42,hot==SaveVoice);
  text(guide[41],838,120,15,light,Jp);
  key(893,94,43,42,hot==ClearFile);
  unsigned c=eq?light:0x82898b;
  line(909,109,920,120,2,c);line(920,109,909,120,2,c);
 }
 void sliders(float x,float y,unsigned c){
  for(int i=0;i<3;i++){
   float a=y+6*i,b=x+(i==1?11:4);
   line(x,a,x+16,a,1.5,c);dot(b,a,2.6,c);
  }
 }
 void advanced(const View& v);
 void controls(const View& v){
  reference(v);below();
  for(int i=0;i<6;i++)value(big[i],bx(i),184,false,v);
  for(int i=0;i<10;i++)value(small[i],sx[i],363,true,v);
  int hot=v.hover;
  const bool locked=v.values[InputLock]>.5f,live=v.values[LiveMode]>.5f;
  // Input lock controls recall, never the ability to adjust the input knob.
  unsigned lc=locked?0x09537a:0x5c5b54;
  if(hot==LockKey)rect(127,86,31,31,7,0xe1f7ff);
  float lx=locked?142:146;
  arc(lx,100,4.7,-pi,0,2.3,lc);
  line(lx-4.7,100,lx-4.7,103,2.3,lc);
  if(locked)line(lx+4.7,100,lx+4.7,103,2.3,lc);
  rect(134,101,16,11,2,lc);
  dot(142,105,1.55,0xfff8ed);line(142,105,142,108,1.65,0xfff8ed);
  if(!live){
   if(hot!=Touch)rect(573,301,90,128,8,0x222427,.54);
   if(hot!=Room)rect(666,301,90,128,8,0x222427,.54);
  }
  key(683,501,64,32,hot==ClassicKey,!live);
  key(750,501,68,32,hot==LiveKey,live);
  text("BASE",715,522,15,live?light:ink,Bold);
  text("LIVE",784,522,15,live?ink:light,Bold);
  restore();
  key(247,16,346,40,false);
  rect(287,16,266,40,0,hot==Choose?0x233654:0x111214);
  char num[12];std::snprintf(num,sizeof num,"%02d",v.preset+1);
  text(num,309,42,16,accent,Bold);line(329,26,329,46,1,0x46464a);
  text(patches[v.preset].title,344,42,19,light,Bold,-1);
  if(v.modified)dot(505,36,3,accent);
  for(int i=0;i<2;i++){
   float x=i?573:267,d=i?-3:3;
   color(hot==(i?Next:Previous)?accent:light);move(x+d,30);to(x-d,36);to(x+d,42);stroke(2);
  }
  color(hot==Choose?accent:0xbcbdbb);move(525,34);to(530,39);to(535,34);stroke(1.9);
  for(int j=0;j<2;j++){
   int x=627+j*41;
   key(x,16,39,40,hot==BankA+j,v.bank==j);
   text(j?"B":"A",x+20,42,18,v.bank==j?ink:light,Bold);
  }
  key(715,16,58,40,hot==Copy);
  text(v.bank?"B":"A",727,41,14,light,Bold);
  text(v.bank?"A":"B",761,41,14,light,Bold);
  color(0xd4d5d5);move(737,36);to(751,36);move(746,31);to(751,36);to(746,41);stroke(1.5);
  key(786,16,40,40,hot==Reset);
  arc(806,36,9,-2.85,2.35,2,light);color(light);move(796,26);to(796,34);to(804,34);stroke(2);
  bool on=v.values[Bypass]<.5;
  key(847,14,89,44,hot==Power,on);
  unsigned c=on?ink:0xbcbdbf;
  arc(871,36,9,-1,4.14,2.4,c);line(871,25,871,35,2.4,c);
  text(on?"ON":"OFF",906,42,17,c,Bold);
  below();
  for(int j=0;j<2;j++){
   float x=29+468*j;
   for(int i=0;i<48;i++){
    unsigned col=i>=45?0xff6152:i>=36?0xffb24e:0x67d5f1;
    bool lit=v.db[j]>=i-48 || (i==std::min(47,int(floor(v.hold[j]+48))));
    rect(x+46+i*6.45,464,5,11,1,col,lit?1:.16);
   }
   char val[24];std::snprintf(val,sizeof val,"%.1f dB",v.hold[j]);
   text(v.hold[j]>-65?val:"-- dB",x+430,474,15,v.hold[j]>-1?0xff8666:light,Regular,1);
  }
  const char* message=hint(v.drag>=0?v.drag:hot);
  if(v.notice&&v.drag<0)message=guide[v.notice];
  else if(!on&&hot<0)message=guide[15];
  if(v.taking)message=guide[34];else if(v.waiting)message=guide[35];
  if(v.drag<0&&hot<0&&!v.notice&&on&&!v.waiting&&!v.taking)message=patches[v.preset].help;
  hintLine(message,55,522,466);
  bool changed=v.profile.edited||v.profile.tuned()||v.profile.bypassEQ;
  rect(536,501,132,32,6,hot==Advanced?0x395b76:0x233e58);
  sliders(547,511,changed?0xffc375:accent);
  text("ADVANCED",614,522,15,light,Bold);
  rect(835,501,104,32,6,hot==Help?0x505054:0x303236);
  text(guide[14],887,522,14,light,Jp);
  restore();
  if(v.advanced){advanced(v);return;}
  if(v.list){
   rect(0,70,W,H-70,0,0,.38);
   rect(menuX-4,menuY,menuW+8,rowH*menuRows+22,10,0,.35);
   rect(menuX,menuY,menuW,rowH*menuRows+16,9,0x142338);
   rect(menuX+colW-1,menuY+16,1,rowH*menuRows-16,0,0x384d62);
   for(int i=0;i<NP;i++){
    auto cell=menuCell(i);
    float x=cell.x,y=cell.y;
    if(hot==cell.id||v.preset==i)rect(x,y,cell.w,cell.h,6,hot==cell.id?0x354a63:0x293f57);
    std::snprintf(num,sizeof num,"%02d",i+1);
    text(num,x+24,y+28,16,accent,Bold);
    text(patches[i].title,x+47,y+28,19,light,Bold,-1);
    text(patches[i].help,x+47,y+50,13,0xd1d2d3,Jp,-1);
    if(v.profile.loaded&&v.profile.estimate.family==i)text("AI",x+387,y+28,14,accent,Bold);
    if(v.preset==i){color(accent);move(x+412,y+22);to(x+418,y+28);to(x+427,y+16);stroke(2);}
   }
   if(NP%2)text("矢印キーで移動　 Enter で選択　 Esc で閉じる",
                menuX+1.5f*colW,menuY+rowH*menuRows-20,14,0xa6bbcf,Jp);
  }
  if(v.help){
   rect(0,0,W,H,0,0,.62);plutovg_canvas_save(ctx);plutovg_canvas_translate(ctx,0,45);rect(114,44,732,452,13,0x142237);
   text(guide[14],149,89,23,light,Jp,-1);
   key(745,62,70,33,false);text(guide[13],780,84,15,light,Jp);
   int y=131;
   for(int i=0;i<10;i++){
    bool title=(i==0||i==3||i==5||i==8);
    if(title&&i)y+=16;
    text(guide[i],149,y,title?17:15,title?peach:0xe0e0e0,Jp,-1);
    y+=29;
   }
   restore();
  }
 }
};
}

namespace et {
inline void Panel::advanced(const View& v){
 constexpr unsigned soft=0xa4bad0,gold=0xffc074,rule=0x31465c,deep=0x0b1929;
 const auto& p=v.profile;
 const int hot=v.hover;
 const bool busy=v.taking||v.waiting,eq=!p.bypassEQ;
 const int selected=isBand(v.drag)?v.drag-Band:isBand(hot)?hot-Band:v.focusBand;
 char b[128];
 auto button=[&](int id,const char* label,bool selected=false,bool enabled=true,Font face=Jp){
  for(auto& z:details)if(z.id==id){
   bool over=enabled&&hot==id;
   rect(z.x,z.y,z.w,z.h,6,selected?over?peach:accent:over?0x36536e:enabled?0x243e57:0x1a2c41);
   text(label,z.x+z.w*.5f,z.y+z.h*.5f+5,face==Jp?14:16,selected?ink:enabled?light:0x8499ac,face);
  }
 };
 rect(0,0,W,H,0,0x030813,.72);
 rect(dialog.x-4,dialog.y+6,dialog.w+8,dialog.h+4,18,0x020814,.45);
 rect(dialog.x-1,dialog.y-1,dialog.w+2,dialog.h+2,15,0x48617a);
 gradient(0,30,0,599,{s(0,0x192e47),s(.20,0x122439),s(.84,0x102034),s(1,0x13263c)});
 box(dialog.x,dialog.y,dialog.w,dialog.h,14);
 sliders(62,60,accent);
 text("ADVANCED",92,74,23,light,Bold,-1);
 line(235,54,235,78,1,0x4a617a);
 text(patches[v.preset].title,255,73,19,peach,Bold,-1);
 button(EQSwitch,eq?"EQ ON":"EQ OFF",eq,!busy,Bold);
 button(ResetBands,"手動調整を戻す",false,!busy&&p.edited);
 rect(862,46,42,40,7,hot==CloseAdvanced?0x425972:0x263e57);
 line(877,60,889,72,2.2,light);line(889,60,877,72,2.2,light);
 line(60,96,900,96,1,rule);
 text("14 BAND EQ",62,124,17,light,Bold,-1);
 dot(204,118,4,accent);text("自動",216,123,14,soft,Jp,-1);
 dot(279,118,4,gold);text("手動",291,123,14,soft,Jp,-1);
 line(355,118,376,118,2,0x879db4);text("調整前",386,123,14,soft,Jp,-1);
 text("MATCH",629,124,15,light,Bold,1);
 const float mix=v.values[Match]*.01f;
 float pos=matchLeft(true)+matchSpan(true)*mix;
 line(651,118,831,118,5,0x354b64);
 if(mix>0)line(651,118,pos,118,5,eq?accent:soft);
 dot(pos,118,hot==Match?8:6.5,eq?accent:soft);
 snprintf(b,sizeof b,"%.0f %%",v.values[Match]);text(b,897,124,17,eq?accent:soft,Bold,1);

 rect(58,139,844,265,9,deep);
 rect(bandX(selected)-25,144,50,255,6,0x25496b,.52);
 for(int i=-6;i<=6;i+=3){
  const float y=bandY(float(i));
  line(107,y,882,y,i?1:1.5,i?0x1c344b:0x45617a);
  snprintf(b,sizeof b,i?"%+d":"0",i);text(b,94,y+5,14,soft,Regular,1);
 }
 text("dB",94,371,13,soft,Bold,1);text("Hz",94,392,13,soft,Bold,1);
 // This is a graph of the 14 filter gains, not an FFT or the combined
 // transfer function. Never draw an out-of-range legacy gain over the UI.
 auto ordinate=[](float db){return bandY(std::clamp(db,-6.f,6.f));};
 for(int i=0;i<tt::bands;i++){
  float x=bandX(i);
  line(x,155,x,345,1,0x29425b,.8);
  if(i){
   float prev=bandX(i-1);
   line(prev,ordinate(p.automatic()[i-1]),x,ordinate(p.automatic()[i]),1.6,0x879db4);
  }
 }
 const unsigned curve=eq?accent:0x74899e;
 for(int i=1;i<tt::bands;i++){
  const float x=bandX(i-1),y=ordinate(p.band(i-1)),u=bandX(i),z=ordinate(p.band(i));
  line(x,y,u,z,7,curve,.08);
  line(x,y,u,z,2.1,curve);
 }
 for(int i=0;i<tt::bands;i++){
  const float x=bandX(i),y=ordinate(p.band(i)),base=ordinate(p.automatic()[i]);
  const bool active=i==selected;
  unsigned c=p.pinned(i)?gold:curve;
  if(p.pinned(i)&&std::abs(y-base)>6){
   dot(x,base,3.5,0x879db4);
   line(x,y,x,base,1.3,gold,.48);
  }
  if(active)dot(x,y,13,c,.21);
  dot(x,y,active?9:7,deep);dot(x,y,active?7:5.5,c);
  if(active)dot(x,y,2.5,deep);
  float level=p.band(i);
  snprintf(b,sizeof b,std::abs(level)<.05?"0.0":"%+.1f",level);
  text(b,x,371,16,c,Bold);
  double hz=tt::center(i);
  if(hz<1000)snprintf(b,sizeof b,"%.0f",hz);
  else snprintf(b,sizeof b,"%.2fk",hz/1000);
  text(b,x,392,14,active?light:soft,Regular);
 }
 snprintf(b,sizeof b,"%.0f Hz",tt::center(selected));
 text(b,63,433,17,peach,Bold,-1);
 snprintf(b,sizeof b,"自動 %+.2f    設定 %+.2f    適用 %+.2f dB",
          p.automatic()[selected],p.band(selected),eq?mix*p.band(selected):0.);
 text(b,154,432,14,light,Jp,-1);
 const char* tip="上下にドラッグ  /  Shift で微調整  /  ダブルクリックで戻す";
 if(!eq)tip="EQ OFF を押すと調整を反映します。";
 else if(!mix)tip="MATCH が 0% のため EQ はかかりません。";
 else if(v.values[Bypass]>.5f)tip="電源がオフです。入力音だけが聴こえます。";
 else if(hot==Match)tip="MATCH で EQ 全体の効き方を調整します。";
 else if(hot==ResetBands)tip="手動で変えたバンドをすべて自動値に戻します。";
 else if(hot==EQSwitch)tip="アンプの設定を保ったまま EQ をオン・オフします。";
 else if(hot==ClearTake)tip="演奏での補正を解除し、手動調整は残します。";
 else if(hot==WithAmp||hot==OnlyEQ)tip="同じ演奏でアンプ補正の有無を比較できます。";
 else if(hot==Learn)tip="参考に近いフレーズを強弱をつけて約 5 秒弾きます。";
 text(tip,898,432,13,soft,Jp,1);

 line(60,454,900,454,1,rule);
 text("演奏補正",63,496,18,light,Jp,-1);
 button(OnlyEQ,"EQ のみ",!p.withAmp,!busy);
 button(WithAmp,"EQ + AMP",p.withAmp,!busy,Bold);
 if(busy){
  snprintf(b,sizeof b,"%d %%",v.progress);
  text(v.waiting?"解析中":v.progress?b:"入力待ち",488,483,14,accent,Jp);
  line(409,497,568,497,4,0x31465c);
  if(v.progress>0)line(409,497,409+1.59*v.progress,497,4,accent);
 }else{
  const char* status=!p.loaded?"音源なし":!p.personal?"未測定":p.tuned()?"アンプ補正中":"EQ のみ";
  text(status,488,495,14,p.tuned()?accent:soft,Jp);
 }
 button(Learn,busy?"キャンセル":"演奏で補正",p.loaded||busy,p.loaded||busy);
 button(ClearTake,"演奏補正を解除",false,!busy&&p.personal);
 rect(58,526,844,53,8,deep);
 const char* info=nullptr;
 if(busy)info=v.waiting?"演奏を解析しています。音を出したままお待ちください。":"強弱をつけて約 5 秒、参考音源に近いフレーズを弾いてください。";
 else if(v.notice&&v.notice!=52&&v.notice!=21)info=guide[v.notice];
 else if(!p.loaded)info="EQ は単独でも使えます。演奏補正には、通常画面で参考音源か音色を開いてください。";
 else if(!p.personal)info=p.withAmp?"約 5 秒弾くと、EQ に加えて歪みと強弱への反応を調整します。":"約 5 秒弾くと、現在のアンプのまま EQ を補正します。";
 else if(!p.withAmp&&p.tuning.active())info="アンプ補正はオフです。EQ + AMP で同じ演奏の補正結果に切り替えられます。";
 else if(!p.tuned())info="アンプ補正はありません。強弱をつけた演奏で再測定できます。";
 if(info)text(info,480,559,15,peach,Jp);
 else{
  auto result=calibrated(v.values,p.tuning);
  int i=0;
  for(int id:{Drive,Touch,Sag}){
   float x=78+i*223;
   text(id==Drive?"DRIVE":id==Touch?"TOUCH":"SAG",x,558,15,soft,Bold,-1);
   if(id==Touch&&v.values[LiveMode]<.5f)snprintf(b,sizeof b,"BASE / OFF");
   else snprintf(b,sizeof b,id==Drive?"%.1f → %.1f dB":"%.0f → %.0f %%",v.values[id],result[id]);
   text(b,x+65,558,15,light,Jp,-1);
   line(x+201,541,x+201,565,1,rule);i++;
  }
  text("TRIM",746,558,15,soft,Bold,-1);
  snprintf(b,sizeof b,"%+.2f dB",p.tuning.trim);text(b,882,558,16,peach,Bold,1);
 }
}
}
