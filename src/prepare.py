"""Fetch pinned build dependencies into build/deps, with archive checksums."""
from pathlib import Path
from urllib.request import urlopen
from hashlib import sha256
from zipfile import ZipFile
from io import BytesIO
from shutil import copyfileobj
import sys
here=Path(__file__).resolve().parent
root=here/'build/deps'
def install(repo,version,checksum,directory,cache):
 base=root/directory
 marker=base/'.revision'
 if marker.exists() and marker.read_text()==version:return
 data=(Path(sys.argv[1])/cache).read_bytes() if len(sys.argv)>1 else urlopen('https://codeload.github.com/'+repo+'/zip/'+version).read()
 if sha256(data).hexdigest()!=checksum:raise RuntimeError(repo+' archive hash mismatch')
 with ZipFile(BytesIO(data)) as ar:
  for src in ar.infolist():
   if src.is_dir(): continue
   dst=base/src.filename.split('/',1)[1]
   if base.resolve() not in dst.resolve().parents:raise ValueError(dst)
   dst.parent.mkdir(parents=True,exist_ok=True)
   with dst.open('wb') as out,ar.open(src) as f:copyfileobj(f,out)
 marker.write_text(version)
install('DISTRHO/DPF','4238e1c7f0351bbe488d79f0899c540543ac7583','06ebc9c9a774d622167652f0b562d0f88a52eff846db4e5e6f3b5aaeb662c5c9','DPF','DPF-main.zip')
install('DISTRHO/pugl','5e2621d714ddf1cb0f86e852f8ba5dffe04aa3a3','91d69835328a3794450bf01584ea544bbc22546f91b8d08ebaaebebc722609cf','DPF/dgl/src/pugl-upstream','puglm.zip')
install('sammycage/plutovg','557a81886f082cd57532cab0a9880e8393ecf52c','00fa52ca8523391336bcfefdadcaa3a2feb4f39af71c912f31a466d2a72bce12','plutovg','plutovg-main.zip')
# Our Win32 stub presents PlutoVG pixels with StretchDIBits. The shared
# Pugl pixel-format path requests PFD_SUPPORT_OPENGL even for this backend.
# Keep the standard HWND and DC, but leave the pixel format to the host.
stub=root/'DPF/dgl/src/pugl-upstream/src/win_stub.c'
text=stub.read_text()
before='return puglWinConfigure(view);'
after='return puglWinCreateWindow(view, "Pugl", &view->impl->hwnd, &view->impl->hdc);'
if text.count(before)==1 and after not in text:
 stub.write_text(text.replace(before,after))
elif text.count(after)!=1 or before in text:
 raise RuntimeError('Check the Win32 Pugl software backend')

# The side voice and speaker filters keep ringing after an abrupt stop.
# The parameter output queue is optional in VST3.
p=root/'DPF/distrho/src/DistrhoPluginVST3.cpp'
s=p.read_text()
new=s.replace('uint32_t getTailSamples() const noexcept\n    {\n        return 0;', 'uint32_t getTailSamples() const noexcept\n    {\n        return static_cast<uint32_t>(getSampleRate() * .25);').replace('DISTRHO_SAFE_ASSERT_RETURN(outparamsptr != nullptr,);','if (outparamsptr == nullptr) return;')
if new!=s:p.write_text(new)
# Negotiate the single guitar input as well as the default stereo bus.
# In 1->2 the input is duplicated, while 1->1 disables the side voice.
s=p.read_text()
def once(a,b):
 global s
 if s.count(a)!=1:raise RuntimeError('Unexpected DPF source: '+a)
 s=s.replace(a,b)
if 'bool traceMonoIn' not in s:
 once('float* fDummyAudioBuffer;', 'bool traceMonoIn=false, traceMonoOut=false;\n    float* fDummyAudioBuffer;')
 begin=s.index('    {',s.index('    v3_result setBusArrangements('))
 end=s.index('    v3_result getBusArrangement(',begin)
 s=s[:begin]+'''    {
        if(numInputs!=1 || numOutputs!=1 || !inputs || !outputs) return V3_FALSE;
        const auto stereo = V3_SPEAKER_L | V3_SPEAKER_R;
        if(inputs[0]!=stereo && inputs[0]!=V3_SPEAKER_M) return V3_FALSE;
        if(outputs[0]!=stereo && outputs[0]!=V3_SPEAKER_M) return V3_FALSE;
        if(inputs[0]==stereo && outputs[0]==V3_SPEAKER_M) return V3_FALSE;
        traceMonoIn=inputs[0]==V3_SPEAKER_M;
        traceMonoOut=outputs[0]==V3_SPEAKER_M;
        fEnabledInputs[0]=fEnabledInputs[1]=true;
        fEnabledOutputs[0]=fEnabledOutputs[1]=true;
        return V3_OK;
    }

'''+s[end:]
 once('info->channel_count = numChannels;', 'info->channel_count = (isInput ? traceMonoIn : traceMonoOut) ? 1 : numChannels;')
 once('*speaker = getSpeakerArrangementForAudioPort<isInput>', '*speaker = (isInput ? traceMonoIn : traceMonoOut) ? V3_SPEAKER_M : getSpeakerArrangementForAudioPort<isInput>')
 once('        fPlugin.run(inputs, outputs, data->nframes);','''        if(data->num_input_buses==1 && data->inputs && data->inputs[0].num_channels==1)
            inputs[1]=inputs[0];
        if (data->num_output_buses==1 && data->outputs && data->outputs[0].num_channels==1)
            outputs[1]=outputs[0];
        fPlugin.run(inputs, outputs, data->nframes);''')

# DPF uses a combined component/controller with direct access. Keep the
# controller responsive without applying automation to the DSP ahead of the
# process queue. Also handle VST3's bufferless process (parameter flush).
if 'const bool controllerOnly' not in s:
 once('#include <map>', '''#include <atomic>
#include <map>
static_assert(std::atomic<float>::is_always_lock_free && std::atomic<bool>::is_always_lock_free);''')
 once('float* fCachedParameterValues;', 'std::atomic<float>* fCachedParameterValues;')
 once('new float[extraParameterCount]', 'new std::atomic<float>[extraParameterCount]')
 once('bool* fParameterValueChangesForUI;', 'std::atomic<bool>* fParameterValueChangesForUI;')
 once('''fParameterValueChangesForUI = new bool[extraParameterCount];
            std::memset(fParameterValueChangesForUI, 0, sizeof(bool)*extraParameterCount);''',
      '''fParameterValueChangesForUI = new std::atomic<bool>[extraParameterCount];
            for (uint32_t i=0; i<extraParameterCount; ++i) fParameterValueChangesForUI[i] = false;''')
 once('''if (! fParameterValueChangesForUI[kVst3InternalParameterBaseCount + i])
                    continue;

                fParameterValueChangesForUI[kVst3InternalParameterBaseCount + i] = false;''',
      '''if (! fParameterValueChangesForUI[kVst3InternalParameterBaseCount + i].exchange(false))
                    continue;''')
 once('d_isEqual(curValue, fCachedParameterValues[kVst3InternalParameterBaseCount + i])',
      'd_isEqual(curValue, fCachedParameterValues[kVst3InternalParameterBaseCount + i].load())')
 once('void _setNormalizedPluginParameterValue(const uint32_t index, const double normalized)\n    {',
      '''void _setNormalizedPluginParameterValue(const uint32_t index, const double normalized,
                                            const bool controllerOnly = false)
    {
        if (!(normalized >= 0.0 && normalized <= 1.0)) return;
        const float cached = fCachedParameterValues[kVst3InternalParameterBaseCount + index];
        const bool inSync = controllerOnly || cached == fPlugin.getParameterValue(index);''')
 once('if (isHigh == (fCachedParameterValues[kVst3InternalParameterBaseCount + index] > midRange))',
      'if (inSync && isHigh == (cached > midRange))')
 once('if (d_roundToInt(fCachedParameterValues[kVst3InternalParameterBaseCount + index]) == ivalue)',
      'if (inSync && d_roundToInt(cached) == ivalue)')
 once('if (std::abs(ranges.getNormalizedValue(static_cast<double>(fCachedParameterValues[kVst3InternalParameterBaseCount + index])) - normalized)',
      'if (inSync && std::abs(ranges.getNormalizedValue(static_cast<double>(cached)) - normalized)')
 once('''        if (!fPlugin.isParameterOutputOrTrigger(index))
            fPlugin.setParameterValue(index, value);''',
      '''        if (!controllerOnly && !fPlugin.isParameterOutputOrTrigger(index))
            fPlugin.setParameterValue(index, value);''')
 once('''        _setNormalizedPluginParameterValue(index, normalized);
       #endif

        return V3_OK;''','''        _setNormalizedPluginParameterValue(index, normalized);
       #else
        const uint32_t index = rindex - kVst3InternalParameterCount;
        if (index >= fParameterCount || fPlugin.isParameterOutputOrTrigger(index)) return V3_INVALID_ARG;
        _setNormalizedPluginParameterValue(index, normalized, true);
       #endif

        return V3_OK;''')
 begin=s.index('        // if there are any parameter changes after frame 0')
 end=s.index('        updateParametersFromProcessing(data->output_params, data->nframes - 1);',begin)
 queue=s[begin:end]
 s=s[:begin]+'        applyFinalPoints(data);\n'+s[end:]
 once('        if (data->nframes <= 0)\n        {','''        if (data->nframes <= 0)
        {
            applyFinalPoints(data);''')
 once('    uint32_t getTailSamples() const noexcept',
      '''    void applyFinalPoints(v3_process_data* const data)
    {
'''+queue.replace('if (offset == 0)','if (data->nframes > 0 && offset == 0)').rstrip()+'''
    }

    uint32_t getTailSamples() const noexcept''')

# In this combined VST3, controller and processor are interfaces owned by
# the component. Hold one component reference per live child, including a
# renewed query after the previous child count went to zero. Otherwise DPF
# defers disposing the wrapper until factory unload in component-first hosts.
if 'owningComponent' not in s:
 for child,base in [('audio_processor','processor'),('edit_controller','controller')]:
  tag=f'struct dpf_{child} : v3_{child}_cpp {{'
  once(tag,tag+'\n    v3_funknown** owningComponent = nullptr;')
  begin=s.index(f'            if (component->{base} == nullptr)\n                component->{base} = new dpf_{child}(')
  end=s.index(f'            *iface = &component->{base};',begin)
  allocation=s[begin:end].split('            else\n')[0].rstrip()
  s=s[:begin]+allocation.replace(' == nullptr)\n',' == nullptr) {\n')+f'''
                component->{base}->owningComponent = static_cast<v3_funknown**>(self);
                ++component->refcounter;
            }} else if (++component->{base}->refcounter == 1) {{
                ++component->refcounter;
            }}
'''+s[end:]
 once('unref = dpf_single_instance_unref<dpf_audio_processor>;', 'unref = releaseProcessor;')
 once('    dpf_audio_processor(ScopedPointer<PluginVst3>& v)', '''    static uint32_t V3_API releaseProcessor(void* const self)
    {
        dpf_audio_processor* const proc = *static_cast<dpf_audio_processor**>(self);
        v3_funknown** const owner = proc->owningComponent;
        const int refs = --proc->refcounter;
        if (refs == 0 && owner) v3_cpp_obj_unref(owner);
        return refs;
    }

    dpf_audio_processor(ScopedPointer<PluginVst3>& v)''')
 once('        if (const int refcount = --controller->refcounter)', '''        v3_funknown** const owner = controller->owningComponent;
        if (const int refcount = --controller->refcounter)''')
 once('        d_debug("dpf_edit_controller::unref => %p | refcount is zero, deletion will be done by component later", self);',
      '        if (owner) v3_cpp_obj_unref(owner);')
if p.read_text()!=s:p.write_text(s)
