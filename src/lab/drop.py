"""Offline leave-one-out test on the frozen estimator.

Remove the winning new class, or remove all three new classes. Keep the same
class scores and weights. Recompute the conditioned regressor, EQ, and take
for the next eligible prediction. Unlike a manual amp swap, this gives the
alternative amp its own predicted knobs. Never modify a product source.
"""
import argparse
import csv
from pathlib import Path
import shutil
import subprocess
import tempfile
import numpy as np
from native import Plugin
from cases import cases
from compare import Table
from metrics import Target


def build(temp):
    lab = Path(__file__).parent.resolve()
    for header in lab.parent.glob('*.h'):
        shutil.copyfile(header,temp/header.name)
    (temp/'build').mkdir()
    shutil.copyfile(lab.parent/'build/Network.h',temp/'build/Network.h')
    path = temp/'Inference.h'
    content = path.read_text()
    anchor = ' if(ranking)*ranking=score;'
    assert content.count(anchor)==1
    injection = '''
 for(int i=0;i<NP;i++)if(disabled&(1<<i))score[i]=-1.;
'''
    path.write_text('static int disabled=0;\nextern "C" void exclude(int mask){disabled=mask;}\n'+
                    content.replace(anchor,injection+anchor))
    lib=temp/'drop.so'
    subprocess.run(['g++','-O3','-std=c++17','-I'+str(temp),
                    '-fPIC','-shared',str(lab/'bridge.cpp'),'-o',str(lib)],check=True)
    app=Plugin(lib)
    app.dll.exclude.restype=None
    assert app.count==11
    return app


def run(app, args):
    with args.raw.open(encoding='utf-8') as f:
        baseline={(row['source'],row['target'],row['part'],row['pair']):row
                  for row in csv.DictReader(f) if row['method']=='ampscribe' and row['stage']=='play'}
    table=Table(args.out)
    done=0
    for case in cases(args.split):
        x=case.pair.dry
        truth=None
        for pair,ref in [('same',case.pair),('cross',case.peer)]:
            key=(case.source,case.style,case.pair.part,pair)
            old=baseline[key]
            winner=app.names.index(old['amp'])
            done+=1
            if winner<8:
                continue
            if truth is None:
                truth=Target(x,case.pair.wet)
            app.dll.exclude(0)
            scores=app.ranking(ref.wet)
            assert winner==np.argmax(scores)
            cache={}
            for mode,mask in [('one',1<<winner),('three',7<<8)]:
                app.dll.exclude(mask)
                match=app.process(ref.wet)
                candidate=int(match.state[34])
                assert candidate==np.argmax([s if not mask&(1<<i) else -1 for i,s in enumerate(scores)])
                if candidate not in cache:
                    s=app.process(x,match).state
                    cache[candidate]=truth.score(app.render(s,x))
                table.append(dict(source=key[0],target=key[1],part=key[2],pair=pair,
                                  selected=old['amp'],drop=mode,alternative=app.names[candidate],
                                  selected_mr=float(old['mr']),**cache[candidate]))
        print(done,case.style,flush=True)
    assert done==len(baseline)


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('split',choices=['dev','test'])
    cli.add_argument('raw',type=Path,help='Matching results from compare.py including ampscribe')
    cli.add_argument('out',type=Path)
    with tempfile.TemporaryDirectory() as temp:
        run(build(Path(temp)),cli.parse_args())
