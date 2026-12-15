"""Draw 1.5 s crops of recorded guitar only. Run lab/corpus.py first."""
import argparse
import subprocess
import tempfile
from contextlib import ExitStack
import csv
from pathlib import Path
import numpy as np
from scipy.signal import butter, sosfilt
from lab.corpus import MANIFEST, RATE, audio, verify

# Numbers are shared by train.py, evaluate.cpp and examples.cpp.
TRAIN, DEV, TEST = 780, 144, 144
N = RATE * 3 // 2


def feed(test, workers, log):
    splits = [('test', TRAIN+DEV, TEST)] if test else [('train', 0, TRAIN), ('dev', TRAIN, DEV)]
    manifest = csv.writer(log, lineterminator='\n')
    manifest.writerow(['group','recording','start_48k','pickup_Hz'])
    for split, first, count in splits:
        sources = {k: m for k,m in MANIFEST.items()
                   if m['split'] == split and k.endswith('-di') and m['record']==14963133}
        verify(sources)
        tracks = {k: audio(k) for k in sources}
        assert len(tracks) == {'train':13,'dev':3,'test':6}[split]
        rng = np.random.default_rng(7352+first)
        keys = np.resize(list(tracks),count)
        rng.shuffle(keys)
        for group, name in enumerate(keys, first):
            z = tracks[name]
            for _ in range(1000):
                start = int(rng.integers(0, len(z)-N+1))
                x = z[start:start+N]
                envelope = np.std(x.reshape(-1,1200),axis=1)
                if (x.std() > max(.003, .055*np.max(np.abs(x))) and
                        np.sum(envelope > .055*envelope.max()) >= 15):
                    break
            else:
                raise ValueError('No usable guitar in '+name)
            cutoff = int(rng.integers(3450,9801))
            x = sosfilt(butter(2,cutoff,fs=RATE,output='sos'),x)
            workers[group%2].stdin.write((x*.251/np.max(np.abs(x))).astype('<f4').tobytes())
            manifest.writerow([group,name,start,cutoff])


def parts(test=False):
    # Keep samples in pipes. Only feature vectors and crop indices go to disk.
    dst=Path('build')/('holdout.txt' if test else 'parts.txt')
    first,end=(TRAIN+DEV, TRAIN+DEV+TEST) if test else (0, TRAIN+DEV)
    with tempfile.TemporaryDirectory(dir=dst.parent) as tmp:
        folder=Path(tmp)
        rows=[folder/str(n) for n in range(2)]
        with ExitStack() as stack:
            workers=[]
            for i,row in enumerate(rows):
                out=stack.enter_context(row.open('wb'))
                workers.append(stack.enter_context(subprocess.Popen(
                    ['build/examples',str(first+i),str(end)],stdin=subprocess.PIPE,stdout=out)))
            with (folder/'parts.csv').open('w',newline='') as log:
                feed(test,workers,log)
            for worker in workers:
                worker.stdin.close()
            for worker in workers:
                if worker.wait()!=0:
                    raise RuntimeError('DSP worker failed')
        out=folder/dst.name
        out.write_bytes(b''.join(row.read_bytes() for row in rows))
        (folder/'parts.csv').replace(dst.with_suffix('.csv'))
        out.replace(dst)
    print('wrote',dst)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--test', action='store_true', help='independent evaluation only')
    parts(cli.parse_args().test)
