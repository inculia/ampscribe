"""Validate the built listening room, including its actual offline media and controls."""
import argparse
from pathlib import Path
from playwright.sync_api import sync_playwright


def run(args):
    errors=[]
    with sync_playwright() as p:
        browser=p.chromium.launch(executable_path=args.chromium,headless=True)
        ctx=browser.new_context(offline=True,locale='ja-JP',viewport={'width':1200,'height':1020})
        page=ctx.new_page()
        page.on('pageerror',lambda e:errors.append(str(e)))
        page.on('request',lambda req:errors.append(req.url[:80]) if req.url.startswith('http') else None)
        page.set_default_timeout(15000)
        # Exercise the single document offline, with no filesystem URL access.
        page.set_content(args.file.read_text(encoding='utf-8'),timeout=60000)
        page.evaluate('document.fonts.ready')
        assert page.locator('#parts button').count()==10
        assert page.locator('#amps button').count()==12
        assert page.locator('#amps em').count()==3
        for w in [1200,900,768,480,390,320]:
            page.set_viewport_size({'width':w,'height':1020 if w>700 else 822})
            assert page.evaluate('document.documentElement.scrollWidth<=innerWidth'),w
            if args.images and w in [1200,390]:
                page.screenshot(path=str(args.images/f'listen-{w}.png'),full_page=True)
        page.locator('#select').select_option('1')
        assert '刻み' in page.inner_text('#name')
        page.locator('#play').click()
        page.wait_for_function('playing && active && now()>.6')
        page.locator('#amps button').nth(10).click()
        page.wait_for_function('active && selected().amp===10 && active.node.buffer===cache.get(item().files[10].file)')
        assert page.evaluate('now()>.5') and 'Iron Pulse' in page.inner_text('#tone')
        page.keyboard.press('d')
        page.wait_for_function('selected().amp===0 && now()>.5')
        page.locator('#versus').click()
        assert page.inner_text('#tone')=='Iron Pulse'
        page.locator('#play').click()
        assert page.evaluate('!playing && !active && playhead>.5')
        page.locator('#reset').click()
        assert page.evaluate('!playing && playhead===0')
        page.locator('#compare').click()
        assert page.locator('#amps button').count()==4
        assert page.locator('#parts button').count()==6
        page.set_viewport_size({'width':1200,'height':830})
        page.locator('#parts button').nth(4).click()
        page.locator('#versus').click()
        assert page.inner_text('#tone')=='お手本'
        page.locator('#loop').click()
        page.locator('#volume').fill('44')
        page.locator('#progress').fill('6.18')
        page.locator('#play').click()
        page.wait_for_function('!loop && !active && !playing && now()===0')
        assert not page.inner_text('#status')
        page.locator('#loop').click()
        page.locator('#progress').fill('6.28')
        page.locator('#play').click()
        page.wait_for_function('loop && active && now()<2')
        page.locator('#play').click()
        if args.images:
            page.screenshot(path=str(args.images/'listen-compare.png'),full_page=True)
        page.locator('#stock').click()
        assert page.inner_text('#tone')=='Iron Pulse' and '刻み' in page.inner_text('#name')
        page.locator('#play').click()
        page.evaluate('for(let i=0;i<60;++i)changeAmp((i*7)%12)')
        page.wait_for_function('active && active.node.buffer===cache.get(item().files[selected().amp].file)')
        page.locator('#play').click()
        assert not page.inner_text('#status')
        count=page.evaluate('''async ()=>{
          let n=0;
          const keys=new Set();
          for (const row of [...catalog.stock,...catalog.compare]){
            const levels=row.files.map(clip=>clip.lufs);
            if(Math.max(...levels)-Math.min(...levels)>.5) throw Error('Level');
            for(const clip of row.files){
              if(keys.has(clip.file)) throw Error('Repeated file');
              keys.add(clip.file);
              const b=await buffer(clip);
              if(b.numberOfChannels!==2 || Math.abs(row.duration-b.duration)>.05 ||
                 clip.peak>-.8 || cache.size>6) throw Error(clip.file);
              const x=b.getChannelData(0);
              let energy=0;
              for(let i=0;i<x.length;i+=13) energy+=x[i]*x[i];
              if(!Number.isFinite(energy)||energy<.01) throw Error('Silent');
              n++;
            }
          }
          return n;
        }''')
        assert count==144
        assert not errors,errors
        print('144 stereo clips, seek, loop, switching, key, six viewport widths, no network requests')
        browser.close()


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('file',type=Path)
    cli.add_argument('--chromium',default='/usr/bin/chromium')
    cli.add_argument('--images',type=Path)
    run(cli.parse_args())
