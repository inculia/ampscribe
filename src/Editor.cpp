#define NOMINMAX
#include "DistrhoUI.hpp"
#include "Window.hpp"
#include "Panel.h"
#include <windows.h>
#include <chrono>
#include "FileUI.h"
START_NAMESPACE_DISTRHO
using namespace et;
class AmpEditor final:public UI{
 Panel panel;
 View v;
 std::unique_ptr<UiMemory> fallback;
 UiMemory* memory;
 double lastClick=-1000,lastUpdate=0,holdUntil[2]{},noticeUntil=0;
 int lastId=-1;
 float prevY=0,accum=0,clickX=0,clickY=0;
 bool switching=false,inDialog=false;
 tt::ImportJob job;
 unsigned takeId=0;
 Patch takePatch{};
 double takeStart=0;
 HWND dropWindow=nullptr;
 static double now(){
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
 }
 HWND hwnd() const {return (HWND)getWindow().getNativeWindowHandle();}
 // Pugl reports Win32 mouse events in client coordinates, including wheel
 // messages. Use the *current child HWND* for every conversion. A host can
 // resize it before DGL has seen a configure event, especially on reattach.
 struct Client {
  int w=0,h=0;
  bool valid()const{return w>0&&h>0;}
  bool operator!=(const Client& other)const{return w!=other.w||h!=other.h;}
  float x(double a)const{return float(a*W/w);}
  float y(double b)const{return float(b*H/h);}
 };
 Client drawn{},gesture{};
 bool refreshHover=true;
 Client client() const {
  RECT r{};
  HWND win=hwnd();
  if(!win||!GetClientRect(win,&r))return {};
  return {int(r.right-r.left),int(r.bottom-r.top)};
 }
 void update(){
  memory->current=v.bank;
  memory->slot[v.bank]=v.values;
  memory->profile[v.bank]=v.profile;
  auto initial=stock(v.profile);v.modified=v.profile.edited||v.profile.bypassEQ||v.profile.tuned();
  for(int i=0;i<N;i++)if(followsPreset(i,v.values)&&fabs(v.values[i]-initial[i])>.5*step[i])v.modified=true;
  repaint();
 }
 void notice(int code){v.notice=code;noticeUntil=now()+2.75;repaint();}
 void hover(int i){
  if(v.hover==i)return;
  v.hover=i;
  setCursor(i<0?kMouseCursorArrow:i==Match?kMouseCursorLeftRight:i<N||isBand(i)?kMouseCursorUpDown:kMouseCursorHand);
  repaint();
 }
 void edit(int i,float value,bool single=true){
  float val=std::clamp(std::round(value/step[i])*step[i],lo[i],hi[i]);
  if(fabs(val-v.values[i])<1e-6)return;
  if(!switching&&(i==Touch||i==Room)&&v.values[LiveMode]<.5f)edit(LiveMode,1);
  if(single)editParameter(i,true);
  v.values[i]=val;
  setParameterValue(i,val);
  if(single)editParameter(i,false);
  if(!switching)update();
 }
 void publish(){
  v.profile.preset=v.preset;
  const auto state=tt::encode(v.profile);
  setState("trace",state.c_str());
  memory->selected.store(v.preset);
 }
 void bandEdit(int id,float value,bool release=false){
  if(!isBand(id))return;
  int i=id-Band;v.focusBand=i;v.notice=0;
  if(release)v.profile.edited&=~(1u<<i);
  else{
   unsigned old=v.profile.edited;float gain=v.profile.band(i);
   v.profile.adjust(i,value);
   if(old==v.profile.edited&&gain==v.profile.band(i))return;
  }
  publish();update();
 }
 void showAdvanced(bool open){
  endDrag();v.advanced=open;v.list=v.help=false;
  v.notice=0;lastId=-1;hover(-1);refreshHover=true;repaint();
 }
 void apply(tt::Profile profile,Patch patch,bool recallLive=false){
  switching=true;v.preset=profile.preset;v.profile=std::move(profile);
  for(int i=0;i<N;i++)if(followsPreset(i,v.values)||(recallLive&&i==LiveMode))edit(i,patch[i]);
  publish();switching=false;update();
 }
 Patch stock(const tt::Profile& p)const{
  return tt::settings(p);
 }
 void selectAmp(int preset){
  auto p=v.profile;
  tt::switchModel(p,preset);
  apply(p,stock(p));
 }
 void cancelTask(bool report=true){
  takeStart=0;
  if(v.taking){memory->take.cancel();v.taking=false;takeId=0;}
  if(job.active())job.cancel();
  if(report)notice(30);
 }
 void importFile(const std::wstring& file){
  if(file.empty()||job.active()||v.taking)return;
  endDrag();v.list=v.help=v.advanced=false;hover(-1);
  if(tt::isVoice(file)){
   tt::Voice voice{};
   if(!tt::readVoice(file,voice)){notice(27);return;}
   apply(voice.profile,voice.patch,true);notice(32);return;
  }
  if(!job.start(file)){notice(28);return;}
  v.waiting=true;v.progress=0;repaint();
 }
 void startTake(){
  if(!v.profile.loaded){notice(29);return;}
  if(v.values[Bypass]>.5f){notice(49);return;}
  takePatch=v.values;
  v.taking=true;v.progress=0;takeId=memory->take.begin();
  takeStart=now();repaint();
 }
 void serviceJob(double t){
  if(v.taking){
   if(t-takeStart>30){cancelTask(false);notice(36);return;}
   int percent=memory->take.percent();
   if(v.progress!=percent){v.progress=percent;repaint();}
   std::vector<tt::Sample> take;double rate=0;
   if(memory->take.read(takeId,take,rate)){
    memory->take.cancel();v.taking=false;takeId=0;
    if(!job.start({},v.profile,std::move(take),rate,takePatch)){takeStart=0;notice(28);return;}
    v.waiting=true;repaint();
   }
  }
  if(job.poll()){
   v.waiting=false;takeStart=0;repaint();
   if(job.error!=tt::Error::Ok){
    if(job.error!=tt::Error::Cancelled)notice(21+int(job.error));
    return;
   }
   endDrag();
   if(job.result.personal){
    v.profile=job.result;publish();
    if(v.values[Match]<1)edit(Match,defaults[Match]);
    update();notice(v.profile.tuned()?52:v.profile.withAmp?53:21);
   }else{
    job.result.withAmp=v.profile.withAmp;
    apply(job.result,stock(job.result));notice(20);
   }
  }
 }
 // Win32 sends drops to the child editor, not the host's global window.
 static LRESULT CALLBACK dropProc(HWND win,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR context){
  auto* editor=reinterpret_cast<AmpEditor*>(context);
  if(msg==WM_SHOWWINDOW&&!wp&&editor->v.advanced){
   // Some hosts hide the existing child instead of creating a new view.
   editor->showAdvanced(false);
  }else if(msg==WM_NCDESTROY){
   RemoveWindowSubclass(win,dropProc,id);editor->dropWindow=nullptr;
  }else if(msg==WM_DROPFILES){
   HDROP drop=reinterpret_cast<HDROP>(wp);
   wchar_t path[32768]{};
   UINT count=DragQueryFileW(drop,0xffffffffu,nullptr,0);
   UINT length=DragQueryFileW(drop,0,nullptr,0);
   if(count==1&&length>0&&length<32768)DragQueryFileW(drop,0,path,32768);
   DragFinish(drop);
   if(*path)editor->importFile(path);else editor->notice(24);
   return 0;
  }
  return DefSubclassProc(win,msg,wp,lp);
 }
 void enableDrop(){
  HWND win=hwnd();if(!win||dropWindow)return;
  if(SetWindowSubclass(win,dropProc,1,reinterpret_cast<DWORD_PTR>(this))){
   dropWindow=win;DragAcceptFiles(win,TRUE);
  }
 }
 void fileDialog(bool save){
  if(inDialog||job.active()||v.taking)return;
  inDialog=true;endDrag();
  if(GetCapture()==hwnd())ReleaseCapture();
  auto path=tt::chooseFile(hwnd(),save);
  inDialog=false;hover(-1);
  if(path.empty())return;
  if(!save)importFile(path);
  else notice(tt::saveVoice(path,v.profile,v.values)?31:33);
 }
 void action(int i){
  if(v.help){v.help=false;hover(-1);repaint();return;}
  if(v.list){
   v.list=false;
   if(i>=Popup&&i<Popup+NP)selectAmp(i-Popup);
   hover(-1);repaint();return;
  }
  if(i==CloseAdvanced||i==Advanced){showAdvanced(i==Advanced);return;}
  v.notice=0;
  if(i==Learn&&(v.waiting||v.taking)){cancelTask();return;}
  if(i==Power&&(v.waiting||v.taking))cancelTask(false);
  if((v.waiting||v.taking)&&i!=Help&&i!=Power&&i!=LockKey)return;
  if(i==LoadFile){fileDialog(false);return;}
  if(i==SaveVoice){fileDialog(true);return;}
  if(i==Learn){startTake();return;}
  if(v.advanced){
   auto& p=v.profile;
   if(i==EQSwitch)p.bypassEQ=!p.bypassEQ;
   else if(i==ResetBands&&p.edited){p.edited=0;notice(54);}
   else if(i==OnlyEQ||i==WithAmp)p.withAmp=i==WithAmp;
   else if(i==ClearTake&&p.personal){
    p.personal=false;p.tuning={};p.ampEQ={};
    p.eq=tt::fit(p.target,tt::baseline(p));notice(55);
   }else return;
   publish();update();return;
  }
  if(i==RecallAI&&v.profile.loaded){selectAmp(v.profile.estimate.family);notice(51);return;}
  if(i==ClearFile){
   if(v.profile.hasEQ()||v.profile.bypassEQ){
    bool mode=v.profile.withAmp;
    v.profile=tt::Profile{};v.profile.preset=v.preset;v.profile.withAmp=mode;
    publish();update();notice(22);
   }
   return;
  }
  int alt=1-v.bank;
  if(i==Choose){v.list=true;hover(-1);}
  if(i==Previous||i==Next){
   int idx=(v.preset+(i==Next?1:NP-1))%NP;selectAmp(idx);
  }
  if(i==BankA+alt){
   v.bank=alt;
   apply(memory->profile[alt],memory->slot[alt]);
  }
  if(i==Copy){memory->slot[alt]=v.values;memory->profile[alt]=v.profile;notice(11);}
  if(i==LockKey){
   const bool enable=v.values[InputLock]<.5f;
   edit(InputLock,enable?1:0);notice(enable?16:17);
  }
  if(i==ClassicKey||i==LiveKey){
   edit(LiveMode,i==LiveKey?1:0);notice(i==LiveKey?19:18);
  }
  if(i==Power)edit(Bypass,v.values[Bypass]>.5?0:1);
  if(i==Reset){selectAmp(v.preset);notice(12);}
  if(i==Help){v.help=true;hover(-1);}
  repaint();
 }
 void endDrag(){
  if(v.drag<0)return;
  int i=v.drag;v.drag=-1;
  if(!isBand(i))editParameter(i,false);
  repaint();
 }
public:
 AmpEditor():UI(),memory(getMemory(getPluginInstancePointer())){
  if(!memory){fallback=std::make_unique<UiMemory>();memory=fallback.get();}
  v.bank=memory->current;v.values=memory->slot[v.bank];v.profile=memory->profile[v.bank];v.preset=memory->selected.load();v.profile.preset=v.preset;
  for(auto& m:memory->peaks)m.store(0,std::memory_order_relaxed);
  setGeometryConstraints(800,525,true,false);
  lastUpdate=now();update();
 }
 ~AmpEditor()override{
  cancelTask(false);endDrag();
  if(dropWindow){DragAcceptFiles(dropWindow,FALSE);RemoveWindowSubclass(dropWindow,dropProc,1);}
 }
 void onDisplay()override{
  HWND win=hwnd();if(!win)return;
  const Client size=client();if(!size.valid())return;
  if(size!=drawn){drawn=size;refreshHover=true;lastId=-1;}
  int w=std::min(size.w,2880),h=std::min(size.h,1620);
  auto* data=panel.draw(w,h,v);if(!data)return;
  BITMAPINFO bm{};bm.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
  bm.bmiHeader.biWidth=w;bm.bmiHeader.biHeight=-h;
  bm.bmiHeader.biPlanes=1;bm.bmiHeader.biBitCount=32;bm.bmiHeader.biCompression=BI_RGB;
  HDC dc=GetDC(win);
  if(dc){
   StretchDIBits(dc,0,0,size.w,size.h,0,0,w,h,data,&bm,DIB_RGB_COLORS,SRCCOPY);
   ReleaseDC(win,dc);
  }
 }
 void stateChanged(const char* key,const char* value)override{
  if(!key||std::strcmp(key,"trace")||!value)return;
  tt::Profile profile;
  if(tt::decode(value,profile)){
   if(!switching&&(v.waiting||v.taking))cancelTask(false);
   v.preset=profile.preset;v.profile=profile;
   if(!switching)update();
  }
 }
 void parameterChanged(uint32_t i,float value)override{
  if(i>=N||!std::isfinite(value)||int(i)==v.drag)return;
  v.values[i]=std::clamp(value,lo[i],hi[i]);
  if(switching)return;
  if((v.taking||v.waiting)&&takeStart>0&&i!=Output&&i!=Match&&i!=InputLock&&i!=Mix&&i!=Room&&i!=Width&&
     std::abs(v.values[i]-takePatch[i])>.01*step[i]){
   cancelTask(false);notice(56);
  }
  update();
 }
 void uiIdle()override{
  double t=now(),dt=t-lastUpdate;if(dt<.026)return;
  lastUpdate=t;enableDrop();serviceJob(t);
  if(v.notice&&t>noticeUntil){v.notice=0;repaint();}
  if(v.drag>=0&&GetCapture()!=hwnd())endDrag();
  const Client size=client();
  if(size.valid()&&size!=drawn)repaint();
  if((refreshHover||v.hover>=0)&&v.drag<0&&size.valid()){
   POINT p{};
   if(GetCursorPos(&p)){
    bool over=WindowFromPoint(p)==hwnd()&&ScreenToClient(hwnd(),&p);
    if(!over||p.x<0||p.y<0||p.x>=size.w||p.y>=size.h)hover(-1);
    else if(refreshHover)hover(v.hit(size.x(p.x),size.y(p.y)));
    refreshHover=false;
   }
  }
  for(int i=0;i<2;i++){
   float q=memory->peaks[i].exchange(0,std::memory_order_relaxed);
   float db=std::max(-90.f,20.f*std::log10(std::max(1e-6f,q)));
   if(db<=-90&&v.db[i]<=-90&&v.hold[i]<=-90)continue;
   v.db[i]=std::max(db,v.db[i]-float(dt*34));
   if(db>=v.hold[i]){v.hold[i]=db;holdUntil[i]=t+.65;}
   else if(t>holdUntil[i])v.hold[i]=std::max(v.db[i],v.hold[i]-float(dt*26));
   repaint();
  }
 }
 bool onMouse(const MouseEvent& e)override{
  const Client size=client();
  if(!size.valid()){endDrag();return false;}
  float x=size.x(e.pos.getX()),y=size.y(e.pos.getY());
  int id=v.hit(x,y);
  if(!e.press){endDrag();hover(id);return true;}
  if(e.button!=kMouseButtonLeft)return false;
  if(size!=gesture)lastId=-1;
  gesture=size;
  if(v.help||v.list||(id>=N&&!isBand(id))){action(id);return true;}
  if(!knob(id)&&!isBand(id))return v.advanced;
  if(id==Match&&!v.advanced&&!v.profile.hasEQ()){notice(29);return true;}
  if((v.taking||v.waiting)&&id!=Output)return true;
  hover(id);v.notice=0;
  double t=now();
  if((id==lastId&&t-lastClick<GetDoubleClickTime()*.001&&fabs(x-clickX)<5&&fabs(y-clickY)<5)||(e.mod&kModifierControl)){
   if(isBand(id))bandEdit(id,0,true);else edit(id,stock(v.profile)[id]);
   lastId=-1;return true;
  }
  lastClick=t;lastId=id;clickX=x;clickY=y;
  v.drag=id;prevY=id==Match?x:y;
  if(isBand(id)){
   v.focusBand=id-Band;accum=v.profile.band(v.focusBand);repaint();return true;
  }
  accum=v.values[id];editParameter(id,true);
  if(id==Match&&!(e.mod&kModifierShift)){
   accum=std::clamp((x-matchLeft(v.advanced))*100/matchSpan(v.advanced),0.f,100.f);edit(id,accum,false);
  }
  return true;
 }
 bool onMotion(const MotionEvent& e)override{
  const Client size=client();
  if(!size.valid()){endDrag();return false;}
  float x=size.x(e.pos.getX()),y=size.y(e.pos.getY());
  int i=v.drag;
  if(i>=0){
   // A resize during a drag must not change the parameter on its own.
   if(size!=gesture){gesture=size;prevY=i==Match?x:y;lastId=-1;return true;}
   if(i==Match){
    if(fabs(x-clickX)>4)lastId=-1;
    accum=std::clamp(accum+(x-prevY)*((e.mod&kModifierShift)?10:100)/matchSpan(v.advanced),0.f,100.f);
    edit(i,accum,false);prevY=x;return true;
   }
   if(fabs(y-clickY)>4)lastId=-1;
   if(isBand(i)){
    if(y!=prevY){
     float step=(e.mod&kModifierShift)?.1f:1.f;
     accum=std::clamp(accum+(prevY-y)*step/bandStep,-6.f,6.f);
     bandEdit(i,accum);prevY=y;
    }
    return true;
   }
   accum=std::clamp(accum+(prevY-y)*(hi[i]-lo[i])/((e.mod&kModifierShift)?1800.f:180.f),lo[i],hi[i]);
   edit(i,accum,false);prevY=y;
  }else hover(v.hit(x,y));
  return true;
 }
 bool onScroll(const ScrollEvent& e)override{
  if(v.drag>=0||v.list||v.help)return false;
  const Client size=client();if(!size.valid())return false;
  int i=v.hit(size.x(e.pos.getX()),size.y(e.pos.getY()));
  float dy=e.delta.getY();
  if(!dy||((v.taking||v.waiting)&&i!=Output))return v.advanced;
  if(isBand(i)){
   hover(i);bandEdit(i,v.profile.band(i-Band)+std::copysign((e.mod&kModifierShift)?.01f:.1f,dy));return true;
  }
  if(!knob(i)||(i==Match&&!v.advanced&&!v.profile.hasEQ()))return v.advanced;
  float amount=(e.mod&kModifierShift)?step[i]:std::max(step[i],(hi[i]-lo[i])*.01f);
  v.notice=0;hover(i);edit(i,v.values[i]+std::copysign(std::max(step[i],float(fabs(dy)*amount)),dy));return true;
 }
 bool onKeyboard(const KeyboardEvent& e)override{
  if(!e.press)return false;
  if(v.advanced){
   if(e.key==kKeyEscape){showAdvanced(false);return true;}
   if(v.taking||v.waiting||v.drag>=0)return false;
   int i=isBand(v.hover)?v.hover-Band:v.focusBand;
   if(e.key==kKeyRight||e.key==kKeyLeft){
    v.focusBand=(i+tt::bands+(e.key==kKeyRight?1:-1))%tt::bands;
    hover(-1);repaint();return true;
   }
   if(e.key==kKeyUp||e.key==kKeyDown){
    float amount=(e.mod&kModifierShift)?.01f:.1f;
    bandEdit(Band+i,v.profile.band(i)+(e.key==kKeyUp?amount:-amount));return true;
   }
   return false;
  }
  if(e.key==kKeyEscape&&(v.list||v.help)){v.list=v.help=false;hover(-1);repaint();return true;}
  if(e.key==kKeyEscape&&(v.taking||v.waiting)){cancelTask();return true;}
  if(v.list){
   if(e.key==kKeyEnter&&v.hover>=Popup){action(v.hover);return true;}
   if(e.key==kKeyLeft||e.key==kKeyRight){
    int item=v.hover>=Popup?v.hover-Popup:v.preset;
    int column=e.key==kKeyRight?menuRows:0;
    hover(Popup+std::min(NP-1,column+item%menuRows));return true;
   }
   if(e.key==kKeyDown||e.key==kKeyUp){
    int item=v.hover>=Popup?v.hover-Popup:v.preset;
    hover(Popup+(item+NP+(e.key==kKeyDown?1:-1))%NP);return true;
   }
  }
  return false;
 }
 void uiFocus(bool focus,CrossingMode mode)override{
  if(!focus){endDrag();v.list=false;hover(-1);repaint();}
  UI::uiFocus(focus,mode);
 }
};
UI* createUI(){return new AmpEditor;}
END_NAMESPACE_DISTRHO
