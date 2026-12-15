#pragma once
#include "Trace.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <array>
#include <cstdint>
enum Index { Input, Drive, Tight, Cab, Body, Smooth, Sag, Mix, Output, Mid, Presence, Gate, Width, Bypass, Touch, Room, LiveMode, InputLock, Match, Sparkle, N };
using Patch = std::array<float,N>;
constexpr const char* names[N]={"Input","Drive","Tight","Cab","Body","Smooth","Sag","Mix","Output","Mid","Presence","Gate","Width","Bypass","Touch","Room","Live","InputLock","Match","Sparkle"};
constexpr const char* units[N]={"dB","dB","Hz","Hz","dB","dB","%","%","dB","dB","dB","dB","%","","%","%","","","%","%"};
constexpr Patch lo={-24,0,40,2800,-10,0,0,0,-48,-10,-10,-90,0,0,0,0,0,0,0,0};
constexpr Patch hi={24,48,230,9000,10,10,100,100,6,10,10,-35,100,1,100,100,1,1,100,100};
constexpr Patch step={.1,.1,1,10,.1,.1,1,1,.1,.1,.1,1,1,1,1,1,1,1,1,1};
// I, drive, tight, cut, bass, damp, sag, wet, out, mid, presence, gate, width,
// bypass, touch, room, live, lock, match, sparkle. Index = tt::Family.
constexpr Patch defaults={0,5,68,7160,1.5f,1,19,100,1,-1,1,-82,9,0,53,23,1,1,82,72};
struct Preset { const char* title; const char* help; Patch values; };
constexpr Preset patches[]={
 {"US Sparkle","深いクリーン。低音を締め、コードの上で高音がきらめきます。",defaults},
 {"US Edge","弱く弾くと澄んだ音、強く弾くと少し歪むコンボ。",{0,13,76,6740,1.5f,1.2f,42,100,-7,-1,1,-80,7,0,71,20,1,1,82,60}},
 {"Studio Clean","色付けを抑えた、立ち上がりの速いクリーン。",{0,4,53,8240,0,1,6,100,1,0,0,-82,4,0,29,12,1,1,82,23}},
 {"Brit Chime","高音の鈴鳴りと軽い歪み。アルペジオに。",{0,16,89,6490,0,1.5f,37,100,-10,1,1,-78,16,0,61,20,1,1,82,58}},
 {"Tweed Drive","中域の太い、小型アンプの柔らかい歪み。",{0,20,72,5140,1,3,65,100,-11,2,0,-76,6,0,74,16,1,1,82,18}},
 {"Brit Stack","前に出る中域。ピックに反応するロック向けの歪み。",{0,26,100,5770,1,2,39,100,-14,2,2,-72,32,0,57,14,1,1,82,25}},
 {"Modern Gain","低域の締まった深い歪み。ミュートの輪郭を残します。",{0,34,127,5640,3,2.5f,25,100,-17,-3,2,-66,44,0,49,10,1,1,82,13}},
 {"EndTone","EndTone の歪みと、広がりのあるリズムギター。",{0,36,121,6350,1,.8f,34,100,-19,0,3,-68,81,0,54,16,1,1,85,0}},
 {"Prism OD","上の弦が歌う明るい歪み。強弱のあるコードやリードに。",{0,21,138,7780,-1,.7f,44,100,-12,0,3,-80,10,0,66,14,1,1,82,66}},
 {"Iron Pulse","低音を素早く締める深い歪み。刻みやブリッジミュートに。",{0,34,116,4820,4,1.3f,15,100,-17,-3,0,-71,24,0,50,7,1,1,82,14}},
 {"Fuzz Bloom","強く潰れて長く伸びる毛羽立った歪み。太い単音やリフに。",{0,35,63,7140,-1,1.6f,53,100,-18,-1,-1,-77,12,0,29,9,1,1,82,9}}
};
constexpr int NP=sizeof(patches)/sizeof(Preset);
static_assert(NP==tt::families);
constexpr bool knob(int i){return (i>=0 && i<Bypass)||i==Touch||i==Room||i==Match||i==Sparkle;}
constexpr bool followsPreset(int i,const Patch& current){
 return knob(i) && (i!=Input || current[InputLock]<.5f);
}
inline Patch calibrated(Patch p,const tt::Tuning& t){
 p[Drive]=std::clamp(p[Drive]+t.drive,lo[Drive],hi[Drive]);
 if(p[LiveMode]>.5f)p[Touch]=std::clamp(p[Touch]+t.touch,lo[Touch],hi[Touch]);
 p[Sag]=std::clamp(p[Sag]+t.sag,lo[Sag],hi[Sag]);
 return p;
}
struct UiMemory {
 std::atomic<int> selected{0};
 std::atomic<float> peaks[2]{{0},{0}};
 Patch slot[2]={defaults,defaults};
 tt::Profile profile[2];
 tt::Take take;
 tt::Exchange exchange;
 int current=0;
};
UiMemory* getMemory(void*);
