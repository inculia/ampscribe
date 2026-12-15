"""Make the offline listening room and editable real DI stems.
No oscillator, MIDI renderer, pitch change, amp capture, IR or test signal.
Run from lab. The site works from file:// and contains the MP3s inline.
"""
import argparse
import base64
from dataclasses import dataclass
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import wave
import zipfile
import numpy as np
from scipy.io.wavfile import write
from corpus import audio, RATE, MANIFEST, verify, DIR
from native import Plugin
from cases import cases

LICENSE = 'https://creativecommons.org/licenses/by/4.0/'
CREDIT = ('Guitar-TECHS (2025), Hegel Emmanuel Pedroza Villalobos, Termeh Taheri, '
          'Wallace Abreu, Ryan Corey and Iran R. Roman. CC BY 4.0. '
          'https://zenodo.org/records/14963133')
N = 17*RATE//2


@dataclass(frozen=True)
class Part:
    key: str
    name: str
    recording: str
    start: float
    seconds: float
    tip: str


PARTS = [
    Part('Chords','コードワーク','P3-06-di',0,8.,
         '低音とコードの重なりに注目。歪ませたときも内側の音が追えるか聴いてみてください。'),
    Part('Palm-Riff','ブリッジミュートの刻み','P1-PalmMute-di',0,8.,
         '実演の単音を切り出してリズムに並べた例です。刻むたびに低音が止まる速さを比較できます。'),
    Part('Arpeggio','アルペジオ','P3-03-di',0,8.15,
         '弦をまたぐピッキングと、次の音の後ろに残る高音の響きを聴き比べます。'),
    Part('Riff','低音リフ','P3-02-di',0,8.,
         '低音とその上の音を行き来します。低音が膨らむところと、アタックの硬さを聴いてみてください。'),
    Part('Octaves','オクターブ奏法','P3-08-di',0,8.35,
         '同じ音名を別の高さで重ねたフレーズ。太さと高音の抜けを同時に比べられます。'),
    Part('Maj7','メジャーセブンス','P1-Set2_Maj7-di',3.86,8.03,
         '長く伸ばした和音です。音が小さくなるにつれて歪みがほどける様子が分かります。'),
    Part('Bends','チョーキング','P1-Bendings-di',3.46,8.26,
         '弦を持ち上げたときの音程の変化と、歪みのつながりを聴きます。'),
    Part('Vibrato','ビブラート','P1-Vibrato-di',31.84,8.02,
         '音を揺らしたときに倍音がどう動くか、伸ばした音がどこまで残るかを比較します。'),
    Part('Palm-Single','ブリッジミュートの単音','P1-PalmMute-di',15.82,8.34,
         '録音の間隔を保った単音です。音を止めた直後の低域と次のピックまでの静けさを確認できます。'),
    Part('Scale','スケール','P1-D-di',1.38,8.26,
         '音域を移動したときの音量のそろい方や、弦ごとの表情の違いを聴きます。'),
]

AMP_NOTE = [
    '高い弦がきらめくクリーン','強く弾いた瞬間に軽く歪む','色付けを抑えた速い応答',
    '鈴のような高音と軽い歪み','中域の太い小型コンボ','前に出るロックの中域',
    '低音が締まる深い歪み','広がりのあるリズムギター','コードの上で歌う明るい歪み',
    '低音が素早く引くハイゲイン','音が潰れて長く伸びるファズ']
# Seconds at 48 kHz after the documented resampling, just before each attack.
PALM = [0,3.927,7.956,11.937,15.953,19.952,23.984,27.954,31.922,35.944,39.935]
# Positions are eighth-note units at 120 BPM. Numbers index recorded notes.
RIFF = [(0,0),(1,0),(2,3),(3,0),(4,0),(5,5),(6.5,3),
        (8,0),(9,0),(10.5,0),(11,3),(12,7),(14,5),(15,3),
        (16,0),(17,0),(18,3),(19,0),(20,0),(21,5),(22.5,7),
        (24,10),(25,7),(26,5),(27,3),(28,2),(30,0)]


def fade(x,head,tail):
    x[:head] *= np.linspace(0,1,head)
    x[-tail:] *= np.linspace(1,0,tail)**2
    return x


def direct(part):
    track = audio(part.recording)
    count = round(part.seconds*RATE)
    if part.key=='Palm-Riff':
        x = np.zeros(count,dtype='f')
        for i,(tick,key) in enumerate(RIFF):
            start = round(tick*.25*RATE)
            stop = round((RIFF[i+1][0] if i+1<len(RIFF) else 32)*.25*RATE)
            length = min(stop-start-120,int(.415*RATE))
            offset = round(PALM[key]*RATE)
            # Short edge fades and a level accent only. No signal overlap.
            clip = fade(track[offset:offset+length].copy(),48,1440)
            x[start:start+length] = clip*(1 if tick%4==0 else .85 if tick%1 else .93)
    else:
        i = round(part.start*RATE)
        x = track[i:i+count].copy()
    assert len(x)==count
    x = fade(x,96,4800)
    x *= np.float32(10**(-12/20)/np.max(abs(x)))
    return np.pad(x,(0,N-len(x))).astype('<f4')


def riff_info(tag,text):
    v = text.encode('utf-8')+b'\0'
    return tag+struct.pack('<I',len(v))+v+bytes(len(v)%2)


def save_di(file,part,x):
    # 24 significant bits in signed 32-bit PCM. No limiter or compressor.
    write(file,RATE,(np.rint(x*2**23).astype('<i4')<<8))
    origin = MANIFEST[part.recording]['path']
    change = 'rhythmic edit of recorded palm mutes' if part.key=='Palm-Riff' else 'excerpt'
    info = (b'INFO'+riff_info(b'INAM',part.key+' - real guitar DI')+
            riff_info(b'IART',CREDIT)+riff_info(b'ICOP',LICENSE)+
            riff_info(b'ICMT',origin+', '+change+', trim, fades, gain, padding, 48k mono'))
    with file.open('r+b') as f:
        f.seek(0,2)
        f.write(b'LIST'+struct.pack('<I',len(info))+info)
        size = f.tell()-8
        f.seek(4)
        f.write(struct.pack('<I',size))


def di_pack(path,destination):
    """Build a portable, attributable set of lossless dry stems."""
    lines = [
        'AmpScribe 1.0.0   /   実演ギター DI   /   10パターン', '',
        'Sonar でモノラルのオーディオトラックに WAV を読み込み、AmpScribe を挿してください。',
        'まずトラックゲインと INPUT を 0 dB にして、INPUT LOCK をオンにすると同じ入力で音色を比べられます。',
        'インサート前のピークは約 −12 dBFS です。音色を替えたら出力の音量差にも注意してください。', '',
        'すべて Guitar-TECHS の実演から作成。アンプ処理、リミッター、ピッチ変更はありません。',
        '48 kHz モノラル、32 bit 整数 PCM（有効 24 bit）。1本 8.5 秒、終端に余白を含みます。',
        '切り出し、必要に応じたリサンプリング、音量調整、短いフェード、末尾の無音を施しました。',
        '02 だけは収録されたミュート単音を切り出して 120 BPM のリズムに並べ、強弱を調整しました。',
        '09 は演奏間隔を変えずに切り出したブリッジミュートです。', '',
        CREDIT, 'Creative Commons Attribution 4.0 International  '+LICENSE,
        'この WAV は CC BY 4.0 で再利用できます。再配布時は出典、ライセンス、変更内容を示してください。',
        'データセットの著者が本製品を推奨していることを示すものではありません。', ''
    ]
    data = {}
    for i,part in enumerate(PARTS,1):
        name = f'{i:02d}-{part.key}.wav'
        source = path/'DI'/name
        with wave.open(str(source),'rb') as w:
            assert (w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes())==(1,4,RATE,N)
            recorded=np.frombuffer(w.readframes(N),'<i4')
        np.testing.assert_array_equal(recorded, np.rint(direct(part)*2**23).astype('<i4')<<8)
        data[name] = source.read_bytes()
        origin = MANIFEST[part.recording]['path']
        section = ('単音の編集' if part.key=='Palm-Riff' else f'{part.start:.2f} 秒から {part.seconds:.2f} 秒間')
        lines.extend([name+'　'+part.name,'  '+origin+'　'+section,'  '+part.tip,''])
    data['README-ja.txt']=('\r\n'.join(lines)+'\r\n').encode('utf-8-sig')
    hashes=''.join(hashlib.sha256(v).hexdigest()+'  '+k+'\n' for k,v in data.items())
    data['SHA256SUMS.txt']=hashes.encode('ascii')
    with zipfile.ZipFile(destination,'w',compression=zipfile.ZIP_DEFLATED) as z:
        for name,value in data.items():
            zi=zipfile.ZipInfo('AmpScribe-Real-DI/'+name)
            z.writestr(zi,value,compress_type=zipfile.ZIP_DEFLATED,compresslevel=9)
    with zipfile.ZipFile(destination) as z:
        assert z.testzip() is None


def meter(stereo):
    args = ['ffmpeg','-nostats','-hide_banner','-threads','1','-f','f32le',
            '-ar',str(RATE),'-ac','2','-i','-','-af','loudnorm=print_format=json','-f','null','-']
    proc = subprocess.run(args,input=stereo.astype('<f4').tobytes(),capture_output=True,check=True)
    report = proc.stderr.decode()
    data = json.loads(report[report.rindex('{'):report.rindex('}')+1])
    return float(data['input_i']),float(data['input_tp'])


def mp3(file,y,credit):
    args = ['ffmpeg','-loglevel','error','-threads','1','-y','-f','f32le','-ar',str(RATE),
            '-ac','2','-i','-','-codec:a','libmp3lame','-b:a','160k','-metadata','artist='+CREDIT,
            '-metadata','copyright=CC BY 4.0 '+LICENSE,'-metadata','comment='+credit,str(file)]
    subprocess.run(args,input=y.astype('<f4').tobytes(),check=True)
    data = subprocess.check_output(['ffmpeg','-loglevel','error','-threads','1','-i',str(file),
                                    '-f','f32le','-ac','2','-ar',str(RATE),'-'])
    decoded = np.frombuffer(data,'<f4').reshape(-1,2)
    if len(decoded)!=len(y):
        raise ValueError('MP3 padding was not removed')
    return meter(decoded)


def master(path,key,clips,notes):
    # Constant gain within each clip. Loudness-match the decoded material.
    tracks = [np.column_stack([x,x]) if x.ndim==1 else x for x in clips]
    levels = np.array([meter(y) for y in tracks])
    target = min(-22.,float(np.min(levels[:,0]-levels[:,1])-2.75))
    output = []
    for i,(y,note,(level,peak)) in enumerate(zip(tracks,notes,levels)):
        file = path/f'{key}-{i:02d}.mp3'
        gain = target-level
        for _ in range(3):
            mastered = y*10**(gain/20)
            if abs(mastered).max()>.94:
                raise ValueError('Clipping')
            loud,true = mp3(file,mastered,note)
            if abs(loud-target)<.15:
                break
            gain += target-loud
        if abs(loud-target)>.25 or true>-.8:
            raise ValueError(f'Level {file} {loud:.2f} LUFS {true:.2f} dBTP')
        output.append(dict(file=file.name,lufs=loud,peak=true,trim=round(gain,3),
                           sha256=hashlib.sha256(file.read_bytes()).hexdigest()))
    return output


def waveform(x):
    n = len(x)//360
    w = abs(x[:360*n].reshape(360,n)).max(axis=1)
    return np.round(np.sqrt(w/w.max())*100).astype(int).tolist()


def stock(args):
    app = Plugin(args.lib)
    folder,di = args.path/'mp3',args.path/'DI'
    for path in (folder,di):
        path.mkdir(parents=True,exist_ok=True)
    verify({k:MANIFEST[k] for k in {p.recording for p in PARTS}})
    entries = []
    assert len(AMP_NOTE)==app.count
    for i,part in enumerate(PARTS):
        x = direct(part)
        name = f'{i+1:02d}-{part.key}'
        save_di(di/(name+'.wav'),part,x)
        tracks = [x]+[app.render(s,x,stereo=True) for s in app.stock]
        labels = ['DI']+app.names
        source = MANIFEST[part.recording]['path']
        info = [source+' | '+label+' | trim, fades, gain, '+('rhythmic edit' if i==1 else 'excerpt')
                for label in labels]
        files = master(folder,name,tracks,info)
        entries.append(dict(title=part.name,tip=part.tip,duration=len(x)/RATE,wave=waveform(x),
          labels=labels,notes=['アンプを通す前の実演']+AMP_NOTE,source=source,
          edit=i==1,files=files))
        print(name,files[0]['lufs'],max(a['peak'] for a in files),flush=True)
    (args.path/'stock.json').write_text(json.dumps(entries,ensure_ascii=False,indent=2))


def comparisons(args):
    app = Plugin(args.lib)
    folder = args.path/'mp3'
    folder.mkdir(parents=True,exist_ok=True)
    # Selected by style and part in advance, including hard cases.
    styles = {'British':'歯切れのよいクランチ','Boutique':'明るいオーバードライブ',
              'Modern':'低音を押し出す歪み','Djent':'タイトな刻み向け',
              'FuzzFace':'深く潰れるファズ'}
    records = []
    for c in cases('test',sources=['rig','mic'],styles=styles.keys()):
        if (c.source=='rig' and c.pair.part!='P3-11') or (c.source=='mic' and c.pair.part!='P2-Set1_min'):
            continue
        part = c.pair
        x,y = part.dry,part.wet
        tracks = [x,y]
        labels = ['DI','お手本']
        notes = ['アンプを通す前の実演','同時録音した実機アンプのマイク音' if c.source=='mic'
                 else '外部ソフトで処理した同じ DI']
        initial = app.process(y)
        for label,voice in [('読込直後',initial),('演奏補正後',app.process(x,initial))]:
            out = app.render(voice.state,x,stereo=True)
            tracks.append(out)
            labels.append(label)
            notes.append(app.names[int(voice.state[34])])
        key = 'compare-'+c.style
        source = MANIFEST[part.part+'-di']['path']
        method = 'micamp' if c.source=='mic' else 'Guitarix/CAPS '+c.style
        files = master(folder,key,tracks,[source+' | '+method+' | '+name for name in labels])
        records.append(dict(title=styles.get(c.style,'マイク録音のコード'),duration=len(x)/RATE,
           tip='同じ演奏をお手本に読み込み、最初の約5秒で演奏補正。左右の広がりも含めて比較できます。',
           wave=waveform(x),labels=labels,notes=notes,source=source+' · '+method,files=files))
        print(key,notes[2:],flush=True)
    assert len(records)==6
    (args.path/'compare.json').write_text(json.dumps(records,ensure_ascii=False,indent=2))


def assemble(path,out):
    data = {}
    for name in ['stock','compare']:
        rows = json.loads((path/(name+'.json')).read_text())
        for row in rows:
            for clip in row['files']:
                content = (path/'mp3'/clip['file']).read_bytes()
                assert hashlib.sha256(content).hexdigest()==clip['sha256']
                clip['audio'] = base64.b64encode(content).decode('ascii')
        data[name] = rows
    html = (DIR/'listen.html').read_text(encoding='utf-8').replace(
        '/*PLAYER*/',(DIR/'player.js').read_text(encoding='utf-8'))
    out.write_text(html.replace('/*CATALOG*/{}',json.dumps(data,ensure_ascii=False,separators=(',',':'))),
                   encoding='utf-8')


if __name__=='__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('path',type=Path)
    cli.add_argument('--lib')
    cli.add_argument('--compare',action='store_true')
    cli.add_argument('--html',type=Path)
    cli.add_argument('--di-zip',type=Path)
    args = cli.parse_args()
    if args.compare and not args.lib:
        cli.error('--compare requires --lib')
    if args.compare:
        comparisons(args)
    elif args.lib:
        stock(args)
    if args.html:
        assemble(args.path,args.html)
    if args.di_zip:
        di_pack(args.path,args.di_zip)
