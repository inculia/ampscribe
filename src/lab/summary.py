"""Validate one full AmpScribe run and write paired, level-matched summaries."""
import numpy as np
import pandas as pd
from space import read, save, ROOT

KEYS = ['source', 'target', 'part', 'pair']
METRICS = ['mr', 'lsd', 'band', 'harm', 'env', 'attack', 'decay']
ADDED = ['Prism OD', 'Iron Pulse', 'Fuzz Bloom']


def summarize():
    data = read('test')
    assert set(data.method) == {'ampscribe'}
    assert len(data) == 408 and not data.duplicated(KEYS + ['stage']).any()
    assert set(data.stage) == {'import', 'play'} and set(data.pair) == {'same', 'cross'}
    assert data.groupby(['pair', 'stage']).size().eq(102).all()
    assert data.part.eq(data.reference).equals(data.pair.eq('same'))
    assert set(data.amp) <= set(read('probes').name)
    assert np.isfinite(data[['mr', 'lsd', 'band']]).all().all()
    assert (data[METRICS].dropna() >= 0).all().all()
    bands = [key for key in data if key.startswith('Hz')]
    assert len(bands) == 14
    before = data[data.stage == 'import'].set_index(KEYS).sort_index()
    after = data[data.stage == 'play'].set_index(KEYS).sort_index()
    assert before.index.equals(after.index) and before.amp.equals(after.amp)
    changed = after.amp.isin(ADDED)
    drops = read('drop-test')
    assert len(drops) == 2*changed.sum() and not drops.duplicated(KEYS + ['drop']).any()
    score = after[METRICS].copy()
    by_amp = []
    for mode in ['one', 'three']:
        without = drops[drops['drop'] == mode].set_index(KEYS).sort_index()
        assert without.index.equals(after[changed].index)
        assert after[changed].amp.equals(without.selected)
        assert not (without.selected == without.alternative).any()
        np.testing.assert_allclose(without.selected_mr, after[changed].mr, atol=1e-6)
        if mode == 'three':
            assert not without.alternative.isin(ADDED).any()
            score.loc[without.index] = without[METRICS]
        else:
            for (pair, amp), group in without.groupby(['pair', 'selected']):
                delta = group.mr - group.selected_mr
                by_amp.append(dict(pair=pair, amp=amp, selected=len(group),
                                   wins=int((delta > 0).sum()), mr=group.selected_mr.mean(),
                                   alternative=group.mr.mean(), mean_reduction=delta.mean()))
    save(pd.DataFrame(by_amp), 'by-amp')
    table = pd.concat({'import': before[METRICS], 'play': after[METRICS],
                       'masked': score}, names=['stage']).reset_index()
    for keys, file in [(['pair','stage'], 'scores'), (['pair','stage','source','target'], 'by-target')]:
        view = table.groupby(keys)[METRICS]
        save(view.mean().join(view.count().add_suffix('_n')).reset_index(), file)
    absolute = data[bands].abs().groupby([data.pair, data.stage]).mean().reset_index()
    save(absolute, 'band-errors')
    perf = read('performance')
    assert set(perf.phase) == {'import','learn','stock','eq14','stereo'}
    assert perf.vst_bytes.nunique() == 1 and perf.vst_sha256.nunique() == 1
    assert set(perf.run) == {0, 1}
    render = perf[perf.phase.isin(['stock','eq14'])]
    assert render.amp.nunique() == 11 and render.core_pct.gt(0).all()
    assert render.groupby(['phase','amp','run']).size().nunique() == 1
    by = render.groupby(['phase', 'amp']).core_pct
    save(by.agg(['median','min','max','count']).reset_index(), 'cpu')
    times = perf.groupby('phase').agg(ms=('wall_ms','median'), n=('wall_ms','size'),
                                   peak_KiB=('rss_KiB','max'), vst_bytes=('vst_bytes','first'))
    save(times.reset_index(), 'cost')
    print(table.groupby(['pair','stage'])[METRICS].mean().round(4).to_string())
    print(times.round(2).to_string())
    print("All rows and pairings verified in", ROOT)


if __name__ == '__main__':
    summarize()
