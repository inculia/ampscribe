// Optional Windows VST3 regression suite. Included only by Host.cpp.
#pragma once
struct InputQueue: Base {
 unsigned parameter=0;
 double point=0;
 virtual unsigned id(){return parameter;}
 virtual int count(){return 1;}
 virtual int get(int i,int* offset,double* value){
  if(i!=0)return V3_INVALID_ARG;
  *offset=0;*value=point;return V3_OK;
 }
 virtual int add(int,double,int*){return V3_NOT_IMPLEMENTED;}
};
struct Inputs: Outputs {
 InputQueue queue;
 int count()override{return 1;}
 void* get(int i)override{return i==0?&queue:nullptr;}
};

// Don't count free but committed pages as a leak. Also print committed bytes
// for mappings not represented by HeapWalk. This is a host-level diagnostic.
static size_t busyBytes(){
 HANDLE heaps[128]{};
 DWORD n=GetProcessHeaps(128,heaps);CHECK(n&&n<=128);
 size_t busy=0;
 for(DWORD i=0;i<n;i++){
  CHECK(HeapLock(heaps[i]));
  PROCESS_HEAP_ENTRY entry{};
  while(HeapWalk(heaps[i],&entry))
   if(entry.wFlags&PROCESS_HEAP_ENTRY_BUSY)busy+=entry.cbData;
  CHECK(HeapUnlock(heaps[i]));
 }
 return busy;
}
static void footprint(const char* tag,int cycle){
 size_t committed=0;
 MEMORY_BASIC_INFORMATION m{};
 uintptr_t p=0;
 while(VirtualQuery(reinterpret_cast<void*>(p),&m,sizeof(m))){
  if(m.State==MEM_COMMIT&&m.Type==MEM_PRIVATE)committed+=m.RegionSize;
  if(!m.RegionSize||p+m.RegionSize<=p)break;
  p+=m.RegionSize;
 }
 printf("%s cycles=%d busy=%zu private=%zu\n",tag,cycle,busyBytes(),committed);
}

static void protocol(v3_plugin_factory** f,v3_class_info& inf){
 Host host;
 auto instance=[&](bool reverse,bool automation){
  v3_component** obj=nullptr;
  v3_audio_processor** proc=nullptr;
  v3_edit_controller** ctrl=nullptr;
  CHECK(!CALL(f,create_instance,inf.class_id,v3_component_iid,(void**)&obj));
  CHECK(!v3_cpp_obj_initialize(obj,(v3_funknown**)&host));
  CHECK(!v3_cpp_obj_query_interface(obj,v3_audio_processor_iid,&proc));
  CHECK(!v3_cpp_obj_query_interface(obj,v3_edit_controller_iid,&ctrl));
  // Release and re-query both interfaces, then keep an extra reference via
  // each child's own query. Hosts may legitimately do all three.
  CHECK(v3_cpp_obj_unref(proc)==0);CHECK(v3_cpp_obj_unref(ctrl)==0);
  CHECK(!v3_cpp_obj_query_interface(obj,v3_audio_processor_iid,&proc));
  CHECK(!v3_cpp_obj_query_interface(obj,v3_edit_controller_iid,&ctrl));
  v3_audio_processor** proc2=nullptr;v3_edit_controller** ctrl2=nullptr;
  CHECK(!v3_cpp_obj_query_interface(proc,v3_audio_processor_iid,&proc2));
  CHECK(!v3_cpp_obj_query_interface(ctrl,v3_edit_controller_iid,&ctrl2));
  CHECK(v3_cpp_obj_unref(proc2)==1);CHECK(v3_cpp_obj_unref(ctrl2)==1);
  v3_speaker_arrangement stereo=V3_SPEAKER_L|V3_SPEAKER_R;
  CHECK(!CALL(proc,set_bus_arrangements,&stereo,1,&stereo,1));
  v3_process_setup setup{0,0,512,48000};
  CHECK(!CALL(proc,setup_processing,&setup));
  CHECK(!CALL(obj,set_active,1));CHECK(!CALL(proc,set_processing,1));
  float data[4][512]{};
  float* chans[]={data[0],data[1],data[2],data[3]};
  data[0][0]=data[1][0]=.1f;
  v3_audio_bus_buffers in{2,0,{chans}},out{2,0,{chans+2}};
  v3_process_data pd{0,0,512,1,1,&in,&out};
  CHECK(!CALL(proc,process,&pd));
  if(automation){
   Inputs changes;
   v3_process_data flush{};
   flush.input_params=(v3_param_changes**)&changes;
   auto controller=[&](int i,double p){
    CHECK(!CALL(ctrl,set_parameter_normalised,i,p));
    CHECK(fabs(CALL(ctrl,get_parameter_normalised,i)-p)<.00001);
   };
   auto send=[&](int i,double p,bool empty){
    changes.queue.parameter=i;changes.queue.point=p;
    pd.input_params=flush.input_params;
    CHECK(!CALL(proc,process,empty?&flush:&pd));pd.input_params=nullptr;
    CHECK(fabs(CALL(ctrl,get_parameter_normalised,i)-p)<.00001);
   };
   auto save=[&](StateStream& state){
    CHECK(!CALL(proc,set_processing,0));
    CHECK(!CALL(obj,get_state,(v3_bstream**)&state));
    CHECK(!CALL(proc,set_processing,1));state.pos=0;
   };
   StateStream initial,displayOnly,live,again;
   save(initial);
   controller(Bypass,1);
   save(displayOnly);
   CHECK(initial.bytes==displayOnly.bytes); // controller cannot automate the audio early
   send(Bypass,1,true);
   send(Drive,.5,true); // capture a bufferless update without a controller call
   save(live);CHECK(live.bytes!=initial.bytes);
   controller(Bypass,0);send(Bypass,0,false);
   send(Drive,defaults[Drive]/hi[Drive],false);save(again);
   CHECK(again.bytes==initial.bytes);
   CHECK(!CALL(proc,set_processing,0));
   CHECK(!CALL(obj,set_state,(v3_bstream**)&live));
   CHECK(CALL(ctrl,get_parameter_normalised,Bypass)==1);
   CHECK(fabs(CALL(ctrl,get_parameter_normalised,Drive)-.5)<.00001);
   CHECK(!CALL(proc,set_processing,1));
   for(int i=0;i<N;i++){
    const double p=lo[i]==0&&hi[i]==1?0:.75;
    controller(i,p);send(i,p,i%2==0);
   }
   puts("Controller, zero-frame flush, audio queue and project recall OK");
   for(int i=0;i<3;i++){
    for(int j=0;j<2000;j++)CHECK(!CALL(proc,process,&pd));
    footprint("blocks",(i+1)*2000);
   }
  }
  CHECK(!CALL(proc,set_processing,0));CHECK(!CALL(obj,set_active,0));
  if(!reverse){v3_cpp_obj_unref(proc);v3_cpp_obj_unref(ctrl);}
  CHECK(!v3_cpp_obj_terminate(obj));v3_cpp_obj_unref(obj);
  if(reverse){v3_cpp_obj_unref(proc);v3_cpp_obj_unref(ctrl);}
 };
 instance(false,true);
 for(int i=0;i<8;i++)instance(false,false);
 for(bool first:{false,true}){
  const char* name=first?"component-first":"component-last";
  footprint(name,0);
  const auto before=busyBytes();
  for(int i=1;i<=256;i++){
   instance(first,false);
   if(i==8||i==64||i==256)footprint(name,i);
  }
  CHECK(busyBytes()<before+65536); // allow small allocator bookkeeping costs
 }
 v3_cpp_obj_unref(f);
 footprint("factory-released",0);
}
