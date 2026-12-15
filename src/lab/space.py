"""Fixed-coordinate map from measurements only. Does not touch test recordings."""
import os
from pathlib import Path
import numpy as np
import pandas as pd
from scipy.spatial.distance import cdist
from sklearn.decomposition import PCA

ROOT=Path(os.getenv('TT_RESULTS',Path(__file__).resolve().parent.parent/'build'/'measurements'))
RAW=ROOT/'raw'
def read(name):
    return pd.read_csv(RAW/(name+'.csv'))


def save(df,name):
    df.to_csv(ROOT/(name+'.csv'),index=False,float_format='%.8g',lineterminator='\n')


def measurements():
    prod,rigs=read('probes'),read('external')
    df=pd.concat([prod,rigs],ignore_index=True).set_index('name')
    noise=pd.concat([read('noise'),read('rig-noise')],ignore_index=True)
    assert len(df)==25 and df.index.is_unique
    # The same Welch probe is available for all 25 paths. Small-signal
    # impulse responses are available only on isolated product channels.
    rounded=noise.center_Hz.round().astype(int)
    h=noise.loc[(noise.noise=='white')&(noise.dBFS_rms==-48)].assign(hz=rounded)
    h=h.pivot(index='name',columns='hz',values='H1_dB')
    hz=[63,99,198,397,794,1587,3175,5040,8000]
    nearest=[h.columns[np.argmin(np.abs(h.columns-f))] for f in hz]
    fr=h[nearest].sub(h[1000],axis='index').clip(-50,50)
    fr.columns=['white_'+str(f) for f in nearest]
    mask=noise.center_Hz.eq(0)
    r=noise.loc[mask].pivot(index='name',columns=['noise','dBFS_rms'],values='residual')
    r=10*np.log10(r.clip(lower=1e-5))
    r.columns=['residual_'+color+str(-level) for color,level in r.columns]
    # Equal total weight for each family of features. Preserve absolute
    # compression and gain slopes, remove the arbitrary mic/output level.
    groups={
        'filter':fr,
        'drive':pd.DataFrame({'compression':df.compression,
                               'slope1':df.gain48-df.gain24,
                               'slope2':df.gain24-df.gain12,
                               'thd24':df.thd24.clip(lower=-80),
                               'thd12':df.thd12.clip(lower=-80)}),
        'nonlinear':df[['even24','odd24','even12','odd12','imd24','imd12']].clip(lower=-80),
        'low E':df[['lowEven','lowOdd','lowGrain']].clip(lower=-90),
        'time':df[['attack','decay']],
        'noise':r
    }
    x=pd.concat(list(groups.values()),axis=1).loc[df.index]
    assert np.isfinite(x).all().all() and x.columns.is_unique
    weights=[1/np.sqrt(len(value.columns)*len(groups)) for value in groups.values()
             for col in value.columns]
    keep=np.r_[:8,11:len(df)]
    x0=x.iloc[keep]
    center=x0.mean()
    scale=x0.std(ddof=0)
    assert min(scale)>0
    z=((x-center)/scale*weights).to_numpy()
    pca=PCA(n_components=2,svd_solver='full').fit(z[keep,:])
    p=pca.transform(z)
    labels=[f'{i+1:02}' for i in range(len(prod))]+[chr(65+i) for i in range(len(rigs))]
    out=pd.DataFrame({'id':labels,'name':x.index,'pc1':p[:,0],'pc2':p[:,1],
                      'kind':['old']*8+['new']*3+['rig']*len(rigs)})
    load=pd.DataFrame({'family':[key for key,value in groups.items() for _ in value],
        'feature':x.columns,'mean':center.to_numpy(),'sd':scale.to_numpy(),'weight':weights,
        'pc1':pca.components_[0],'pc2':pca.components_[1]})
    save(out,'pca')
    save(load,'pca-model')
    save(x.reset_index(),'features')
    d=cdist(z,z)
    save(pd.DataFrame(d,index=x.index,columns=x.index).reset_index(),'distance')
    np.fill_diagonal(d,np.inf)
    near=out[['id','name','kind']].copy()
    for i,j in [(8,'before'),(11,'after')]:
        chosen=d[:,:i].argmin(axis=1)
        near[j]=x.index[chosen]
        near[j+'_distance']=d[np.arange(len(x)),chosen]
    save(near,'neighbors')
    return out,pca.explained_variance_ratio_,near


def diagnosis():
    gaps=read('gaps')
    assert len(gaps)==51*11*4
    groups=['source','target','amp','eq','cab_delta']
    old=read('probes').name[:8]
    values=gaps.groupby(groups,as_index=False).mr.mean()
    summary=[]
    for (source,target),g in values.groupby(['source','target']):
        a=g[g.amp.isin(old)]
        row=dict(source=source,target=target)
        for label,sel in [('raw',a[a['eq']==0]),('eq',a[(a['eq']==1)&(a.cab_delta==0)]),
                          ('cut',a[a['eq']==1]),('all',g[g['eq']==1])]:
            best=sel.loc[sel.mr.idxmin()]
            row.update({label:best.mr,label+'_amp':best.amp,label+'_cut':best.cab_delta})
        summary.append(row)
    save(pd.DataFrame(summary),'diagnosis')
    swaps=read('swap')
    assert len(swaps)==240
    ab=swaps[swaps['eq']==1].groupby(['target','new_head','new_cab']).mr.mean().unstack([1,2])
    ab=ab.reindex(columns=[(0,0),(0,1),(1,0),(1,1)])
    ab.columns=['old','cab_only','head_only','both']
    save(ab.reset_index(),'swaps')
    top=read('shortlist')
    assert len(top)==51*2*3
    top['score']=top.dyn+.10*top.spectral-.15*np.log(.05+top.prob)+.25*(top['rank']>1)
    group=top.groupby(['pair','target','part'])
    choices=[]
    for name,idx in [('rank',group['rank'].idxmin()),('rerank',group.score.idxmin()),
                     ('oracle',group.mr.idxmin())]:
        for pair,u in top.loc[idx].groupby('pair'):
            choices.append(dict(pair=pair,policy=name,mr=u.mr.mean(),lsd=u.lsd.mean(),
                                changes=int((u['rank']>1).sum()),n=len(u)))
    save(pd.DataFrame(choices),'rerank')


if __name__=='__main__':
    info,explained,near=measurements()
    diagnosis()
    print('Explained variance',explained)
    print(near.round(3).to_string(index=False))
