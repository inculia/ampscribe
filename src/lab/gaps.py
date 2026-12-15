"""Development-set forced render ablations. No evaluation recordings here.
Score raw, playable EQ, then alternate stock cabinet cutoffs with EQ re-fit.
Neither this exhaustive diagnostic nor its target is available in the product.
"""
import argparse
from pathlib import Path
import numpy as np
from cases import cases
from compare import Table
from native import Plugin, RATE
from metrics import Target


def run(opts):
    app = Plugin(opts.library)
    table = Table(opts.out)
    for case in cases('dev',opts.sources,opts.styles):
        part = case.pair
        # Use a continuous section containing the first onset.
        n = 3*RATE
        x,y = part.dry[:n],part.wet[:n]
        ref = Target(x,y)
        target = app.features(y)
        for i in range(opts.first,app.count):
            for cutoff in [0,-1500,1500]:
                s = app.stock[i].copy()
                s[12] = 0
                s[3] = np.clip(s[3]+cutoff,2800,9000)
                raw = app.render(s,x)
                eq = app.fit(target,raw)
                for active in ([False,True] if not cutoff else [True]):
                    s[20:34] = eq if active else 0
                    wet = app.render(s,x) if active else raw
                    key = {'source':case.source,'target':case.style,'part':part.part,
                           'amp':app.names[i],'cab_delta':cutoff,'eq':int(active)}
                    table.append({**key,**ref.score(wet)})
        print(case.style,part.part,flush=True)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('library')
    cli.add_argument('out',type=Path)
    cli.add_argument('--first',type=int,default=0)
    cli.add_argument('--sources',nargs='+',default=['rig','mic','pedal'])
    cli.add_argument('--styles',nargs='+')
    run(cli.parse_args())
