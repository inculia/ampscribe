#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include "Voice.h"
#include <cstdio>
#include <string>
#include <map>
#include <cmath>
#include <cstring>
#include "factory.h"
#include "component.h"
#include "host.h"
#include "bstream.h"
#include <vector>
#include <algorithm>
#include "audio_processor.h"
#include "edit_controller.h"
using namespace std;
#define CHECK(x) do{if(!(x)){printf("ERROR line %d %s\n",__LINE__,#x);exit(2);}}while(0)
#define OBJ(o) v3_cpp_obj(o)
#define CALL(o,f,...) OBJ(o)->f(o,##__VA_ARGS__)
struct Base {
 virtual int qi(const v3_tuid id,void** p){*p=nullptr;return V3_NO_INTERFACE;}
 virtual unsigned retain(){return 2;}
 virtual unsigned release(){return 1;}
};
struct StateStream:Base{
 vector<char> bytes;int pos=0;
 virtual int read(void* data,int n,int* amount){
  int take=max(0,min(n,int(bytes.size())-pos));
  if(take)memcpy(data,bytes.data()+pos,take);
  pos+=take;if(amount)*amount=take;return take?0:1;
 }
 virtual int write(void* data,int n,int* amount){
  bytes.resize(max(int(bytes.size()),pos+n));memcpy(bytes.data()+pos,data,n);
  pos+=n;if(amount)*amount=n;return 0;
 }
 virtual int seek(int64_t p,int m,int64_t* dst){
  pos=int(p)+(m==0?0:m==1?pos:int(bytes.size()));if(dst)*dst=pos;return 0;
 }
 virtual int tell(int64_t* dst){*dst=pos;return 0;}
};
struct Outputs:Base{
 virtual int count(){return 0;}
 virtual void* get(int){return nullptr;}
 virtual void* add(const unsigned*,int*){return nullptr;}
};
struct Attributes:Base{
 map<string,int64_t> ints;map<string,double> fl;
 virtual int seti(const char*k,int64_t v){ints[k]=v;return 0;}
 virtual int geti(const char*k,int64_t* v){*v=ints[k];return 0;}
 virtual int setf(const char*k,double v){fl[k]=v;return 0;}
 virtual int getf(const char*k,double*v){*v=fl[k];return 0;}
 map<string,wstring> str;
 virtual int sets(const char* k,const int16_t* v){str[k]=(const wchar_t*)v;return 0;}
 virtual int gets(const char* k,int16_t* v,uint32_t n){
 if(!str.count(k))return -1;
 memcpy(v,str[k].c_str(),min<size_t>(n,2*str[k].size()+2));return 0;
 }
 virtual int setb(const char*,const void*,uint32_t){return -1;}
 virtual int getb(const char*,const void**,uint32_t*){return -1;}
};
struct Message final:Base{
 string name;Attributes attrs;int count=1;
 unsigned retain()override{return ++count;}
 unsigned release()override{if(--count==0){delete this;return 0;}return count;}
 virtual const char* get(){return name.c_str();}
 virtual void set(const char* n){name=n;}
 virtual Attributes* attr(){return &attrs;}
};
struct Host:Base{
 int qi(const v3_tuid id,void**p)override{
  if(v3_tuid_match(id,v3_host_application_iid)||v3_tuid_match(id,v3_funknown_iid)){
   *p=this;return 0;
  }return Base::qi(id,p);
 }
 virtual int name(int16_t* t){memcpy(t,L"Lab",8);return 0;}
 virtual int create(v3_tuid id,v3_tuid,void** out){
  if(v3_tuid_match(id,v3_message_iid)){*out=new Message;return 0;}
  *out=nullptr;return V3_NO_INTERFACE;
 }
};
struct Handler:Base{
 int edits=0;map<unsigned,double> values;
 virtual int begin(unsigned){return 0;}
 virtual int perf(unsigned id,double v){values[id]=v;edits++;printf("edit #%u %.5f\n",id,v);return 0;}
 virtual int end(unsigned){return 0;}
 virtual int restart(int){return 0;}
};
struct Frame:Base{
 virtual int resize(v3_plugin_view** v,v3_view_rect* r){return CALL(v,on_size,r);}
};
void pump(int time){
 DWORD t=GetTickCount();
 do{MSG m;while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}Sleep(3);}while(GetTickCount()-t<(DWORD)time);
}
void snapshot(HWND w,const char* path){
 RECT r;GetClientRect(w,&r);int x=r.right,y=r.bottom;
 HDC dc=GetDC(w);HDC mem=CreateCompatibleDC(dc);
 BITMAPINFO bm{};bm.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
 bm.bmiHeader.biWidth=x;bm.bmiHeader.biHeight=-y;bm.bmiHeader.biPlanes=1;bm.bmiHeader.biBitCount=32;
 void* data;HBITMAP img=CreateDIBSection(dc,&bm,DIB_RGB_COLORS,&data,nullptr,0);
 auto old=SelectObject(mem,img);BitBlt(mem,0,0,x,y,dc,0,0,SRCCOPY);GdiFlush();
 auto f=fopen(path,"wb");CHECK(f);fwrite(data,4,x*y,f);fclose(f);
 printf("screenshot %s %dx%d\n",path,x,y);
 SelectObject(mem,old);DeleteObject(img);DeleteDC(mem);ReleaseDC(w,dc);
}
// A resize in the middle of reattaching a view can precede framework notification.
// Withhold just WM_WINDOWPOSCHANGED during this test. The HWND still gets a new
// client area, draws, and receives mouse input in its current coordinate system.
static WNDPROC originalProc;
static LRESULT CALLBACK deferSize(HWND w, UINT msg, WPARAM wp, LPARAM lp){
 if(msg==WM_WINDOWPOSCHANGED)return DefWindowProcW(w,msg,wp,lp);
 return CallWindowProcW(originalProc,w,msg,wp,lp);
}
// Exercise these dialogs only on the test host's own GUI thread.
// A unique name keeps this smoke test from overwriting a user's preset.
static wchar_t choosePath[2048]{};
static bool confirmed=false;
static BOOL CALLBACK fillDialog(HWND hwnd,LPARAM){
 wchar_t title[128]{};GetWindowTextW(hwnd,title,128);
 if(!IsWindowVisible(hwnd)||wcsncmp(title,L"AmpScribe - ",wcslen(L"AmpScribe - "))!=0)return TRUE;
 HWND edit=GetDlgItem(hwnd,0x480);
 if(!edit)edit=GetDlgItem(hwnd,0x47c);
 if(!edit)return TRUE;
 SendMessageW(hwnd,WM_USER+104,0x480,(LPARAM)choosePath);
 SetWindowTextW(edit,choosePath);
 PostMessageW(hwnd,WM_COMMAND,MAKEWPARAM(IDOK,BN_CLICKED),(LPARAM)GetDlgItem(hwnd,IDOK));
 confirmed=true;
 return FALSE;
}
static VOID CALLBACK chooseTimer(HWND,UINT,UINT_PTR timer,DWORD){
 if(!confirmed)EnumThreadWindows(GetCurrentThreadId(),fillDialog,0);
 if(confirmed)KillTimer(nullptr,timer);
}

#include "HostProtocol.h"
int main(){
 setbuf(stdout,nullptr);
 HMODULE h=LoadLibraryW(L"AmpScribe.vst3");
 printf("module %p, error %lu\n",h,GetLastError());CHECK(h);
 CHECK(((bool(*)())GetProcAddress(h,"InitDll"))());
 auto f=((v3_plugin_factory**(*)())GetProcAddress(h,"GetPluginFactory"))();CHECK(f);
 v3_class_info inf{};CHECK(!CALL(f,get_class_info,0,&inf));printf("name: %s\n",inf.name);
 if(GetFileAttributesW(L"CheckProtocol")!=INVALID_FILE_ATTRIBUTES){
  protocol(f,inf);
  CHECK(((bool(*)())GetProcAddress(h,"ExitDll"))());CHECK(FreeLibrary(h));
  footprint("dll-unloaded",0);
  return 0;
 }
 v3_component** obj=nullptr;
 CHECK(!CALL(f,create_instance,inf.class_id,v3_component_iid,(void**)&obj));
 Host host;Handler handler;Frame frame;
 CHECK(!v3_cpp_obj_initialize(obj,(v3_funknown**)&host));
 v3_audio_processor** proc=nullptr;v3_edit_controller** ctrl=nullptr;
 CHECK(!v3_cpp_obj_query_interface(obj,v3_audio_processor_iid,&proc));
 CHECK(!v3_cpp_obj_query_interface(obj,v3_edit_controller_iid,&ctrl));
 CHECK(!CALL(ctrl,set_component_handler,(v3_component_handler**)&handler));
 printf("params %d\n",CALL(ctrl,get_parameter_count));
 const int paramCount=20,tail=12000;
 CHECK(CALL(ctrl,get_parameter_count)==paramCount);
 for(int i=0;i<paramCount;i++){
  v3_param_info info{};
  CHECK(!CALL(ctrl,get_parameter_info,i,&info)&&int(info.param_id)==i);
  CHECK(info.title[0]&&info.default_normalised_value>=0&&info.default_normalised_value<=1);
  if(i==13)CHECK(info.flags&V3_PARAM_IS_BYPASS);
  if(i==16||i==17)CHECK(info.step_count==1&&info.default_normalised_value==1.);
 }
 CHECK(!CALL(proc,can_process_sample_size,0));
 v3_speaker_arrangement stereo=V3_SPEAKER_L|V3_SPEAKER_R,mono=V3_SPEAKER_M;
 CHECK(!CALL(proc,set_bus_arrangements,&stereo,1,&stereo,1));
 v3_process_setup setup{0,0,512,48000};
 CHECK(!CALL(proc,setup_processing,&setup));
 CHECK(!CALL(obj,set_active,1));CHECK(!CALL(proc,set_processing,1));
 auto view=CALL(ctrl,create_view,"editor");CHECK(view);
 v3_view_rect size{};CHECK(!CALL(view,get_size,&size));printf("VST size %dx%d\n",size.right,size.bottom);
 CHECK(!CALL(view,set_frame,(v3_plugin_frame**)&frame));
 HWND parent=CreateWindowExW(0,L"STATIC",L"AmpScribe test",WS_POPUP|WS_VISIBLE,0,0,size.right,size.bottom,0,0,GetModuleHandleW(0),0);
 CHECK(parent);
 CHECK(!CALL(view,attached,parent,"HWND"));pump(160);
 HWND w=GetWindow(parent,GW_CHILD);CHECK(w);
 float data[4][512]{};float* chans[]={data[0],data[1],data[2],data[3]};
 v3_audio_bus_buffers in{2,0,{chans}},out{2,0,{chans+2}};
 v3_process_data pd{0,0,512,1,1,&in,&out};
 Outputs q;pd.output_params=(v3_param_changes**)&q;
 auto process=[&](){
  double e=0;
  for(int j=0;j<40;j++){
   for(int i=0;i<512;i++)data[0][i]=data[1][i]=.145*sin((i+j*512)*.056)+.09*sin((i+j*512)*.133);
   CHECK(!CALL(proc,process,&pd));
   for(float a:data[2]){CHECK(isfinite(a));e+=a*a;}
  }
  printf("sum: %.4f\n",e);CHECK(e>0.5);pump(75);
 };
 CHECK(CALL(proc,get_tail_samples)==tail&&CALL(proc,get_latency_samples)==0);
 SetCursorPos(12,12);pump(45);
 process();snapshot(w,"start.raw");
 auto get=[&](int i){double val=CALL(ctrl,get_parameter_normalised,i);return CALL(ctrl,normalised_parameter_to_plain,i,val);};
 auto click=[&](int x,int y,int dy=0){
  POINT pt{x,y};ClientToScreen(w,&pt);SetCursorPos(pt.x,pt.y);pump(30);
  SendMessage(w,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
  if(dy)SendMessage(w,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(x,y+dy));
  SendMessage(w,WM_LBUTTONUP,0,MAKELPARAM(x,y+dy));pump(85);
 };
 auto wheel=[&](int x,int y,int delta){
  POINT pt{x,y};ClientToScreen(w,&pt);SetCursorPos(pt.x,pt.y);pump(15);
  SendMessage(w,WM_MOUSEWHEEL,MAKEWPARAM(0,delta),MAKELPARAM(pt.x,pt.y));pump(32);
 };
 auto sizeIs=[&](int x,int y){
  RECT r{};CHECK(GetClientRect(w,&r));
  if(r.right!=x||r.bottom!=y)printf("client size %ld x %ld expected %d x %d\n",r.right,r.bottom,x,y);
  CHECK(r.right==x&&r.bottom==y);
 };
 auto delayedResize=[&](){
  sizeIs(960,630);
  SetWindowPos(parent,0,70,31,1200,788,SWP_NOZORDER);
  originalProc=(WNDPROC)SetWindowLongPtrW(w,GWLP_WNDPROC,(LONG_PTR)deferSize);CHECK(originalProc);
  CHECK(SetWindowPos(w,0,0,0,1200,788,SWP_NOZORDER));
  sizeIs(1200,788);
  RedrawWindow(w,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW);pump(160);
  snapshot(w,"delayed.raw");
  CHECK(get(13)<.5);
  click(1112,45);printf("before resize notification, power bypass %.2f\n",get(13));CHECK(get(13)>.5);
  click(1112,45);CHECK(get(13)<.5);
  wheel(1081,343,-120);CHECK(get(8)<.7);
  click(1008,45);CHECK(fabs(get(8)-1)<.1);
  click(311,343,-45);CHECK(fabs(get(1)-14.6)<.15);
  click(1008,45);CHECK(fabs(get(1)-5)<.1);
  click(500,45);click(464,185);CHECK(fabs(get(1)-13)<.1);
  click(334,45);CHECK(fabs(get(1)-5)<.1);
  CHECK(SetWindowLongPtrW(w,GWLP_WNDPROC,(LONG_PTR)originalProc));
  SetWindowPos(parent,0,0,0,960,630,SWP_NOZORDER);
  SetWindowPos(w,0,0,0,960,630,SWP_NOZORDER);
  pump(50);sizeIs(960,630);
  puts("deferred resize click, wheel, drag and list OK");
 };
 delayedResize();
 auto render=[&](int n,bool original=false,int input=-1){
  string path="di"+to_string(input<0?n:input)+".bin";
  if(GetFileAttributesA(path.c_str())==INVALID_FILE_ATTRIBUTES)return;
  CHECK(!CALL(proc,set_processing,0));CHECK(!CALL(obj,set_active,0));
  CHECK(!CALL(obj,set_active,1));CHECK(!CALL(proc,set_processing,1));
  auto src=fopen(path.c_str(),"rb");
  auto dst=fopen(((original?"classic":"wet")+to_string(n)+".bin").c_str(),"wb");
  CHECK(src&&dst);
  while((pd.nframes=fread(data[0],4,512,src))>0){
   memcpy(data[1],data[0],4*pd.nframes);
   CHECK(!CALL(proc,process,&pd));
   for(int j=0;j<pd.nframes;j++){
    fwrite(&data[2][j],4,1,dst);fwrite(&data[3][j],4,1,dst);
   }
  }
  fclose(src);fclose(dst);pd.nframes=512;
 };
 auto profile=[&](){
  StateStream state;CHECK(!CALL(obj,get_state,(v3_bstream**)&state));
  string str(state.bytes.begin(),state.bytes.end());auto start=str.find("TA2");
  if(start==str.npos)start=str.find("TA1");
  CHECK(start!=str.npos);
  auto last=str.find_first_not_of("0123456789ABCDEF",start+3);
  tt::Profile result;
  CHECK(tt::decode(str.substr(start,last-start),result));
  return result;
 };
 auto drop=[&](const wchar_t* file){
  wchar_t full[32768]{};
  CHECK(GetFullPathNameW(file,32768,full,nullptr));
  size_t count=(wcslen(full)+2)*sizeof(wchar_t);
  HGLOBAL h=GlobalAlloc(GHND,sizeof(DROPFILES)+count);CHECK(h);
  auto data=(DROPFILES*)GlobalLock(h);CHECK(data);
  data->pFiles=sizeof(DROPFILES);data->fWide=TRUE;
  memcpy(data+1,full,count);GlobalUnlock(h);
  SendMessageW(w,WM_DROPFILES,(WPARAM)h,0);pump(100);
 };
 auto waitFor=[&](auto fn){
  for(int n=0;n<150;n++){if(fn())return;pump(40);}
  snapshot(w,"failed.raw");puts("Wait for state timed out");CHECK(fn());
 };
 auto playTake=[&](const char* path,bool capture){
  if(auto src=fopen(path,"rb")){
   for(int i=0;i<530;i++){
    if(fread(data[0],4,512,src)!=512){rewind(src);CHECK(fread(data[0],4,512,src)==512);}
    memcpy(data[1],data[0],4*512);
    CHECK(!CALL(proc,process,&pd));
    if(i==225){pump(90);snapshot(w,capture?"learning.raw":"advanced-learn.raw");}
    if(i%40==0)pump(35);
   }
   fclose(src);
  }else for(int i=0;i<16;i++)process();
  waitFor([&]{return profile().personal;});
 };
 // Optional two-run migration check. Run this host with the old module
 // first, then the new one. Only the host state travels between runs.
 // For a profile with manual EQ, add CheckTA2 in both folders to include a pinned band.
 if(GetFileAttributesW(L"CheckLegacy")!=INVALID_FILE_ATTRIBUTES){
  const bool extended=GetFileAttributesW(L"CheckTA2")!=INVALID_FILE_ATTRIBUTES;
  StateStream project;
  if(auto src=fopen("Legacy.state","rb")){
   project.bytes.resize(65536);
   auto n=fread(project.bytes.data(),1,project.bytes.size(),src);
   CHECK(n&&n<project.bytes.size()&&!ferror(src));fclose(src);project.bytes.resize(n);
   CHECK(!CALL(obj,set_state,(v3_bstream**)&project));pump(155);
   CHECK(profile().personal);
   if(extended){
    CHECK(profile().edited==(1u<<8)&&profile().hasDynamics);
   }else CHECK(!profile().tuned()&&profile().edited==0);
   CHECK(fabs(get(Input)-4)<.01&&get(InputLock)==1&&fabs(get(Match)-50)<.01);
   render(31);puts("restored legacy project without a reference file OK");
  }else{
   drop(L"Reference.mp3");waitFor([&]{return profile().loaded;});
   click(95,274,-15);click(527,126);click(720,113);playTake("di3.bin",true);
   if(extended){
    click(601,607);click(578,250,-45);click(883,66);
    CHECK(profile().edited==(1u<<8)&&profile().hasDynamics);
   }
   CHECK(tt::encode(profile()).substr(0,3)==(extended?"TA2":"TA1"));
   CHECK(!CALL(obj,get_state,(v3_bstream**)&project));
   auto dest=fopen("Legacy.state","wb");CHECK(dest);
   CHECK(fwrite(project.bytes.data(),1,project.bytes.size(),dest)==project.bytes.size());CHECK(!fclose(dest));
   render(30);puts("saved legacy calibrated project OK");
  }
  CHECK(!CALL(view,removed));CALL(view,set_frame,nullptr);v3_cpp_obj_unref(view);
  DestroyWindow(parent);CALL(proc,set_processing,0);CALL(obj,set_active,0);
  v3_cpp_obj_unref(proc);v3_cpp_obj_unref(ctrl);v3_cpp_obj_terminate(obj);v3_cpp_obj_unref(obj);v3_cpp_obj_unref(f);
  ((bool(*)())GetProcAddress(h,"ExitDll"))();FreeLibrary(h);return 0;
 }
 // Advanced is a transient modal surface. A modifier or a wheel must
 // never touch a knob behind it, even when no reference has been opened.
 auto advanced=[&](){click(601,607);};
 auto closeAdvanced=[&](){click(883,66);};
 auto key=[&](int code){
  const LPARAM scan=1|(MapVirtualKey(code,MAPVK_VK_TO_VSC)<<16)|((code>=VK_LEFT&&code<=VK_DOWN)?0x01000000:0);
  SendMessageW(w,WM_KEYDOWN,code,scan);
  SendMessageW(w,WM_KEYUP,code,scan|0xc0000000);pump(55);
 };
 // Compare all factory sounds to the portable audition renderer. The same
 // real input is shared by every test, including wraparound to the first amp.
 if(GetFileAttributesW(L"di40.bin")!=INVALID_FILE_ATTRIBUTES){
  for(int i=0;i<NP;i++){
   CHECK(profile().preset==i&&!profile().loaded);
   render(40+i,false,40);
   click(573,36);
  }
  CHECK(profile().preset==0&&!profile().loaded);
  puts("all factory Windows renders and next wraparound OK");
 }
 auto eqBefore=tt::encode(profile());
 advanced();sizeIs(960,630);CHECK(tt::encode(profile())==eqBefore);
 snapshot(w,"advanced-empty.raw");
 click(130,250,-30);CHECK(profile().pinned(0)&&fabs(profile().band(0)-2)<.01);
 click(858,250,45);CHECK(profile().pinned(13)&&fabs(profile().band(13)+3)<.01);
 wheel(522,250,120);CHECK(profile().pinned(7)&&fabs(profile().band(7)-.1)<.01);
 CHECK(fabs(get(1)-5)<.01&&fabs(get(9)+1)<.01&&fabs(get(8)-1)<.01);
 click(130,250);click(130,250);CHECK(!profile().pinned(0)&&profile().pinned(13));
 click(641,65);CHECK(profile().bypassEQ&&profile().audible()==tt::Curve{});
 click(641,65);CHECK(!profile().bypassEQ&&fabs(profile().audible()[13]+3)<.01);
 click(741,118);CHECK(fabs(get(18)-50)<.1);
 click(774,63);CHECK(!profile().edited);
 click(15,18);click(806,35);CHECK(fabs(get(18)-82)<.1&&tt::encode(profile())==eqBefore);
 advanced();click(242,250);key(VK_RIGHT);key(VK_UP);
 CHECK(profile().edited==(1u<<3));key(VK_ESCAPE);click(806,35);CHECK(!profile().edited);
 advanced();click(298,250,15);CHECK(profile().pinned(3));
 ShowWindow(w,SW_HIDE);pump(40);ShowWindow(w,SW_SHOWNA);pump(120);
 CHECK(profile().pinned(3));click(806,35);CHECK(!profile().edited);
 puts("arrow keys, escape and hidden window reopened with advanced closed OK");
 puts("advanced manual EQ, first and last bands, EQ switch, MATCH, reset and click outside OK");
 StateStream matchedProject;
 bool hasReference=GetFileAttributesW(L"Reference.mp3")!=INVALID_FILE_ATTRIBUTES;
 if(hasReference){
  CHECK(!profile().loaded);
  click(95,274,-24);CHECK(fabs(get(0)-6.4)<.1);
  drop(L"Reference.mp3");
  waitFor([&]{return profile().loaded;});
  auto first=profile();
  CHECK(fabs(get(0)-6.4)<.1&&fabs(get(18)-patches[first.preset].values[Match])<.1&&first.name=="Reference.mp3");
  printf("imported %s duration %.1f preset %d width %d trim %.1f\n",first.name.c_str(),first.tenths*.1,first.preset,first.width,get(0));
  CHECK(first.estimate.family==first.preset);
  CHECK(fabs(get(1)-first.estimate.drive10*.1)<.06&&fabs(get(19)-first.estimate.sparkle)<.1);
  click(573,36);CHECK(profile().preset!=first.preset);
  click(335,115);CHECK(profile().preset==first.preset&&fabs(get(0)-6.4)<.1);
  CHECK(fabs(get(1)-first.estimate.drive10*.1)<.06&&fabs(get(19)-first.estimate.sparkle)<.1);
  first=profile();
  click(95,274);click(95,274);CHECK(fabs(get(0))<.01);
  process();snapshot(w,"matched.raw");
  render(3);
  if(GetFileAttributesW(L"Recalled.ttai")!=INVALID_FILE_ATTRIBUTES){
   click(915,116);CHECK(!profile().loaded);
   drop(L"Recalled.ttai");waitFor([&]{return profile().loaded;});
   CHECK(profile().eq==first.eq&&profile().preset==first.preset);
   render(5);process();snapshot(w,"recalled.raw");
   first=profile();
   puts("preset from native analyzer matches the Windows import");
  }
  click(432,126);CHECK(get(18)==0);render(3,true);
  click(622,126);CHECK(fabs(get(18)-100)<.1);
  wheel(575,126,-120);CHECK(fabs(get(18)-99)<.1);
  click(594,126);CHECK(fabs(get(18)-85)<.1);
  click(688,37);CHECK(!profile().loaded);
  click(647,37);CHECK(tt::encode(profile())==tt::encode(first));
  click(720,113);pump(120);snapshot(w,"learn.raw");click(720,113);CHECK(!profile().personal);
  click(720,113);
  playTake("di3.bin",true);
  CHECK(profile().target==first.target);
  process();snapshot(w,"personal.raw");render(4);
  auto learned=profile();
  const double drive=get(1),touch=get(14),sag=get(6);
  advanced();snapshot(w,"advanced-take.raw");
  click(219,490);CHECK(!profile().withAmp&&!profile().tuned()&&profile().automatic()==learned.eq);
  click(330,490);CHECK(tt::encode(profile())==tt::encode(learned));
  CHECK(get(1)==drive&&get(14)==touch&&get(6)==sag);
  wheel(578,250,120);CHECK(profile().edited==(1u<<8));snapshot(w,"advanced.raw");
  closeAdvanced();
  click(688,37);CHECK(!profile().loaded&&!profile().edited);
  click(647,37);CHECK(profile().personal&&profile().pinned(8));
  CHECK(!CALL(obj,get_state,(v3_bstream**)&matchedProject));
  auto voice=profile();
 CHECK(voice.edited==(1u<<8));
  if(GetFileAttributesW(L"DialogTests")!=INVALID_FILE_ATTRIBUTES){
   auto enter=[&](const wchar_t* path,int x){
    confirmed=false;CHECK(GetFullPathNameW(path,2048,choosePath,nullptr));
    UINT_PTR timer=SetTimer(nullptr,0,170,chooseTimer);CHECK(timer);
    click(x,115);KillTimer(nullptr,timer);CHECK(confirmed);pump(175);
   };
   wstring name=L"AmpScribe-"+to_wstring(GetTickCount64())+L".ttai";
   CHECK(GetFileAttributesW(name.c_str())==INVALID_FILE_ATTRIBUTES);
   enter(name.c_str(),832);
   CHECK(GetFileAttributesW(name.c_str())!=INVALID_FILE_ATTRIBUTES);
   click(915,116);CHECK(!profile().loaded);
   click(95,274,-15);CHECK(fabs(get(0)-4)<.1);
   enter(name.c_str(),151);waitFor([&]{return profile().personal;});
   CHECK(tt::encode(profile())==tt::encode(voice));CHECK(fabs(get(0)-4)<.1);
   click(142,194);CHECK(get(17)==0);
   drop(name.c_str());CHECK(fabs(get(0))<.1);
   click(142,194);CHECK(get(17)==1);
   puts("native open/save and .ttai locked and unlocked recall OK");
  }
  if(GetFileAttributesW(L"\u30ae\u30bf\u30fc.flac")!=INVALID_FILE_ATTRIBUTES){
   drop(L"\u30ae\u30bf\u30fc.flac");
   waitFor([&]{return profile().loaded&&profile().name.find(".flac")!=string::npos;});
   snapshot(w,"flac.raw");auto flac=profile();CHECK(flac.width==0);
   drop(L"Low.wav");waitFor([&]{return profile().name=="Low.wav";});
   for(int j=0;j<tt::bands;j++)CHECK(fabs(profile().target[j]-flac.target[j])<.06);
   auto good=tt::encode(profile());
   drop(L"Silence.wav");pump(210);CHECK(tt::encode(profile())==good);
   drop(L"Invalid.ttai");pump(100);CHECK(tt::encode(profile())==good);
   drop(L"Bad.mp3");pump(220);CHECK(tt::encode(profile())==good);
   matchedProject.pos=0;CHECK(!CALL(obj,set_state,(v3_bstream**)&matchedProject));pump(160);
   CHECK(tt::encode(profile())==tt::encode(voice));
   puts("WAV, Unicode FLAC, silence and malformed inputs OK");
  }
  drop(L"no-such-audio.wav");pump(300);CHECK(tt::encode(profile())==tt::encode(voice));
  click(915,116);CHECK(!profile().loaded);
  matchedProject.pos=0;CHECK(!CALL(obj,set_state,(v3_bstream**)&matchedProject));pump(220);
  CHECK(tt::encode(profile())==tt::encode(voice));
  advanced();click(831,489);CHECK(!profile().personal&&!profile().tuned()&&profile().pinned(8));
  closeAdvanced();
  click(573,36);CHECK(profile().loaded&&!profile().personal);
  click(915,116);CHECK(!profile().loaded);
  click(400,34);click(359,88);CHECK(fabs(get(1)-5)<.1);
  puts("reference, match slider, calibrated take, A/B and profile recall OK");
 }

 render(0);render(2);
 CHECK(get(17)==1&&get(16)==1&&get(0)==0);
 click(715,607);CHECK(get(16)==0);
 render(0,true);render(2,true);snapshot(w,"classic.raw");
 CHECK(fabs(get(14)-53)<.1&&fabs(get(15)-23)<.1);
 click(618,453,-18);CHECK(get(16)==1&&fabs(get(14)-63)<.1);
 click(711,453,-36);CHECK(fabs(get(15)-43)<.1);
 click(806,35);CHECK(fabs(get(14)-53)<.1&&fabs(get(15)-23)<.1);
 click(95,274,-24);
 double trim=get(0);CHECK(fabs(trim-6.4)<.1);
 click(573,36);CHECK(fabs(get(0)-trim)<.01&&fabs(get(1)-13)<.1);
 click(267,36);CHECK(fabs(get(0)-trim)<.01);
 click(400,34);click(371,147);CHECK(fabs(get(0)-trim)<.01&&fabs(get(1)-13)<.1);
 click(688,37);CHECK(fabs(get(0)-trim)<.01&&fabs(get(1)-5)<.1);
 click(647,37);CHECK(fabs(get(0)-trim)<.01&&fabs(get(1)-13)<.1);
 click(806,35);CHECK(fabs(get(0)-trim)<.01);
 click(267,36);CHECK(fabs(get(0)-trim)<.01);
 StateStream locked,unlocked;
 CHECK(!CALL(obj,get_state,(v3_bstream**)&locked));
 click(142,194);CHECK(get(17)==0&&fabs(get(0)-trim)<.01);
 click(573,36);CHECK(fabs(get(0))<.1);click(267,36);
 click(95,274,15);CHECK(fabs(get(0)+4)<.1);
 click(688,37);CHECK(fabs(get(0)-trim)<.01);
 click(647,37);CHECK(fabs(get(0)+4)<.1);
 click(715,607);CHECK(get(16)==0);
 CHECK(!CALL(obj,get_state,(v3_bstream**)&unlocked));
 click(142,194);click(784,607);CHECK(get(17)==1&&get(16)==1);
 unlocked.pos=0;CHECK(!CALL(obj,set_state,(v3_bstream**)&unlocked));pump(175);
 CHECK(get(17)==0&&get(16)==0&&fabs(get(0)+4)<.1);
 locked.pos=0;CHECK(!CALL(obj,set_state,(v3_bstream**)&locked));pump(175);
 CHECK(get(17)==1&&get(16)==1&&fabs(get(0)-trim)<.01);
 click(142,194);CHECK(get(17)==0);click(142,194);CHECK(get(17)==1);snapshot(w,"lock.raw");
 click(95,274);click(95,274);CHECK(fabs(get(0))<.1);
 puts("Live, Touch, Room, Input Lock, A/B, reset and two state round trips OK");
 click(249,274,55);snapshot(w,"drag.raw");printf("edits %d\n",handler.edits);
 click(400,34);snapshot(w,"list.raw");click(371,147);
 process();snapshot(w,"low.raw");render(1);
 click(715,607);render(1,true);click(784,607);
 StateStream stream;
 CHECK(!CALL(obj,get_state,(v3_bstream**)&stream));printf("saved %d bytes\n",stream.pos);
 CHECK(fabs(get(1)-13)<.1);
 click(571,33);CHECK(fabs(get(1)-4)<.1);
 stream.pos=0;CHECK(!CALL(obj,set_state,(v3_bstream**)&stream));pump(200);
 printf("restored drive %.4f\n",get(1));CHECK(fabs(get(1)-13)<.1);
 snapshot(w,"recall.raw");
 click(249,274,-25);CHECK(get(1)>18);
 click(249,274);click(249,274);CHECK(fabs(get(1)-13)<.1);
 click(688,37);CHECK(fabs(get(1)-5)<.1);click(647,37);CHECK(fabs(get(1)-13)<.1);

 click(748,35);click(688,37);CHECK(fabs(get(1)-13)<.1);click(890,34);pump(30);
 CHECK(get(13)>.5);
 process();for(int i=0;i<512;i++)CHECK(data[0][i]==data[2][i]);
 snapshot(w,"off.raw");
 click(890,34);click(890,610);snapshot(w,"help.raw");click(800,127);
 v3_view_rect next{0,0,1440,945};SetWindowPos(parent,0,0,0,1440,945,SWP_NOZORDER);
 CHECK(!CALL(view,on_size,&next));pump(150);click(373,411,-52);process();snapshot(w,"large.raw");
 CHECK(fabs(get(1)-22.2)<.15);
 click(1209,54);CHECK(fabs(get(1)-13)<.1);
 CHECK(!CALL(view,removed));CALL(view,set_frame,nullptr);v3_cpp_obj_unref(view);
 view=CALL(ctrl,create_view,"editor");CHECK(view);CHECK(!CALL(view,set_frame,(v3_plugin_frame**)&frame));
 CHECK(!CALL(view,attached,parent,"HWND"));pump(120);
 w=GetWindow(parent,GW_CHILD);CHECK(w);snapshot(w,"reopen.raw");

 CHECK(handler.edits>5);
 POINT pt{95,274};ClientToScreen(w,&pt);SetCursorPos(pt.x,pt.y);pump(45);
 SendMessage(w,WM_MOUSEWHEEL,MAKEWPARAM(0,120),MAKELPARAM(pt.x,pt.y));pump(80);
 printf("wheel %.4f\n",get(0));CHECK(get(0)>0);
 // Exercise VST3 scale negotiation and nonzero parent origins independently.
 // Test each control with wheel messages in screen coordinates, plus clicks,
 // drags, the popup and a newly created editor after a scale change.
 auto scaleView=[&](float factor,bool preAttach=false){
  v3_plugin_view_content_scale** sc=nullptr;
  CHECK(!v3_cpp_obj_query_interface(view,v3_plugin_view_content_scale_iid,&sc));
  int rv=CALL(sc,set_content_scale_factor,factor);
  CHECK(rv==V3_OK||(preAttach&&rv==V3_NOT_INITIALIZED));
  v3_cpp_obj_unref(sc);
 };
 auto verifyControls=[&](int width,int height){
  sizeIs(width,height);
  auto xx=[&](int x){return MulDiv(x,width,960);};
  auto yy=[&](int y){return MulDiv(y,height,630);};
  auto press=[&](int x,int y,int dy=0){click(xx(x),yy(y),yy(dy));};
  struct Knob {int id,x,y;};
  const Knob knobs[]={{0,95,274},{1,249,274},{4,403,274},{9,557,274},{19,711,274},{8,865,274},
   {11,52,453},{2,143,453},{6,234,453},{3,333,453},{10,425,453},{5,517,453},{14,618,453},{15,711,453},{12,814,453},{7,907,453}
  };
  for(auto knob:knobs){
   double before=get(knob.id);
   const int dir=(knob.id==7)?-120:120;
   wheel(xx(knob.x),yy(knob.y),dir);
   if(fabs(before-get(knob.id))<.001)printf("wheel miss on %d at %d,%d\n",knob.id,xx(knob.x),yy(knob.y));
   CHECK(fabs(before-get(knob.id))>.001);
   wheel(xx(knob.x),yy(knob.y),-dir);
   CHECK(fabs(before-get(knob.id))<.11);
  }
  double input=get(0);
  press(890,36);CHECK(get(13)>.5);press(890,36);CHECK(get(13)<.5);
  press(400,34);press(365,445);CHECK(fabs(get(1)-26)<.1);
  press(400,34);press(715,174);CHECK(fabs(get(1)-36)<.1);
  // Both columns and the bottom edge, including a rescaled/reopened editor.
  for(int i=0;i<NP;i++){
   press(400,34);press(i<6?240:715,104+68*(i%6));
   CHECK(profile().preset==i&&fabs(get(1)-patches[i].values[Drive])<.1);
  }
  press(400,34);press(715,445);CHECK(profile().preset==NP-1);
  press(400,34);key(VK_LEFT);key(VK_DOWN);key(VK_RETURN);CHECK(profile().preset==5);
  press(400,34);press(356,148);CHECK(fabs(get(1)-13)<.1);
  press(711,274,-36);CHECK(fabs(get(19)-80)<1.1);
  press(249,274,-31);CHECK(fabs(get(1)-21.3)<.22);
  press(806,35);CHECK(fabs(get(1)-13)<.1);
  CHECK(fabs(input-get(0))<.01&&get(17)==1);
  press(142,194);CHECK(get(17)==0);press(142,194);CHECK(get(17)==1);
  press(715,607);CHECK(get(16)==0);press(784,607);CHECK(get(16)==1);
  press(600,607);
  press(858,250,-30);CHECK(profile().pinned(13)&&fabs(profile().band(13)-2)<.09);
  wheel(xx(130),yy(250),-120);CHECK(profile().pinned(0));
  CHECK(profile().edited==((1u<<13)|1));
  press(775,66);CHECK(!profile().edited);press(882,65);
  CHECK(fabs(input-get(0))<.01&&get(17)==1);
  printf("all controls passed at %dx%d\n",width,height);
 };
 for(int pct:{125,175,200,150,100}){
  int nx=960*pct/100,ny=630*pct/100;
  scaleView(.01f*pct);SetWindowPos(parent,0,pct==200?0:39,pct==200?0:23,nx,ny,SWP_NOZORDER);
  v3_view_rect r{19,31,19+nx,31+ny};CHECK(!CALL(view,on_size,&r));pump(135);
  verifyControls(nx,ny);
 }
 // Reattach the editor at 125% after closing a 100% view.
 advanced();click(186,250,-15);CHECK(profile().pinned(1));
 CHECK(!CALL(view,removed));CALL(view,set_frame,nullptr);v3_cpp_obj_unref(view);
 view=CALL(ctrl,create_view,"editor");CHECK(view);CHECK(!CALL(view,set_frame,(v3_plugin_frame**)&frame));
 scaleView(1.25f,true);
 v3_view_rect reopenSize{};CHECK(!CALL(view,get_size,&reopenSize));
 CHECK(reopenSize.right==1200&&abs(reopenSize.bottom-788)<=1);
 SetWindowPos(parent,0,92,40,1200,788,SWP_NOZORDER);
 CHECK(!CALL(view,attached,parent,"HWND"));pump(180);
 w=GetWindow(parent,GW_CHILD);CHECK(w);
 CHECK(profile().pinned(1));
 // First click after reattach must reach the main reset, not the overlay.
 click(1008,45);CHECK(!profile().edited);
 verifyControls(1200,reopenSize.bottom);
 puts("close and reattach at new scale OK");
 // Also exercise normal OS mouse routing after reopening the editor.
 // Only send a click if the pointer is over our own child window.
 auto routedClick=[&](int x,int y){
  POINT pt{x,y};CHECK(ClientToScreen(w,&pt));CHECK(SetCursorPos(pt.x,pt.y));pump(65);
  POINT real{};CHECK(GetCursorPos(&real)&&real.x==pt.x&&real.y==pt.y&&WindowFromPoint(real)==w);
  INPUT press[2]{};press[0].type=press[1].type=INPUT_MOUSE;
  press[0].mi.dwFlags=MOUSEEVENTF_LEFTDOWN;press[1].mi.dwFlags=MOUSEEVENTF_LEFTUP;
  CHECK(SendInput(2,press,sizeof(INPUT))==2);pump(100);
 };
 routedClick(1113,45);CHECK(get(13)>.5);routedClick(1113,45);CHECK(get(13)<.5);
 routedClick(500,45);routedClick(461,185);CHECK(fabs(get(1)-13)<.1);
 routedClick(178,243);CHECK(get(17)==0);
 routedClick(894,759);CHECK(get(16)==0);
 routedClick(981,759);CHECK(get(16)==1);
 routedClick(178,243);CHECK(get(17)==1);
 puts("routed OS clicks on reopened view OK");

 CHECK(!CALL(view,removed));CALL(view,set_frame,nullptr);v3_cpp_obj_unref(view);
 DestroyWindow(parent);
 CALL(proc,set_processing,0);CALL(obj,set_active,0);
 for(int nout:{1,2}){
  auto dest=nout==1?mono:stereo;
  CHECK(!CALL(proc,set_bus_arrangements,&mono,1,&dest,1));
  v3_speaker_arrangement chan;
  CHECK(!CALL(proc,get_bus_arrangement,0,0,&chan)&&chan==mono);
  CHECK(!CALL(proc,get_bus_arrangement,1,0,&chan)&&chan==dest);
  v3_bus_info bi{};
  CHECK(!CALL(obj,get_bus_info,0,0,0,&bi)&&bi.channel_count==1);
  CHECK(!CALL(obj,get_bus_info,0,1,0,&bi)&&bi.channel_count==nout);
  CHECK(!CALL(proc,setup_processing,&setup));
  CHECK(!CALL(obj,set_active,1));CHECK(!CALL(proc,set_processing,1));
  in.num_channels=1;out.num_channels=nout;
  chans[1]=nullptr;chans[3]=nout==1?nullptr:data[3];
  process();
  if(nout==2){
   double r=0;for(float y:data[3])r+=y*y;
   CHECK(r>.1);printf("Mono to stereo, right energy %f\n",r);
  }
  printf("mono to %d output(s) ok\n",nout);
  CHECK(!CALL(proc,set_processing,0));CHECK(!CALL(obj,set_active,0));
 }
 v3_cpp_obj_unref(proc);v3_cpp_obj_unref(ctrl);v3_cpp_obj_terminate(obj);v3_cpp_obj_unref(obj);
 // Restore state in a completely new instance, as when loading a project.
 CHECK(!CALL(f,create_instance,inf.class_id,v3_component_iid,(void**)&obj));
 CHECK(!v3_cpp_obj_initialize(obj,(v3_funknown**)&host));
 CHECK(!v3_cpp_obj_query_interface(obj,v3_edit_controller_iid,&ctrl));
 CHECK(!CALL(ctrl,set_component_handler,(v3_component_handler**)&handler));
 unlocked.pos=0;CHECK(!CALL(obj,set_state,(v3_bstream**)&unlocked));
 CHECK(get(17)==0&&get(16)==0&&fabs(get(0)+4)<.1);
 locked.pos=0;CHECK(!CALL(obj,set_state,(v3_bstream**)&locked));
 CHECK(get(17)==1&&get(16)==1&&fabs(get(0)-trim)<.01);
 stream.pos=0;CHECK(!CALL(obj,set_state,(v3_bstream**)&stream));CHECK(fabs(get(1)-13)<.1);
 if(hasReference){
  matchedProject.pos=0;CHECK(!CALL(obj,set_state,(v3_bstream**)&matchedProject));
  CHECK(profile().personal&&profile().pinned(8));
  puts("restored reference in new instance OK");
 }
 puts("fresh instance state recall OK");
 v3_cpp_obj_unref(ctrl);v3_cpp_obj_terminate(obj);v3_cpp_obj_unref(obj);v3_cpp_obj_unref(f);
 ((bool(*)())GetProcAddress(h,"ExitDll"))();FreeLibrary(h);
 puts("Windows VST3 smoke test OK");
}
