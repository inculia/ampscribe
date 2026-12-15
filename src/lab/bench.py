"""Measure two independent invocations of the Linux benchmark with a real recorded DI."""
import argparse
import csv
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
import numpy as np
from cases import guitar
from corpus import audio, RATE


def run(args):
    # Thread pinning prevents migration, without requesting scheduling privileges.
    cpu = min(os.sched_getaffinity(0)) if args.cpu is None else args.cpu
    os.sched_setaffinity(0,{cpu})
    pair = guitar('dev',True)['P3-10']
    result=[]
    with tempfile.TemporaryDirectory() as tmp:
        dry,ref = Path(tmp)/'in.raw',Path(tmp)/'ref.raw'
        pair.dry.astype('<f4').tofile(dry)
        pair.wet.astype('<f4').tofile(ref)
        stereo=Path(tmp)/'stereo.raw'
        track=audio('P3-10-amp')
        np.column_stack([track[:20*RATE],track[25*RATE:45*RATE]]).astype('<f4').tofile(stereo)
        for run in range(2):
            version='ampscribe'
            program,vst = args.bench,args.module
            data=vst.read_bytes()
            assert data[:2]==b'MZ'
            sha=hashlib.sha256(data).hexdigest()
            log=subprocess.check_output([str(program.resolve()),dry,ref,str(args.n),stereo],text=True)
            rows=list(csv.DictReader(log.splitlines()))
            assert len(rows)==args.n*(2*11+9)
            for row in rows:
                if row['phase'] in ('import','learn','stereo'):
                    row['cpu_ms']=row['core_pct']=''
                result.append(dict(version=version,run=run,cpu=cpu,vst_bytes=len(data),
                                   vst_sha256=sha,**row))
            print(version,run,len(rows),sha,flush=True)
    with args.output.open('w',encoding='ascii',newline='') as f:
        w=csv.DictWriter(f,fieldnames=list(result[0]),lineterminator='\n')
        w.writeheader()
        w.writerows(result)


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('output',type=Path)
    cli.add_argument('bench',type=Path,help='Native benchmark executable')
    cli.add_argument('module',type=Path,help='Inner Windows VST3 module')
    cli.add_argument('--cpu',type=int)
    cli.add_argument('-n',type=int,default=5)
    run(cli.parse_args())
