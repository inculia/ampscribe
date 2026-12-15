"""Comparison set fixed by recording, before searching for an amp design.
The target is always the reamp of the evaluated part. In the 'cross' run the
matcher sees *only* a different performance from the same chain instead.
"""
from dataclasses import dataclass
import numpy as np
from corpus import audio, RATE, MANIFEST
from rigs import RIGS, reamp

# Times in seconds. Do not pick a different passage for different models.
CLIPS = {
    "dev": {"P3-10":1.25, "P1-Set4_maj":3.45, "P1-Bendings":3.35},
    "test": {"P3-11":1.25, "P3-12":1.25, "P2-Set1_min":3.45, "P2-PalmMute":3.45,
             "P2-Vibrato":3.45, "P2-E":1.25}
}
PEERS = {"P3-10":"P1-Set4_maj", "P1-Set4_maj":"P1-Bendings", "P1-Bendings":"P3-10",
         "P3-11":"P3-12","P3-12":"P3-11", "P2-Set1_min":"P2-PalmMute",
         "P2-PalmMute":"P2-Set1_min","P2-Vibrato":"P2-E","P2-E":"P2-Vibrato"}
LENGTH = int(6.5*RATE)


def scaled(x,peak):
    y = np.asarray(x,dtype='f').copy()
    y -= np.mean(y,dtype='d')
    y[:240] *= np.linspace(0,1,240)
    y[-720:] *= np.linspace(1,0,720)
    return y*(peak/max(float(np.max(abs(y))),1e-8))


def aligned(dry,wet,limit):
    # GCC-PHAT on the two recordings only. Do not optimize a shift against
    # either product's output. Taper the search to avoid a periodic alias.
    n = min(len(dry),len(wet))
    size = 1 << (2*n-1).bit_length()
    a = np.fft.rfft(dry[:n].astype('d'),size)
    b = np.fft.rfft(wet[:n].astype('d'),size)
    cross = b*np.conj(a)
    w = np.fft.rfftfreq(size,1/RATE)
    w = np.minimum(1,w/250)*np.minimum(1,6000/np.maximum(1,w))**3
    gcc = np.fft.irfft(w*cross/(abs(cross)+np.max(abs(cross))*1e-6))
    lags = np.arange(-limit,limit+1)
    score = abs(gcc[lags])*(1-.25*abs(lags)/limit)
    lag = int(lags[np.argmax(score)])
    return np.pad(wet,(limit,limit))[limit+lag:limit+lag+n], lag


@dataclass
class Pair:
    part: str
    dry: np.ndarray
    wet: np.ndarray
    lag: str


@dataclass
class Case:
    source: str
    style: str
    pair: Pair
    peer: Pair


def guitar(split,mic):
    clips = {}
    for name,seconds in CLIPS[split].items():
        i = int(seconds*RATE)
        assert MANIFEST[name+'-di']['split']==split
        x = scaled(audio(name+'-di')[i:i+LENGTH],.251)
        y, d = None, 0
        if mic:
            ref = audio(name+'-amp')[i:i+LENGTH]
            y,d = aligned(x,ref,2400)
            y = scaled(y,.68)
        assert len(x)==LENGTH
        clips[name] = Pair(name,x,y,str(d))
    return clips


def pedals(pickup,split,effect):
    # Six recorded strings, in two non-overlapping sets of three notes each.
    # Normalize only *after* concatenation. EGFxSet itself is peak-normalized.
    files = [k[:-6] for k,m in MANIFEST.items() if k.startswith('FX-'+pickup+'-')
             and k.endswith('-Clean') and m['split']==split and k.rsplit('-',3)[0]=='FX-'+pickup]
    assert len(files)==6, files
    parts = []
    for i in range(2):
        dry, wet, offsets = [], [], []
        for key in files[i::2]:
            x,y = audio(key+'-Clean'),audio(key+'-'+effect)
            w,d = aligned(x,y,min(len(y)//4,9600))
            # Start 20 ms before the clean onset (including padding where necessary).
            start = max(0,int(np.argmax(abs(x)>.055*np.max(abs(x))))-960)
            for rows, signal in [(dry,x),(wet,w)]:
                a = signal[start:start+LENGTH//3].copy()
                a[:120] *= np.linspace(0,1,120)
                a[-960:] *= np.linspace(1,0,960)
                rows.append(np.pad(a,(0,LENGTH//3-len(a))))
            offsets.append(str(d))
        parts.append(Pair(pickup+'-'+str(i+1),scaled(np.concatenate(dry),.251),
                          scaled(np.concatenate(wet),.68),'/'.join(offsets)))
    return parts


def cases(split,sources=('rig','mic','pedal'),styles=None):
    if 'rig' in sources:
        inputs = guitar(split,False)
        for style in (styles or RIGS):
            parts = {}
            for name,p in inputs.items():
                y,d = aligned(p.dry,reamp(p.dry,style),480)
                parts[name] = Pair(name,p.dry,scaled(y,.68),str(d))
            for name,pair in parts.items():
                yield Case('rig',style,pair,parts[PEERS[name]])
    if 'mic' in sources:
        parts = guitar(split,True)
        for name,pair in parts.items():
            peer = parts[PEERS[name]]
            if split=='dev' and name[:2]!=peer.part[:2]:
                # No second P3 dev piece. Use a disjoint later take, same gear.
                i = (26 if name.startswith('P3') else 36)*RATE
                other = audio(name+'-amp')[i:i+LENGTH]
                peer = Pair(name+'-later',None,scaled(other,.68),'')
            yield Case('mic',name[:2],pair,peer)
    if 'pedal' in sources:
        for pickup in (['Bridge'] if split=='dev' else ['Neck','Bridge-Middle']):
            for effect in ['BluesDriver','TubeScreamer','RAT']:
                pair,peer = pedals(pickup,split,effect)
                yield Case('pedal',effect,pair,peer)
                yield Case('pedal',effect,peer,pair)
