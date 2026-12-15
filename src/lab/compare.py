"""Run import, then a fresh five-second performance calibration per direction."""
import argparse
import csv
from pathlib import Path
import time
import numpy as np
from cases import cases
from native import Plugin
from metrics import Target


class Table:
    def __init__(self,path):
        path.parent.mkdir(parents=True,exist_ok=True)
        self.file = path.open('w',newline='',encoding='utf-8')
        self.writer = None

    def append(self,row):
        if self.writer is None:
            self.writer = csv.DictWriter(self.file,fieldnames=row.keys(),lineterminator='\n')
            self.writer.writeheader()
        self.writer.writerow({k:f'{v:.7g}' if isinstance(v,(float,np.floating)) else v
                              for k,v in row.items()})
        self.file.flush()


def benchmark(opts):
    methods = {name:Plugin(filename) for name,filename in
               (s.split('=',1) for s in opts.methods)}
    table = Table(opts.out)
    start = time.monotonic()
    for index,c in enumerate(cases(opts.split, opts.sources, opts.styles)):
        x,y = c.pair.dry,c.pair.wet
        ref = Target(x,y)
        base = {'source':c.source, 'target':c.style, 'part':c.pair.part,
                'lag_samples':c.pair.lag}
        for direction in opts.pairs:
            sample = c.pair if direction=='same' else c.peer
            assert (sample.part==c.pair.part)==(direction=='same')
            for label,app in methods.items():
                match = app.process(sample.wet)
                for stage in ('import',) if opts.quick else ('import','play'):
                    if stage=='play':
                        match = app.process(x,match)
                    s = match.state
                    out = app.render(s,x)
                    row = {**base,'reference':sample.part,'pair':direction,'method':label,
                           'stage':stage,'amp':app.names[int(s[34])],'worker_ms':match.ms,
                           'drive':s[1],'cab':s[3],'sag':s[6],'touch':s[14],
                           'trim':s[35],'d_drive':s[36],'d_touch':s[37],'d_sag':s[38],
                           **ref.score(out)}
                    table.append(row)
        print(index+1,c.source,c.style,c.pair.part,round(time.monotonic()-start,1),flush=True)


if __name__=='__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('split',choices=['dev','test'])
    cli.add_argument('out',type=Path)
    cli.add_argument('methods',nargs='+',help='version=path/to/library.so')
    cli.add_argument('--sources',nargs='+',default=['rig','mic','pedal'])
    cli.add_argument('--pairs',nargs='+',default=['same','cross'],choices=['same','cross'])
    cli.add_argument('--styles',nargs='+')
    cli.add_argument('--quick',action='store_true')
    benchmark(cli.parse_args())
