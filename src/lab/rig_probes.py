"""Engineering measurements of the independent benchmark rigs.
Concatenate all test levels before normalizing so that gain comparisons survive.
The target set and the training data contain recorded guitar only.
"""
from pathlib import Path
import argparse
import numpy as np
from probes import db, fft_levels, harmonics, rms, tone, save, LEVELS, FREQ, RATE
from rigs import RIGS, reamp


def measure(key):
    inputs = []
    for f in [196,82]:
        inputs.extend([tone(f)*10**(-amp/20) for amp in LEVELS])
    inputs.extend([(tone(164)+tone(220))*.5*10**(-amp/20) for amp in [24,12]])
    inputs.extend([tone(200)*.24,tone(200)*.25*np.exp(-np.arange(RATE)/(.22*RATE))])
    inputs.extend([tone(f)*.001 for f in FREQ])
    # Equal startup silence for each segment, no plugin-state reset between levels.
    x = np.concatenate([np.pad(v,(RATE//2,0)) for v in inputs])
    out = reamp(x,key).reshape(len(inputs),-1)[:,-RATE:]
    row = {'name':key}
    for k,hz in enumerate((196,82)):
        for j,lvl in enumerate(LEVELS):
            h = harmonics(out[k*len(LEVELS)+j],hz,72 if hz==82 else 24)
            even,odd = np.linalg.norm(h[1::2]),np.linalg.norm(h[2::2])
            if hz==196:
                row[f'gain{lvl}'] = db(h[0])+lvl
                row[f'thd{lvl}'] = db(np.linalg.norm(h[1:])/h[0])
                if lvl in [24,12]:
                    row[f'even{lvl}'],row[f'odd{lvl}'] = db(even/h[0]),db(odd/h[0])
            if hz==82 and lvl==12:
                row['lowEven'],row['lowOdd'] = db(even/h[0]),db(odd/h[0])
                row['lowGrain'] = db(np.linalg.norm(h[24:])/np.linalg.norm(h))
    row['compression'] = row['gain36']-row['gain6']
    i = 2*len(LEVELS)
    for j,lvl in enumerate((24,12)):
        mag = fft_levels(out[i+j,-RATE//2:])
        row[f'imd{lvl}'] = db(np.linalg.norm(mag[[28,192,54,138]])/np.linalg.norm(mag[[82,110]]))
    attack,decay = out[i+2],out[i+3]
    row['attack'] = db(rms(attack[240:1200])/rms(attack[14400:24000]))
    row['decay'] = db(rms(decay[24000:26400])/rms(decay[2400:4800]))
    levels = {f:db(fft_levels(v)[f]) for f,v in zip(FREQ,out[i+4:])}
    row.update({f'f{f}':l-levels[1000] for f,l in levels.items()})
    return row


if __name__=='__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('output',type=Path)
    opts = cli.parse_args()
    rows = [measure(key) for key in RIGS]
    save(opts.output,rows[0].keys(),[r.values() for r in rows])
