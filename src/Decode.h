#pragma once
#include "Spectrum.h"
#ifdef _WIN32
using AudioPath=std::wstring;
#else
using AudioPath=std::string;
#endif
namespace tt {
constexpr unsigned limitSeconds=180;
Error fileAnalysis(const AudioPath&,Fingerprint&,const std::atomic<bool>& cancelled);
}
