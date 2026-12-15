"""Publication figures, generated from measured CSV files. Requires Noto Sans CJK JP."""
import argparse
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib import font_manager
from matplotlib.ticker import NullFormatter
import numpy as np
import pandas as pd
from space import ROOT, read, measurements

INK='#182f43'
MUTED='#526879'
GRID='#e1e9ef'
BLUE='#2e639f'
TEAL='#047e73'
ORANGE='#b24a13'
RED='#b33652'
DARK='#283d51'
LIGHT='#edf4f7'
BG='#ffffff'
font_manager.findfont('Noto Sans CJK JP',fallback_to_default=False)
plt.rcParams.update({'font.family':'Noto Sans CJK JP','font.size':10,'text.color':INK,
      'axes.labelcolor':MUTED,'axes.titlecolor':INK,'axes.titlesize':11,'axes.titleweight':'bold',
      'axes.spines.right':False,'axes.spines.top':False,'axes.edgecolor':GRID,
      'xtick.color':MUTED,'ytick.color':MUTED,'xtick.labelsize':9,'ytick.labelsize':9,
      'xtick.major.size':0,'ytick.major.size':0,'axes.axisbelow':True,'axes.unicode_minus':False,
      'legend.frameon':False,'axes.facecolor':BG,'figure.facecolor':BG,'axes.grid':True,
      'grid.color':GRID,'grid.linewidth':.75})
OUT=ROOT/'figures'
OUT.mkdir(exist_ok=True)


def finish(fig,name,head,subtitle,note):
    h=fig.get_figheight()
    fig.text(.038,1-.19/h,head,ha='left',va='top',fontsize=17,fontweight='bold')
    fig.text(.039,1-.58/h,subtitle,ha='left',va='top',fontsize=10.5,color=MUTED)
    fig.text(.96,1-.28/h,'AmpScribe    /    1.0.0',ha='right',va='top',fontsize=9,
             color=TEAL,fontweight='bold')
    fig.text(.039,.20/h,note,fontsize=9,color=MUTED)
    fig.savefig(OUT/(name+'.png'),dpi=146,metadata={'Software':'AmpScribe Lab'})
    plt.close(fig)


def space_map():
    positions,ratio,near=measurements()
    fig,axs=plt.subplots(1,2,figsize=(12.5,6.1))
    fig.subplots_adjust(left=.072,right=.978,top=.765,bottom=.285,wspace=.112)
    for j,ax in enumerate(axs):
        ax.set(xlim=(-1.58,1.45),ylim=(-.88,.99))
        ax.axhline(0,color='#b0c6d3',lw=1)
        ax.axvline(0,color='#b0c6d3',lw=1)
        ax.set_title('基本の8機種' if not j else '3機種を同じ座標に追加',loc='left',pad=9)
        ax.set_xlabel(f'第1主成分   {ratio[0]:.1%}')
        if not j:
            ax.set_ylabel(f'第2主成分   {ratio[1]:.1%}')
        for point in positions.itertuples():
            if point.kind=='new' and not j:
                continue
            x,y=point.pc1,point.pc2
            if point.kind=='rig':
                ax.scatter(x,y,s=28,color=ORANGE,marker='D',zorder=5)
                dx,dy={'G':(3,9),'I':(8,-4),'H':(0,9),'E':(-9,3),'K':(5,-11),
                       'N':(6,-8),'F':(-6,-11),'L':(-7,6),'M':(0,10)}.get(point.id,(0,10))
                ax.annotate(point.id,(x,y),xytext=(dx,dy),textcoords='offset points',ha='center',
                            va='center',fontsize=9,color=ORANGE,fontweight='bold',zorder=7)
            else:
                color=TEAL if point.kind=='new' else BLUE
                # Short stems separate the two adjacent high-gain labels at G.
                dx,dy={'08':(-.02,.085),'07':(-.04,-.055),'10':(.03,-.067),
                       '09':(.055,.031),'03':(-.04,-.01)}.get(point.id,(0,0))
                ax.plot([x,x+dx],[y,y+dy],color=color,lw=.9)
                ax.scatter(x,y,s=15,color=color,zorder=4)
                ax.text(x+dx,y+dy,point.id,fontsize=8.1,va='center',ha='center',
                        fontweight='bold',color='white',bbox=dict(boxstyle='round,pad=.23',
                        facecolor=color,edgecolor='white',linewidth=.85),zorder=6)
    for i,(kind,l,r) in enumerate([('old',0,5),('old',5,8),('new',8,11),('rig',11,18),('rig',18,25)]):
        cells=positions.loc[l:r-1]
        if i<3:
            x=[.040,.447,.714][i]
        else:
            x=.040 if i==3 else .508
        text='    '.join(f'{s.id}  {s.name}' for s in cells.itertuples())
        fig.text(x,.133 if i<3 else .09,text,fontsize=8.5,color={'old':BLUE,'rig':ORANGE,'new':TEAL}[kind])
    finish(fig,'space','測定した音色の分布','青は従来機種、緑は新機種。橙の A〜N は同じ信号で測った外部ソフトの14設定。',
           f'31項目を6群に分け、従来機種と外部設定だけで軸を決定。2軸で表せる分散は {ratio.sum():.1%}。近さの計算には31項目すべてを使用。')


def small_multiples(kind):
    entries=read('probes').name.tolist()
    fig,axs=plt.subplots(4,3,figsize=(12.3,10.4))
    fig.subplots_adjust(left=.069,right=.978,top=.864,bottom=.095,hspace=.66,wspace=.22)
    curves,harmonics,noise=read('response'),read('harmonics'),read('noise')
    for i,(name,ax) in enumerate(zip(entries,axs.flat)):
        color=BLUE if i<8 else TEAL
        ax.set_title(f'{i+1:02d}    {name}',loc='left',color=color,pad=6)
        if kind=='response':
            data=curves[curves.name==name]
            for key,c,label in [('amp_gain_db',color,'AMP'),('cab_gain_db',ORANGE,'CAB')]:
                vals=data[key]
                reference=np.interp(1000,data.Hz,vals)
                ax.semilogx(data.Hz,vals-reference,color=c,lw=1.8,label=label)
            ax.set(ylim=(-90,21),yticks=[-80,-60,-40,-20,0,20])
        if kind=='noise':
            for level,clr in [(-48,color),(-30,'#93804c'),(-18,RED)]:
                data=noise[(noise.name==name)&(noise.noise=='white')&(noise.dBFS_rms==level)&
                           (noise.center_Hz>0)]
                # dB absolute H1 relative only to the common small-signal 1 kHz value
                if level==-48:
                    reference=float(data.loc[data.center_Hz==1000,'H1_dB'].iloc[0])
                ax.semilogx(data.center_Hz,data.H1_dB-reference,lw=1.8,color=clr,label=f'{level} dBFS')
                ax.fill_between(data.center_Hz,data.H1_dB-reference-data.sd_H1_dB,
                                data.H1_dB-reference+data.sd_H1_dB,color=clr,alpha=.12)
            ax.set(ylim=(-102,21),yticks=[-100,-80,-60,-40,-20,0,20])
        if kind in ('response','noise'):
            ax.set(xticks=[63,125,250,500,1000,2000,4000,8000],
                   xticklabels=['63','125','250','500','1k','2k','4k','8k'],xlim=(45,11000))
            ax.xaxis.set_minor_formatter(NullFormatter())
            ax.tick_params(axis='x',which='minor',length=0)
        if kind=='harmonics':
            h=harmonics[(harmonics.name==name)&(harmonics.input_dbfs==-12)]
            k=np.arange(2,13)
            for offset,f,c in [(-.19,196,color),(.19,82,ORANGE)]:
                mag=h.loc[h.Hz==f,[f'H{j}_dBc' for j in k]].to_numpy().ravel()
                ax.bar(k+offset,np.maximum(mag+85,0),bottom=-85,width=.36,color=c,label=f'{f} Hz')
            ax.set(xticks=k,ylim=(-85,6),yticks=[-80,-60,-40,-20,0],xlim=(1.3,12.7))
        if kind=='level':
            h=harmonics[(harmonics.name==name)&(harmonics.Hz==196)]
            for key,c,label in [('gain_db',color,'Gain'),('even_dBc',ORANGE,'Even'),('odd_dBc',RED,'Odd')]:
                ax.plot(h.input_dbfs,h[key],marker='o',markersize=3.9,lw=1.8,color=c,label=label)
            ax.set(xticks=h.input_dbfs,ylim=(-125,55),yticks=[-120,-80,-40,0,40])
        if i%3==0:
            ax.set_ylabel({'response':'dB','noise':'dB','harmonics':'dBc','level':'dB / dBc'}[kind])
    legend=axs.flat[-1]
    legend.set_axis_off()
    handles,labels=axs.flat[0].get_legend_handles_labels()
    legend.legend(handles,labels,loc='center left',fontsize=11)
    title,sub,foot={
        'response':('周波数応答とキャビネット共振','微小インパルス。青・緑はアンプ全体、橙はキャビネットのフィルター部分。横軸は周波数（Hz）。',
        '各曲線の 1 kHz を 0 dB にそろえた。出力ゲイン、空間処理、マッチ EQ は除外。キャビネット単体にはパワー段のローパスを含めていない。'),
        'noise':('白色ノイズから見た入力強度と応答','1/3オクターブごとの伝達関数 H1。青・緑は −48、黄土は −30、赤は −18 dBFS RMS。横軸は周波数（Hz）。',
        '基準は各機種の −48 dBFS 時の 1 kHz。強く入力したときの利得圧縮も残した。帯は4系列の ±1 標準偏差。'),
        'harmonics':('入力音の高さで変わる倍音','横軸は第2〜12倍音。196 Hz と低音弦相当の 82 Hz をそれぞれ −12 dBFS ピークで入力。',
        '各出力の基音を 0 dBc とし、−85 dBc 未満は非表示。電力和の集計は 196 Hz で第24倍音、82 Hz で第72倍音まで。'),
        'level':('ゲイン、偶数次・奇数次倍音','196 Hz。横軸は入力ピーク（dBFS）。青・緑は基本波の利得、橙と赤は基音を除く偶数次と奇数次の和。',
        '利得は dB、各倍音群は出力基音に対する dBc（第24倍音までの電力和）。−120 dBc を測定の下限とした。')
    }[kind]
    finish(fig,kind,title,sub,foot)


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('plots',nargs='*')
    for plot in cli.parse_args().plots or ['space','response','noise','harmonics','level']:
        if plot=='space':
            space_map()
        else:
            small_multiples(plot)
