"""Host fixtures and A/B tests from Guitar-TECHS recordings, CC BY 4.0.

Use lab/corpus.py to populate LABDATA. For the full listening room run
lab/listen.py instead. See ../licenses/Guitar-TECHS.txt for attribution.
"""
import argparse
from pathlib import Path
import subprocess
import sys
import numpy as np
from scipy.io.wavfile import write

sys.path.insert(0,str(Path(__file__).resolve().parent/'lab'))
from corpus import RATE as r, MANIFEST, verify
from cases import guitar
from listen import direct, PARTS


def render(x,n=0,options=()):
 cmd=['./build/render',str(n),*map(str,options)]
 return np.frombuffer(subprocess.check_output(cmd,input=x.astype('<f4').tobytes()),dtype='<f4').reshape(-1,2)


def fixtures():
 # Use development DI for the import and the recorded bridge mute for US Edge.
 needed=['P3-10-di','P1-Bendings-di','P1-Set4_maj-di','P1-PalmMute-di']
 verify({k:MANIFEST[k] for k in needed})
 di=guitar('dev',False)['P3-10'].dry.copy()
 mute=direct(PARTS[1])[:len(di)].copy()
 mute[-2000:]*=np.linspace(1,0,2000)
 part=di[:int(r*2.5)].copy()
 part[-2400:]*=np.linspace(1,0,2400)
 steps=np.concatenate([part*10**(-16/20),part*10**(-8/20),part])
 return di,mute,steps


if __name__=='__main__':
 parser=argparse.ArgumentParser(description='AmpScribe regression audio')
 parser.add_argument('--fixtures',type=Path,help='write the Win32 host inputs here and exit')
 parser.add_argument('--host',type=Path,help='verify the Win32 host renders and use them for the WAVs')
 parser.add_argument('--out',type=Path,default=Path('build/examples'))
 args=parser.parse_args()
 ins=fixtures()
 if args.fixtures:
  if (args.fixtures/'Reference.mp3').exists():raise FileExistsError('Use a new host folder for fixtures')
  args.fixtures.mkdir(parents=True,exist_ok=True)
  for i,x in enumerate(ins):x.tofile(args.fixtures/('di%d.bin'%i))
  # Reference-free reproduction of all file import and save-dialog checks.
  d=args.fixtures
  for i in (3,4,5):ins[0].tofile(d/('di%d.bin'%i))
  write(d/'Clean.wav',r,render(ins[0],0))
  write(d/'Low.wav',r,render(ins[1],1,[12,0])[:,0].copy())
  write(d/'Silence.wav',r,np.zeros(48000,'f'))
  for n in ('Bad.mp3','Invalid.ttai'):(d/n).write_bytes(b'invalid')
  subprocess.run(['ffmpeg','-v','error','-y','-i',str(d/'Clean.wav'),'-b:a','224k',str(d/'Reference.mp3')],check=True)
  subprocess.run(['ffmpeg','-v','error','-y','-i',str(d/'Low.wav'),str(d/'ギター.flac')],check=True)
  (d/'DialogTests').touch()
  raise SystemExit()
 def processed(n,live):
  x=ins[n]
  native=render(x,1 if n==1 else 0,[16,int(live)])
  if not args.host:return native
  key=('wet' if live else 'classic')+str(n)+'.bin'
  win=np.fromfile(args.host/key,'<f4').reshape(-1,2)
  delta=float(abs(win-native).max())
  print(key,'maximum absolute difference',delta)
  assert delta<2e-6
  return win
 def save(name,items):
  z=np.concatenate(items)
  assert np.isfinite(z).all() and abs(z).max()<.97
  args.out.mkdir(parents=True,exist_ok=True)
  write(args.out/(name+'.wav'),r,np.rint(z*32767).astype('int16'))
  origin=Path('../licenses/Guitar-TECHS.txt').read_bytes()
  (args.out/'Guitar-TECHS.txt').write_bytes(origin)
 def db(y):return round(float(20*np.log10(np.sqrt(np.mean(y*y)))),2)
 classic=[processed(i,False) for i in range(3)]
 live=[processed(i,True) for i in range(3)]
 # The same gain is used throughout. No limiter or per-take matching.
 save('Touch-AB',[classic[2]*.9,live[2]*.9])
 save('Rhythm-Low-AB',[classic[0],live[0],classic[1],live[1]])
 if args.host:
  def host_audio(name):return np.fromfile(args.host/name,'<f4').reshape(-1,2)
  traces=[host_audio(name) for name in ['classic3.bin','wet3.bin','wet4.bin']]
  if (args.host/'wet5.bin').exists():assert np.array_equal(host_audio('wet5.bin'),traces[1])
  gain=min(1.,.9/max(abs(y).max() for y in traces))
  save('Trace-AB',[gain*y for y in traces])
 for y in (classic[2],live[2]):
  print('RMS for quiet, medium and loud DI (dBFS)',[db(a) for a in np.split(y,3)])
