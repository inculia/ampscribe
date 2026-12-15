"""Feed one recording to Host.exe and compare the wet results to listen.py's path."""
import argparse
from pathlib import Path
import numpy as np
from listen import direct, PARTS, RATE
from native import Plugin


def check(host, lib):
    source = host/'di40.bin'
    x = direct(PARTS[0])[:2*RATE]
    if not lib:
        x.tofile(source)
        return
    np.testing.assert_array_equal(x, np.fromfile(source, '<f4'))
    dsp = Plugin(lib)
    for i,(label,state) in enumerate(zip(dsp.names,dsp.stock)):
        y = dsp.render(state,x,stereo=True)
        wet = np.fromfile(host/f'wet{40+i}.bin','<f4').reshape(-1,2)
        assert wet.shape==y.shape and np.isfinite(wet).all() and abs(wet).max()>.005
        diff = np.max(abs(wet-y))
        rms = np.sqrt(np.mean((wet-y)**2))/np.sqrt(np.mean(y*y))
        print(f'{label:16} max={diff:.3g}  relative rms={rms:.3g}')
        assert diff < 1e-4 and rms < 1e-4, label


if __name__=='__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('host',type=Path)
    cli.add_argument('--check',help='Shared library built from bridge.cpp')
    args=cli.parse_args()
    check(args.host,args.check)
