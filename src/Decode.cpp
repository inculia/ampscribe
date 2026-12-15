#define NOMINMAX
#include "Decode.h"
#define DR_WAV_IMPLEMENTATION
#define DR_MP3_IMPLEMENTATION
#define DR_FLAC_IMPLEMENTATION
#include "vendor/dr_wav.h"
#include "vendor/dr_mp3.h"
#include "vendor/dr_flac.h"
#include <memory>
namespace tt {
namespace {
template<typename Read>
Error analyze(unsigned channels,unsigned rate,Read read,Fingerprint& fp,const std::atomic<bool>& cancelled){
 if(channels<1||channels>2||rate<16000||rate>192000)return Error::Format;
 Analyzer analyzer(rate);
 std::vector<float> block(4096*channels);
 unsigned left=rate*limitSeconds;
 while(left>0){
  if(cancelled.load())return Error::Cancelled;
  unsigned n=unsigned(read(std::min(4096u,left),block.data()));
  if(!n)break;
  analyzer.push(block.data(),n,channels);left-=n;
 }
 return analyzer.finish(fp);
}
}
Error fileAnalysis(const AudioPath& path,Fingerprint& fp,const std::atomic<bool>& stop){
 std::string ext;
 auto i=path.find_last_of('.');
 if(i==path.npos||path.size()-i>6)return Error::Format;
 for(auto c:path.substr(i+1))ext+=char(c>='A'&&c<='Z'?c+32:c);
 if(ext=="wav"||ext=="wave"){
  drwav wav{};
#ifdef _WIN32
  if(!drwav_init_file_w(&wav,path.c_str(),nullptr))return Error::File;
#else
  if(!drwav_init_file(&wav,path.c_str(),nullptr))return Error::File;
#endif
  std::unique_ptr<drwav,decltype(&drwav_uninit)> guard(&wav,drwav_uninit);
  return analyze(wav.channels,wav.sampleRate,[&](unsigned n,float* b){return drwav_read_pcm_frames_f32(&wav,n,b);},fp,stop);
 }
 if(ext=="mp3"){
  drmp3 mp3{};
#ifdef _WIN32
  if(!drmp3_init_file_w(&mp3,path.c_str(),nullptr))return Error::File;
#else
  if(!drmp3_init_file(&mp3,path.c_str(),nullptr))return Error::File;
#endif
  std::unique_ptr<drmp3,decltype(&drmp3_uninit)> guard(&mp3,drmp3_uninit);
  return analyze(mp3.channels,mp3.sampleRate,[&](unsigned n,float* b){return drmp3_read_pcm_frames_f32(&mp3,n,b);},fp,stop);
 }
 if(ext=="flac"){
#ifdef _WIN32
  drflac* f=drflac_open_file_w(path.c_str(),nullptr);
#else
  drflac* f=drflac_open_file(path.c_str(),nullptr);
#endif
  if(!f)return Error::File;
  std::unique_ptr<drflac,decltype(&drflac_close)> guard(f,drflac_close);
  return analyze(f->channels,f->sampleRate,[&](unsigned n,float* b){return drflac_read_pcm_frames_f32(f,n,b);},fp,stop);
 }
 return Error::Format;
}
}
