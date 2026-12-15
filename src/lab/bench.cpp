// A separate Linux executable for each revision. Same bridge, no Python time
// or inference in the real-time DSP measurement. No dependency in the VST3.
#include "bridge.cpp"
#include <cstdio>
#include <array>
#include <ctime>

namespace {
double cpu(){
 timespec ts{};
 clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&ts);
 return (double(ts.tv_sec)*1e3+double(ts.tv_nsec)*1e-6);
}
long peakKiB(){
 // getrusage(SELF).ru_maxrss can include the launcher before exec().
 // VmHWM belongs to the benchmark's own address space.
 auto f=std::fopen("/proc/self/status","r");
 if(!f)std::abort();
 char line[256];long value=0;
 while(std::fgets(line,sizeof line,f))
  if(std::sscanf(line,"VmHWM: %ld kB",&value)==1)break;
 if(std::fclose(f)||value<=0)std::abort();
 return value;
}
constexpr int samples=rate*13/2;
std::vector<float> input(samples),ref(samples),output(2*samples);
bool readFile(const char* path,float* data,size_t n=samples){
 auto f=std::fopen(path,"rb");
 if(!f)return false;
 bool ok=std::fread(data,sizeof(float),n,f)==n && std::fgetc(f)==EOF;
 return !std::fclose(f)&&ok;
}
void result(const char* phase,const char* name,int repetition,double cpuMs,double wallMs,double check){
 std::printf("%s,%s,%d,%.6f,%.6f,%.7f,%.9g,%ld,%d,%d,%d\n",
  phase,name,repetition,cpuMs,wallMs,cpuMs/(10.*samples/rate),check,
  peakKiB(),lab_size(0),lab_size(1),lab_size(2));
}
}

int main(int argc,char** argv){
 if(argc!=5||!readFile(argv[1],input.data())||!readFile(argv[2],ref.data()))return 1;
 const int count=std::atoi(argv[3]);if(count<1||count>100)return 2;
 std::puts("phase,amp,rep,cpu_ms,wall_ms,core_pct,check,rss_KiB,amp_bytes,ui_bytes,take_bytes");
 std::array<float,39> s{},t{};
 for(int rep=-1;rep<count;rep++){
  for(int order=0;order<NP;order++){
   const int amp=(order+rep+1)%NP;
   for(int variation=0;variation<2;variation++){
    const bool eq=(variation+rep+1)%2;
    auto name=lab_stock(amp,s.data());
    // 14 explicitly nonzero bands. No reference, automation or file I/O.
    if(eq)for(int i=0;i<14;i++)s[20+i]=(i%2?-2.f:2.f);
    const double start=cpu();auto clock=Clock::now();
    if(lab_render(s.data(),input.data(),samples,output.data(),0,rate))return 3;
    const double wall=millis(clock), total=cpu()-start;
    double check=0;for(float f:output)check+=f*f;
    if(!std::isfinite(check)||check<1e-6)return 4;
    if(rep>=0)result(eq?"eq14":"stock",name,rep,total,wall,check);
   }
  }
 }
 for(int i=-2;i<3*count;i++){
  char voice[1025]{},capture[1025]{};double analyze,learn;
  if(lab_analyze(ref.data(),samples,-1,voice,s.data(),&analyze))return 5;
  if(lab_take(voice,input.data(),samples,capture,t.data(),&learn))return 6;
  if(i>=0){
   auto name=patches[int(s[34])].title;
   result("import",name,i,0,analyze,s[1]);
   result("learn",name,i,0,learn,t[1]);
  }
 }
 // The stereo input buffer is allocated only after all mono timings.
 constexpr int frames=20*rate;
 std::vector<float> stereo(2*frames);
 if(!readFile(argv[4],stereo.data(),stereo.size()))return 7;
 for(int i=-1;i<3*count;i++){
  auto start=Clock::now();
  if(lab_stereo(stereo.data(),frames,s.data()))return 8;
  if(i>=0)result("stereo",patches[int(s[34])].title,i,0,millis(start),s[1]);
 }
 return 0;
}
