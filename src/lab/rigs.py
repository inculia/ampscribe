"""Independent, fixed reamp recipes for research only (Debian 13 amd64).
AmpVTS and CabinetIV use LADSPA. Guitarix modules use LV2. The plug-in and
both learning algorithms have no dependency on the host or these libraries.
No guitar is generated here. Supply recorded mono DI in float32 at 48 kHz.
"""
import ctypes as c
from functools import lru_cache
import os
from pathlib import Path
import numpy as np
from scipy.signal import butter, sosfilt

LIB = Path(os.getenv("RIG_LIB", "/usr/lib"))
RATE, BLOCK = 48000, 256
V, S, P, F, L, U = c.c_void_p, c.c_char_p, c.POINTER, c.c_float, c.c_ulong, c.c_uint32
Fn = c.CFUNCTYPE
Connect = Fn(None, V, U, V)
Call = Fn(None, V)


class Ladspa(c.Structure):
    _fields_ = [
        ("id",L),("label",S),("properties",c.c_int),("name",S),("maker",S),
        ("copyright",S),("port_count",L),("flags",V),("names",V),("ranges",V),
        ("implementation",V),("new",Fn(V,V,L)),("connect",Fn(None,V,L,V)),
        ("activate",Call),("run",Fn(None,V,L)),("add",V),("gain",V),
        ("deactivate",Call),("cleanup",Call)]


class Feature(c.Structure):
    _fields_ = [("URI",S),("data",V)]


class LV2(c.Structure):
    _fields_ = [
        ("URI",S),("new",Fn(V,V,c.c_double,S,P(P(Feature)))),("connect",Connect),
        ("activate",Call),("run",Fn(None,V,U)),("deactivate",Call),
        ("cleanup",Call),("extension_data",V)]


class Map(c.Structure):
    _fields_ = [("handle",V),("map",Fn(U,V,S))]


class Option(c.Structure):
    _fields_ = [('context',U),('subject',U),('key',U),('size',U),('value_type',U),('value',V)]


@lru_cache(None)
def library(path):
    return c.CDLL(str(path))


def module(x, name, ports):
    # All port values, including the port order, are deliberately explicit.
    # Use the exact versions named in the reproduction instructions.
    if name in ('AmpVTS','CabinetIV'):
        get = library(LIB/'ladspa/caps.so').ladspa_descriptor
        get.restype = P(Ladspa)
        ptr = get(4 if name == 'AmpVTS' else 6)
        d = ptr.contents
        assert d.label.decode()==name and d.port_count==len(ports)
        instance = d.new(ptr,RATE)
    else:
        path = LIB/'lv2'/(name+'.lv2')
        get = library(path/(name+'.so')).lv2_descriptor
        get.restype = P(LV2)
        ptr = get(0)
        d = ptr.contents
        urids = {}
        mapper = Map(None, Fn(U,V,S)(lambda _,k: urids.setdefault(k,len(urids)+1)))
        table = Feature(b'http://lv2plug.in/ns/ext/urid#map',c.addressof(mapper))
        size = Feature(b'http://lv2plug.in/ns/ext/buf-size#boundedBlockLength',None)
        block = c.c_int(BLOCK)
        options = (Option*4)()
        integer = mapper.map(None,b'http://lv2plug.in/ns/ext/atom#Int')
        for i,field in enumerate([b'minBlockLength',b'maxBlockLength',b'nominalBlockLength']):
            key = mapper.map(None,b'http://lv2plug.in/ns/ext/buf-size#'+field)
            options[i] = Option(0,0,key,c.sizeof(block),integer,c.addressof(block))
        opts = Feature(b'http://lv2plug.in/ns/ext/options#options',c.addressof(options))
        features = (P(Feature)*4)(c.pointer(table),c.pointer(size),c.pointer(opts),None)
        instance = d.new(ptr,RATE,os.fsencode(path)+b'/',features)
    if not instance:
        raise RuntimeError('Could not instantiate '+name)
    dry = np.zeros(BLOCK,dtype='f')
    wet = np.zeros_like(dry)
    controls = (F*len(ports))()
    try:
        for i,value in enumerate(ports):
            if value == 'in':
                p = dry.ctypes.data
            elif value == 'out':
                p = wet.ctypes.data
            else:
                controls[i] = value
                p = c.byref(controls,i*c.sizeof(F))
            d.connect(instance,i,p)
        if d.activate:
            d.activate(instance)
        # Let parameter smoothers settle on silence. Do not feed a test tone.
        for _ in range(64):
            d.run(instance,BLOCK)
        out = np.empty(len(x),dtype='f')
        for i in range(0,len(x),BLOCK):
            sub = x[i:i+BLOCK]
            dry[:len(sub)] = sub
            dry[len(sub):] = 0
            d.run(instance,BLOCK)
            out[i:i+len(sub)] = wet[:len(sub)]
        if d.deactivate:
            d.deactivate(instance)
    finally:
        d.cleanup(instance)
    if not np.isfinite(out).all() or np.std(out)<1e-7:
        raise ValueError('Bad reamp '+name)
    return out


def studio(bright, volume, bass, mid, treble):
    return ('gx_studiopre',[bright,volume,bass,mid,treble,.6,'out','in'])


def stack(gain, mid, bass, treble, presence):
    return ('gx_jcm800pre',['out','in',gain,mid,bass,treble,presence,0])


def tubes(gain, bright, power, tone, bass, mid, treble, attack, squash, cut):
    return ('AmpVTS',[2,gain,bright,power,tone,bass,mid,treble,attack,squash,cut,'in','out'])


# Descriptive playing targets, not measured identities of commercial amps.
# Each entry specifies input gain (dB), high pass (Hz), cabinet index and chain.
RIGS = {
    'Glass': (-16,48,2,studio(1,.14,.51,.46,.64)),
    'Warm': (-6,46,4,tubes(.08,0,.18,2,.62,.60,.32,.22,.12,.12)),
    'Edge': (-6,53,5,studio(1,.48,.52,.53,.56)),
    'Vintage': (2,55,6,tubes(.38,.25,.52,4,.45,.70,.46,.35,.45,.25)),
    'British': (5,70,12,stack(.63,.65,.49,.58,57)),
    'Boutique': (3,62,9,('gx_scream',['out','in',.52]),studio(0,.52,.5,.61,.58)),
    'HotStack': (9,75,14,stack(.87,.69,.57,.62,65)),
    'Modern': (5,84,18,('gxmetal_head',[.57,.76,9,-4,'out','in',1])),
    'Djent': (8,164,20,('gxmetal_amp',[.64,17,10,-5,'out','in',1])),
    'Fuzz': (15,42,10,('gx_bmp',['out','in',.99,.6,.68])),
    'FuzzFace': (16,42,10,('gx_fuzzface',['out','in',.97,.85])),
    'Metal': (8,75,22,tubes(.9,.5,.89,4,.48,.52,.59,.5,.24,.48)),
    'Blues': (2,58,7,tubes(.23,.24,.37,1,.54,.62,.54,.54,.40,.22)),
    'Jazz': (-14,48,3,studio(0,.15,.60,.56,.25)),
}


def reamp(x, key, scale=True):
    gain, hp, cab, *chain = RIGS[key]
    conditioned = sosfilt(butter(2,hp,fs=RATE,btype='highpass',output='sos'),x)
    y = np.asarray(conditioned * 10**(gain/20),dtype='f')
    for stage in chain:
        y = module(y,*stage)
    y = module(y,'CabinetIV',[cab,0,'in','out'])
    return y*(.68/np.max(abs(y))) if scale else y


if __name__ == '__main__':
    from corpus import audio
    dry = audio('P3-10-di')[RATE:7*RATE]
    for key in RIGS:
        y = reamp(dry,key)
        print(key, len(y), np.std(y), np.max(abs(y-reamp(dry,key))), flush=True)
