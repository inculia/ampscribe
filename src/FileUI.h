#pragma once
#include "Decode.h"
#include "Calibration.h"
#include "Matching.h"
#include "Voice.h"
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <commdlg.h>
#include <thread>
#include <memory>
#include <cstdio>

namespace tt {
inline std::string utf8Name(const std::wstring& path){
 auto piece=path.substr(path.find_last_of(L"/\\")+1);
 if(piece.size()>32){
  piece.resize(29);if(piece.back()>=0xD800&&piece.back()<=0xDBFF)piece.pop_back();
  piece+=L"...";
 }
 char text[108]{};
 if(!WideCharToMultiByte(CP_UTF8,0,piece.c_str(),-1,text,sizeof text,nullptr,nullptr))return "Audio";
 return text;
}
inline bool isVoice(const std::wstring& file){
 auto pos=file.find_last_of(L'.');return pos!=file.npos&&_wcsicmp(file.c_str()+pos,L".ttai")==0;
}
inline bool readVoice(const std::wstring& name,Voice& voice){
 FILE* f=_wfopen(name.c_str(),L"rb");if(!f)return false;
 char bytes[1025];
 auto count=fread(bytes,1,sizeof bytes,f);bool ok=!ferror(f)&&count<=1024;
 fclose(f);
 return ok&&parseVoice(std::string(bytes,count),voice);
}
inline bool saveVoice(const std::wstring& name,const Profile& profile,const Patch& values){
 if(!isVoice(name))return false;
 std::string text=voiceText(profile,values);
 // Write a new temporary in the same directory and replace only a complete file.
 std::wstring tmp=name+L"."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetTickCount64())+L".tmp";
 HANDLE output=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(output==INVALID_HANDLE_VALUE)return false;
 DWORD wrote=0;
 bool ok=WriteFile(output,text.data(),DWORD(text.size()),&wrote,nullptr)&&wrote==text.size()&&FlushFileBuffers(output);
 if(!CloseHandle(output))ok=false;
 if(ok&&MoveFileExW(tmp.c_str(),name.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
 DeleteFileW(tmp.c_str());return false;
}
inline std::wstring chooseFile(HWND parent,bool save){
 std::vector<wchar_t> file(32768);
 OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);
 dialog.hwndOwner=parent;dialog.lpstrFile=file.data();dialog.nMaxFile=DWORD(file.size());
 dialog.lpstrTitle=save?L"AmpScribe - 音色を保存":L"AmpScribe - 参考音源または音色を開く";
 dialog.lpstrFilter=save?L"AmpScribe (*.ttai)\0*.ttai\0\0":
  L"Audio / AmpScribe\0*.wav;*.wave;*.mp3;*.flac;*.ttai\0Audio files\0*.wav;*.wave;*.mp3;*.flac\0AmpScribe\0*.ttai\0\0";
 dialog.lpstrDefExt=save?L"ttai":nullptr;
 dialog.Flags=OFN_NOCHANGEDIR|OFN_EXPLORER|OFN_PATHMUSTEXIST|OFN_HIDEREADONLY|OFN_DONTADDTORECENT|
              (save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
 if(!(save?GetSaveFileNameW(&dialog):GetOpenFileNameW(&dialog)))return {};
 return file.data();
}

class ImportJob {
 std::thread thread;
 std::atomic<bool> stop{false},done{false};
public:
 Profile result;
 Error error=Error::Ok;
 ~ImportJob(){stop.store(true);if(thread.joinable())thread.join();}
 bool active()const{return thread.joinable();}
 void cancel(){stop.store(true);}
 bool poll(){
  if(!thread.joinable()||!done.load(std::memory_order_acquire))return false;
  thread.join();if(stop.load())error=Error::Cancelled;
  return true;
 }
 bool start(std::wstring path,Profile previous={},std::vector<Sample> take={},double rate=0,Patch patch=defaults){
  if(active())return false;
  stop.store(false);done.store(false);error=Error::Ok;
  try{
   thread=std::thread([this,path=std::move(path),previous=std::move(previous),take=std::move(take),rate,patch]()mutable{
    try{
     Fingerprint fp;
     if(!take.empty()){
      error=learn::calibrate(take,rate,patch,previous,stop,result);
     }else{
      error=fileAnalysis(path,fp,stop);
      if(error==Error::Ok)result=analyzeProfile(fp,utf8Name(path));
     }
    }catch(...){error=Error::Memory;}
    done.store(true,std::memory_order_release);
   });
  }catch(...){return false;}
  return true;
 }
};
}
