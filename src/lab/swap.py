"""Attribute a coverage gap by swapping passive cab and nonlinear head.
Development only. Uses EQ at the stock match setting and no room or width.
"""
import argparse
from pathlib import Path
import numpy as np
from compare import Table
from native import Plugin, RATE
from cases import cases
from metrics import Target

PRISM, IRON, BLOOM = 8, 9, 10
TRIALS = {'British':(3,PRISM), 'Boutique':(0,PRISM),'HotStack':(5,PRISM),'Modern':(6,IRON),
          'Djent':(6,IRON),'Metal':(6,BLOOM),'FuzzFace':(6,BLOOM),'Fuzz':(5,BLOOM),
          'BluesDriver':(6,BLOOM),'RAT':(6,BLOOM),'TubeScreamer':(5,BLOOM)}


def run(app,path):
    table = Table(path)
    for c in cases('dev',sources=['rig','pedal']):
        if c.style not in TRIALS:
            continue
        x,ref = c.pair.dry[:3*RATE],c.pair.wet[:3*RATE]
        goal = app.features(ref)
        score = Target(x,ref)
        for i,head in enumerate(TRIALS[c.style]):
            for j,cab in enumerate(TRIALS[c.style]):
                raw = app.swap(head,cab,x)
                if i==j:
                    np.testing.assert_array_equal(raw,app.render(app.stock[head],x,mode=1))
                gains = app.fit(goal,raw)
                wet = app.swap(head,cab,x,gains)
                for eq,y in enumerate([raw,wet]):
                    table.append(dict(target=c.style,part=c.pair.part,head=app.names[head],
                                   cab=app.names[cab],new_head=i,new_cab=j,eq=eq,**score.score(y)))
        print(c.style,c.pair.part,flush=True)


if __name__=='__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('lib')
    cli.add_argument('out',type=Path)
    args = cli.parse_args()
    run(Plugin(args.lib),args.out)
