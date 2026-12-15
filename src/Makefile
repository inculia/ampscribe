DPF ?= build/deps/DPF
PV ?= build/deps/plutovg
ZIG ?= zig
export ZIG_GLOBAL_CACHE_DIR ?= $(CURDIR)/build/cache
# Stable PE timestamp for this source release (2026-12-15 00:00 UTC).
export SOURCE_DATE_EPOCH ?= 1797292800
D = $(DPF)/distrho
G = $(DPF)/dgl
B = build
BASE = -target x86_64-windows-gnu -O2 -DNDEBUG -DPLUTOVG_BUILD_STATIC -I$(PV)/include
FLAGS = $(BASE) -std=c++17 -DDISTRHO_PLUGIN_TARGET_VST3 -DHAVE_DGL -DDGL_EXTERNAL -I. -I$(D) -I$(G) -I$(G)/src -I$(G)/src/pugl-upstream/include
DGL = Application ApplicationPrivateData Color EventHandlers Geometry ImageBase ImageBaseWidgets Layout Resources SubWidget SubWidgetPrivateData TopLevelWidget TopLevelWidgetPrivateData Widget WidgetPrivateData Window WindowPrivateData pugl Stub
PVS = $(notdir $(wildcard $(PV)/source/*.c))
LIB = $(addprefix $(B)/,$(DGL:%=%.o) $(PVS:%.c=%.o) DistrhoPluginMain.o DistrhoUIMain.o)
all: ../AmpScribe.vst3
libs: $(LIB)
$(B):
	mkdir -p $@
$(B)/plutovg-%.o: $(PV)/source/plutovg-%.c | $(B)
	$(ZIG) cc $(BASE) -c $< -o $@
$(B)/Stub.o: $(G)/src/Stub.cpp | $(B)
	sed '/void TopLevelWidget::PrivateData::display()/{n;s/{/{ if (selfw->pData->visible) self->onDisplay();/;}' $< > $(B)/Stub.cpp
	$(ZIG) c++ $(FLAGS) -DDONT_SET_USING_DGL_NAMESPACE -c $(B)/Stub.cpp -o $@
$(B)/%.o: $(G)/src/%.cpp | $(B)
	$(ZIG) c++ $(FLAGS) -DDONT_SET_USING_DGL_NAMESPACE -c $< -o $@
$(B)/%.o: $(D)/%.cpp DistrhoPluginInfo.h | $(B)
	$(ZIG) c++ $(FLAGS) -c $< -o $@
$(B)/Decode.o: Decode.cpp Decode.h Spectrum.h Trace.h $(wildcard vendor/*.h) | $(B)
	$(ZIG) c++ $(FLAGS) -c $< -o $@
$(B)/Plugin.o: Plugin.cpp Engine.h Circuit.h DriveStage.h Live.h Trace.h TraceEQ.h DistrhoPluginInfo.h Params.h | $(B)
	$(ZIG) c++ $(FLAGS) -c $< -o $@
$(B)/Editor.o: Editor.cpp Panel.h Labels.h Trace.h Spectrum.h Network.h Inference.h MatchCore.h Matching.h Calibration.h Engine.h Circuit.h DriveStage.h Live.h TraceEQ.h Decode.h FileUI.h Voice.h DistrhoPluginInfo.h Params.h $(B)/Fonts.h | $(B)
	$(ZIG) c++ $(FLAGS) -c $< -o $@
$(B)/Fonts.h: embed.py $(wildcard fonts/*.ttf) | $(B)
	python3 embed.py
../AmpScribe.vst3: $(LIB) $(B)/Plugin.o $(B)/Editor.o $(B)/Decode.o Makefile
	$(ZIG) c++ $(BASE) -shared -s $(filter %.o,$^) -o $(B)/AmpScribe.dll -luser32 -lgdi32 -lshell32 -lole32 -lcomdlg32 -lshlwapi -ldwmapi -luuid -lcomctl32
	cp $(B)/AmpScribe.dll $@
$(B)/DistrhoPluginMain.o: $(D)/src/DistrhoPluginVST3.cpp
$(B)/pugl.o: $(G)/src/pugl-upstream/src/win_stub.c
