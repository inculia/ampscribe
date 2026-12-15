"""Development ablation for a three-way dry-input re-render before calibration.
Judge all options with the same EQ-only pass. The oracle is diagnostic only.
"""
import argparse
from pathlib import Path
import time
import numpy as np
from compare import Table
from cases import cases
from native import Plugin,RATE
from metrics import Target


def run(args):
    app = Plugin(args.lib)
    table = Table(args.out)
    for c in cases('dev'):
        dry = c.pair.dry
        truth = Target(dry,c.pair.wet)
        for ref in (c.pair,c.peer):
            pair = 'same' if c.pair.part==ref.part else 'cross'
            target = app.features(ref.wet)
            prob = app.ranking(ref.wet)
            for rank,index in enumerate(np.argsort(-prob)[:3],1):
                force = int(index) if rank>1 else -1
                s = app.process(ref.wet,forced=force).state
                assert int(s[34])==index
                start = time.perf_counter()
                signal = app.render(s,dry[:RATE*5],mode=1)
                f = app.features(signal)
                elapsed = 1000*(time.perf_counter()-start)
                s[20:34] = app.fit(target,signal)
                wet = app.render(s,dry)
                # Only stored target descriptors are available in the product.
                dev = (f-target)[[14,17,20,21,25,26]]/[1.25,.22,.55,1.25,.72,.50]
                dynamics = np.sqrt(np.mean(np.clip(dev,-3,3)**2))
                w = np.clip((43+np.minimum(target[:14],f[:14]))/18,.1,1)
                distance = np.sqrt(np.average(np.clip(target[:14]-f[:14],-12,12)**2,weights=w))
                table.append(dict(source=c.source,target=c.style,part=c.pair.part,pair=pair,
                    rank=rank,amp=app.names[index],prob=prob[index],ms=elapsed,dyn=dynamics,
                    spectral=distance,**truth.score(wet)))
        print(c.style,c.pair.part,flush=True)


if __name__=='__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('lib')
    cli.add_argument('out',type=Path)
    run(cli.parse_args())
