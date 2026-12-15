"""Calibrated bench signals, never listened to or used for training.
Measure the isolated mono amp (full gate open, before output gain and room).
"""
import argparse
import csv
from pathlib import Path
import numpy as np
from native import Plugin, RATE

FREQ = [55, 82, 110, 160, 250, 400, 640, 1000, 1600, 2500, 3200, 4000, 5300, 7000, 9000]
LEVELS = [48, 36, 24, 18, 12, 6]
GRID = np.geomspace(45, 11000, 151)


def db(x, floor=-120):
    return np.maximum(floor, 20*np.log10(np.maximum(1e-12, x)))


def rms(x):
    return np.sqrt(np.mean(np.square(x, dtype='d')) + 1e-25)


def fft_levels(x):
    return 2/len(x)*np.abs(np.fft.rfft(np.asarray(x, dtype='d')))


def tone(freq, count=RATE):
    return np.sin((2*np.pi*freq/RATE)*np.arange(count))


def harmonics(output, hz, count=24):
    # Last half second contains a whole number of cycles for both test notes.
    bins = fft_levels(output[-RATE//2:])
    return bins[np.arange(1, count+1)*hz//2]


def measure(app, model):
    state = app.stock[model].copy()
    state[11] = -90
    def sound(x, s=state):
        return app.render(s, x, mode=1)
    values = {"name": app.names[model]}
    # Center a small-signal impulse after the gate has settled.
    x = np.zeros(RATE)
    x[3000] = 1e-5
    spectrum = db(fft_levels(sound(x))*RATE/(2e-5))
    cab = db(fft_levels(app.render(state, x, mode=2))*RATE/(2e-5))
    for f in FREQ:
        values[f"f{f}"] = spectrum[f] - spectrum[1000]
    values["gain1k"] = spectrum[1000]
    for label, lo, hi in [('bass', 65, 190), ('cone', 1900, 5800)]:
        peak = lo + cab[lo:hi+1].argmax()
        values[label+"_hz"], values[label+"_db"] = peak, cab[peak]
    dist = []
    for hz in [196, 82]:
        signal = tone(hz)
        for lvl in LEVELS:
            level = 10**(-lvl/20)
            y = sound(signal*level)
            h = harmonics(y, hz, 72 if hz==82 else 24)
            thd = np.linalg.norm(h[1:])/h[0]
            even, odd = np.linalg.norm(h[1::2]), np.linalg.norm(h[2::2])
            dist.append([app.names[model], hz, -lvl, db(h[0]), db(h[0]/level), thd*100,
                         db(even/h[0]), db(odd/h[0]), *db(h[1:12]/h[0])])
            if hz == 196:
                values[f"thd{lvl}"] = db(thd)
                values[f"gain{lvl}"] = db(h[0]/level)
                if lvl in [24, 12]:
                    values[f"even{lvl}"] = db(even/h[0])
                    values[f"odd{lvl}"] = db(odd/h[0])
                    values[f"asym{lvl}"] = db(even/odd)
            if hz == 82 and lvl == 12:
                values["lowEven"] = db(even/h[0])
                values["lowOdd"] = db(odd/h[0])
                values["lowGrain"] = db(np.linalg.norm(h[24:])/np.linalg.norm(h))
    values["compression"] = values["gain36"]-values["gain6"]
    for lvl in [24,12]:
        # Four second- and third-order products of 164 and 220 Hz.
        pair = sound((tone(164)+tone(220))*.5*10**(-lvl/20))
        mag = fft_levels(pair[-RATE//2:])
        values[f"imd{lvl}"] = db(np.linalg.norm(mag[[28,192,54,138]])/np.linalg.norm(mag[[82,110]]))
    x = tone(200)
    y = sound(x*.24)
    values["attack"] = db(rms(y[240:1200])/rms(y[14400:24000]))
    y = sound(x*.25*np.exp(-np.arange(RATE)/(.22*RATE)))
    values["decay"] = db(rms(y[24000:26400])/rms(y[2400:4800]))
    env = np.sqrt(np.mean(y.reshape(-1,480).astype('d')**2,axis=1))
    sustained = np.flatnonzero(env > np.max(env)/10)
    values["sustain20_ms"] = (sustained[-1]+1)*10
    # Same loud burst followed by a quiet tone, compare SAG 0 with SAG 100.
    x[:24000] *= .38
    x[24000:] *= .021
    p = state.copy()
    p[6] = 0
    stiff = sound(x,p)
    p[6] = 100
    soft = sound(x,p)
    for key, lo in [('sag',21120), ('recovery20',24960), ('recovery120',29760)]:
        values[key] = db(rms(stiff[lo:lo+1920])/rms(soft[lo:lo+1920]))
    curve = [[app.names[model], f, v, c] for f,v,c in zip(
        GRID,np.interp(GRID,np.arange(len(spectrum)),spectrum),
        np.interp(GRID,np.arange(len(cab)),cab))]
    return values, dist, curve


def save(path, keys, rows):
    path.parent.mkdir(parents=True,exist_ok=True)
    with path.open('w',encoding='utf-8',newline='') as f:
        writer = csv.writer(f, lineterminator='\n')
        writer.writerow(keys)
        for row in rows:
            writer.writerow([f"{v:.7g}" if isinstance(v,(float,np.floating)) else v for v in row])


def run(app,out):
    summary, harm, curves = [], [], []
    for i in range(app.count):
        row, a, b = measure(app,i)
        print(row['name'], " ".join(f"{row[k]:.1f}" for k in
          ['f82','f4000','thd24','thd12','asym12','imd12','compression','lowGrain','sag','attack','decay']), flush=True)
        summary.append(list(row.values()))
        harm.extend(a)
        curves.extend(b)
    save(out/'probes.csv',row.keys(),summary)
    save(out/'harmonics.csv',['name','Hz','input_dbfs','fundamental_dbfs','gain_db',
        'THD_pct','even_dBc','odd_dBc',*[f'H{k}_dBc' for k in range(2,13)]],harm)
    save(out/'response.csv',['name','Hz','amp_gain_db','cab_gain_db'],curves)


if __name__=="__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument("library")
    cli.add_argument("output",type=Path)
    a=cli.parse_args()
    run(Plugin(a.library),a.output)
