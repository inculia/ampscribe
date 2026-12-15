"""Bench-only Welch H1 and magnitude-squared coherence (MSC).
Never saves audio or feeds training or audition. Repeat the *same* noise at
each input level. Absolute H1 gains are not level-normalized. Measure after
settling, before room, output attenuation, match and width. Four fixed seeds.
"""
import argparse
from pathlib import Path
import numpy as np
from scipy.fft import rfft, irfft, rfftfreq
from native import Plugin, RATE
from probes import db, rms, save

WINDOW = 8192
HOP = WINDOW//2
SEEDS = [1709,3701,7907,12347]
LEVELS = [-48,-30,-18]
COLORS = ['white','pink']
CENTER = 1000*2**(np.arange(-13,12)/3)


def stimulus(seed,color):
    # Four seconds of steady state after 500 ms of settling.
    x = np.random.default_rng(seed).standard_normal(int(4.5*RATE))
    if color=='pink':
        f = rfftfreq(len(x),1/RATE)
        x = irfft(rfft(x)/np.sqrt(np.maximum(35.,f)))
    x -= x.mean()
    x /= rms(x)
    assert np.max(abs(x))*10**(max(LEVELS)/20)<1
    return x.astype('f')


def transform(x):
    z = np.asarray(x[ROUND_IN:],dtype='d')
    frames = np.lib.stride_tricks.sliding_window_view(z,WINDOW)[::HOP]
    return rfft(frames*np.hanning(WINDOW))


ROUND_IN = RATE//2


def welch(x,y):
    a,b = transform(x),transform(y)
    xx = np.mean(abs(a)**2,axis=0)
    yy = np.mean(abs(b)**2,axis=0)
    xy = np.mean(a.conj()*b,axis=0)
    h = xy/np.maximum(xx,1e-22)
    coh = np.clip(abs(xy)**2/np.maximum(xx*yy,1e-30),0,1)
    f = rfftfreq(WINDOW,1/RATE)
    rows = []
    # Pool *power* after estimating the complex transfer at each bin.
    for center in [*CENTER,0]:
        if center==0:
            band = (f>=60)&(f<=8000)
        else:
            band = (f>=center/2**(1/6))&(f<center*2**(1/6))
        a0 = xx[band].sum()
        b0 = yy[band].sum()
        coherent = (abs(h[band])**2*xx[band]).sum()
        rows.append([db(np.sqrt(coherent/a0)),db(np.sqrt(b0/a0)),
                     np.mean(coh[band]),np.clip(1-coherent/b0,0,1)])
    return np.asarray(rows)


def run(opts):
    if opts.library=='rig':
        from rigs import RIGS,reamp
        names = list(RIGS)
        render = lambda i,x:reamp(x,names[i],scale=False)
    else:
        app = Plugin(opts.library)
        names = app.names
        def render(i,x):
            p = app.stock[i].copy()
            p[11] = -90
            return app.render(p,x,mode=1)
    rows = []
    for i in range(opts.first,len(names)):
        for color in COLORS:
            for level in LEVELS:
                samples = []
                for seed in SEEDS:
                    x = stimulus(seed,color)*np.float32(10**(level/20))
                    samples.append(welch(x,render(i,x)))
                mean = np.mean(samples,axis=0)
                sd = np.std(samples,axis=0,ddof=1)
                for idx,center in enumerate([*CENTER,0]):
                    rows.append([names[i],color,level,center,*mean[idx],*sd[idx]])
        print(names[i],flush=True)
    fields = ['H1_dB','rmsGain_dB','MSC','residual']
    save(opts.out,['name','noise','dBFS_rms','center_Hz',*fields,*['sd_'+k for k in fields]],rows)


if __name__=='__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('library',help='path to DSP bridge or rig')
    cli.add_argument('out',type=Path)
    cli.add_argument('--first',type=int,default=0)
    run(cli.parse_args())
