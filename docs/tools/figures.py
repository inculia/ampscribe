"""Rebuild the manual's diagrams from the current AmpScribe source."""
import csv
import io
import math
from html import escape
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

here=Path(__file__).resolve().parent
out=here.parent/'assets'
ink='#122f47'
sub='#476376'
blue='#046b9a'
rust='#a44a0c'
grid='#cddce3'
paper='#f4f8fa'
family="Noto Sans CJK JP, Yu Gothic, Meiryo, sans-serif"

def label(x,y,text,size=19,color=ink,weight=500,align='middle'):
    return (f'<text x="{x:g}" y="{y:g}" font-size="{size}" font-weight="{weight}" '
            f'text-anchor="{align}" fill="{color}">{escape(text)}</text>')

def path(d,color,lw=2,more=''):
    return f'<path d="{d}" fill="none" stroke="{color}" stroke-width="{lw}" stroke-linecap="round" stroke-linejoin="round" {more}/>'

def box(x,y,w,h,fill,r=8):
    return f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="{fill}"/>'

def svg(name,title,height,items,width=960):
    header=(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}" width="{width}" height="{height}" '
            f'role="img" font-family="{family}"><title>{escape(title)}</title>')
    (out/(name+'.svg')).write_text('\n'.join([header,*items,'</svg>'])+'\n',encoding='utf-8')

def arrow(d,color=sub):
    return path(d,color,2.3,'marker-end="url(#head)"')

def audio():
    items=['<defs><marker id="head" viewBox="0 0 8 8" refX="7" refY="4" markerWidth="6" markerHeight="6" orient="auto"><path d="M0 0L8 4 0 8Z" fill="#476376"/></marker></defs>',
           box(0,0,960,415,paper,12)]
    def unit(x,y,title,detail,foreground=ink,background='#ddeaf0',width=197):
        center=x+width/2
        items.extend([box(x,y,width,83,background),label(center,y+34,title,23,foreground,700),label(center,y+63,detail,18,foreground)])
    unit(24,92,'ギター入力','DI ・ L / R', '#ffffff',ink)
    unit(263,92,'入力と音作り','INPUT・GATE 等')
    unit(502,92,'4倍レート','プリ段と出力段')
    unit(741,92,'キャビネット','スピーカー応答')
    unit(741,253,'TRIM → MATCH','音量と14帯域の補正',blue,'#d2ecf7')
    unit(502,253,'空間処理','WIDTH・ROOM')
    unit(263,253,'原音と合成','MIX → OUTPUT')
    unit(24,253,'出力','保護・バイパス', '#ffffff',ink)
    items.extend([arrow('M222 133H257'),arrow('M461 133H496'),arrow('M700 133H735'),
                  arrow('M839 176V248'),arrow('M740 294H704'),arrow('M501 294H465'),
                  arrow('M262 294H226'),arrow('M839 214H696'),
                  arrow('M356 214H390'),
                  box(397,193,290,42,'#f9e6ce',6),label(542,221,'直録りとアンプ音を5秒測定',19,rust,700),
                  arrow('M123 176V215H356V248'),
                  label(240,205,'原音経路',17,sub),label(24,42,'演奏中の信号経路',25,ink,700,'start'),
                  label(936,42,'AmpScribe  1.0.0',18,blue,700,'end'),
                  label(24,386,'バイパス時は、入力から出力へ直接つながります。',19,sub,500,'start')])
    svg('signal','入力から出力までの信号経路と演奏補正の測定点',415,items)

def graphs():
    with TemporaryDirectory() as tmp:
        exe=Path(tmp)/'measure'
        subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-O3',str(here/'measure.cpp'),'-o',str(exe)],check=True)
        raw=subprocess.check_output([str(exe)],text=True)
    rows=list(csv.reader(io.StringIO(raw)))[1:]
    for name,high,step,title,labels in [
        ('sparkle',8,2,'基本波の変化量（dB）',['SPARKLE 36%','SPARKLE 72%']),
        ('residual',14,3,'残差と基本波の比（%）',['US Sparkle','US Edge'])]:
        one=name=='sparkle'
        data=[tuple(map(float,row[1:])) for row in rows if row[0].startswith(name)]
        items=[box(0,0,960,353,paper,10), label(25,39,title,21,ink,700,'start')]
        left,right=65,915
        def xx(value):
            where=math.log10(value/80)/2 if one else value/.5
            return left+(right-left)*where
        def yy(value):
            return 290-218*value/high
        for v in range(0,high+1,step):
            y=yy(v)
            items.extend([path(f'M{left} {y:g}H{right}',grid,1.5),
                          label(47,y+6,str(v),18,sub,500,'end')])
        marks=[80,196,500,1000,2000,4000,8000] if one else [.025,.1,.2,.3,.4,.5]
        for v in marks:
            x=xx(v)
            items.extend([path(f'M{x:.1f} 290v5',sub,1.6),label(x,318, str(int(v/1000))+'k' if one and v>=1000 else str(v),18,sub)])
        items.append(label(490,344,'周波数（Hz・対数軸）' if one else '入力のピーク振幅（1.0 がフルスケール）',17,sub))
        for i,col in enumerate((blue,rust)):
            points=[(xx(row[0 if one else 1]),yy(row[2+i])) for row in data]
            x=492+i*225
            items.extend([path('M'+' L'.join(f'{a:.2f} {b:.2f}' for a,b in points),col,4,'stroke-dasharray="9 6"' if not i else ''),
                          path(f'M{x} 32h43',col,4,'stroke-dasharray="9 6"' if not i else ''),
                          label(x+55,39,labels[i],18,col,700,'start')])
            for a,b in points:
                items.append(f'<circle cx="{a:.2f}" cy="{b:.2f}" r="3.6" fill="{col}"/>')
        svg(name,title,353,items)
if __name__=='__main__':
    audio()
    graphs()
