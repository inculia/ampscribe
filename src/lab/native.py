"""ctypes binding for the two pinned native builds. No audio code in Python."""
from pathlib import Path
from dataclasses import dataclass
import ctypes as ct
import numpy as np

F = np.ctypeslib.ndpointer(dtype=np.float32, flags="C_CONTIGUOUS")
D = np.ctypeslib.ndpointer(dtype=np.float64, flags="C_CONTIGUOUS")
I, S = ct.c_int, ct.c_char_p
RATE = 48000


@dataclass
class Match:
    text: bytes
    state: np.ndarray
    ms: float


class Plugin:
    def __init__(self, library):
        dll = self.dll = ct.CDLL(str(Path(library).resolve()))
        dll.lab_stock.argtypes, dll.lab_stock.restype = [I, F], S
        dll.lab_render.argtypes = [F, F, I, F, I, I]
        dll.lab_analyze.argtypes = [F, I, I, S, F, D]
        dll.lab_take.argtypes = [S, F, I, S, F, D]
        dll.lab_state.argtypes = [S, F]
        dll.lab_eq.argtypes = [F, F, I, F]
        dll.lab_features.argtypes = [F, I, D]
        dll.lab_stereo.argtypes = [F,I,F]
        self.count = dll.lab_count()
        self.stock = np.zeros((self.count, 39), dtype="f")
        self.names = [dll.lab_stock(i, row).decode() for i, row in enumerate(self.stock)]

    def stereo(self,x):
        x = np.ascontiguousarray(x,dtype='f')
        assert x.ndim==2 and x.shape[1]==2
        v = np.empty(39,dtype='f')
        if self.dll.lab_stereo(x,len(x),v):
            raise ValueError("Failed to analyze stereo")
        return v

    def ranking(self,x):
        self.dll.lab_rank.argtypes = [F,I,D]
        x = np.ascontiguousarray(x,dtype='f')
        ranks = np.empty(self.count)
        if self.dll.lab_rank(x,len(x),ranks):
            raise ValueError("Failed to rank")
        return ranks

    def swap(self,head,cabinet,x,gains=None):
        self.dll.lab_swap.argtypes = [I,I,F,I,F,I,F]
        x = np.ascontiguousarray(x,dtype='f')
        y = np.empty_like(x)
        eq = np.zeros(14,dtype='f') if gains is None else np.ascontiguousarray(gains,dtype='f')
        assert eq.shape==(14,)
        if self.dll.lab_swap(head,cabinet,x,len(x),y,int(gains is not None),eq):
            raise ValueError("Invalid swap")
        return y

    def features(self, x):
        x = np.ascontiguousarray(x,dtype='f')
        v = np.empty(28)
        if self.dll.lab_features(x,len(x),v):
            raise ValueError("Failed to analyze audio")
        return v

    def fit(self, target, y):
        t = np.ascontiguousarray(target[:14],dtype='f')
        x = np.ascontiguousarray(y,dtype='f')
        assert t.shape==(14,)
        v = np.empty(14,dtype='f')
        if self.dll.lab_eq(t,x,len(x),v):
            raise ValueError("Failed to fit EQ")
        return v

    def render(self, state, di, mode=0, stereo=False, rate=RATE):
        x = np.ascontiguousarray(di, dtype="f")
        v = np.ascontiguousarray(state, dtype="f")
        assert v.shape == (39,) and x.ndim == 1 and 32000 <= rate <= 192000
        out = np.empty(len(x) if mode else (len(x), 2), dtype="f")
        error = self.dll.lab_render(v, x, len(x), out, mode, rate)
        if error or not np.isfinite(out).all():
            raise ValueError("DSP error")
        return out if mode or stereo else out.mean(axis=1)

    def state(self, text):
        s = np.empty(39, dtype="f")
        if self.dll.lab_state(text, s):
            raise ValueError("Invalid voice")
        return s

    def process(self, recording, match=None, forced=-1):
        x = np.ascontiguousarray(recording, dtype="f")
        assert x.ndim == 1
        state, t = np.empty(39, dtype="f"), np.zeros(1)
        buf = ct.create_string_buffer(1025)
        if match is None:
            err = self.dll.lab_analyze(x, len(x), forced, buf, state, t)
        else:
            err = self.dll.lab_take(match.text, x, len(x), buf, state, t)
        if err:
            raise ValueError(f"{'Take' if match else 'Analysis'} failed ({err})")
        return Match(buf.value, state, float(t[0]))
