"""Smoke-test only packaged builds on an isolated runner. Never log session URLs or output."""
import os, shutil, subprocess, tempfile
from pathlib import Path
from playwright.sync_api import sync_playwright

def start(args, config):
    p = subprocess.Popen([*args, '--no-browser'], stdout=subprocess.PIPE, text=True,
                         env=dict(os.environ, XDG_CONFIG_HOME=config))
    assert '0.3.3' in p.stdout.readline()
    url = p.stdout.readline().strip()
    assert url.startswith('http://127.0.0.1:')
    return p,url

def check(browser, args, config, full=False):
    proc,url = start(args,config)
    ctx = browser.new_context(permissions=['clipboard-read','clipboard-write'],viewport={'width':1440,'height':960})
    page = ctx.new_page()
    page.set_default_timeout(5000)
    errors=[]
    page.on('pageerror',lambda _:errors.append(1))
    loc = page.locator
    nav = lambda key: loc('nav [data-nav="'+key+'"]').click()
    try:
        page.goto(url)
        loc('.feature button').wait_for()
        if full:
            for name in ['disk','diagnostics']:
                nav(name)
                assert loc('.card').count()==3
                for b in loc('.card button').all():
                    b.click()
                    loc('#sheet dl').wait_for()
                    assert loc('#sheet dd').count()>0
                    page.keyboard.press('Escape')
            print('6 diagnostic views completed', flush=True)
            nav('commands')
            assert loc('.command').count()==32
            assert loc('.command button:disabled').count()==0
            for index,entry in enumerate(loc('.command').all()):
                entry.locator('.copy').click()
                expected=entry.locator('code').text_content()
                assert page.evaluate('navigator.clipboard.readText()')==expected
                assert not loc('dialog').is_visible()
                entry.locator('button:not(.copy)').click()
                loc('#sheet pre').wait_for()
                assert loc('#sheet pre').text_content()
                assert 'Concluído' in loc('#sheet p').first.text_content() or 'parcial' in loc('#sheet p').first.text_content()
                if index==0:
                    for link in loc('#sheet a').all():
                        with page.expect_download() as e:
                            link.click()
                        data=Path(e.value.path()).read_bytes()
                        assert len(data)>50
                        if link.text_content()=='PDF':
                            assert data.startswith(b'%PDF')
                page.keyboard.press('Escape')
            print('32 command executions and 32 clipboard checks, TXT and PDF passed',flush=True)
            loc('input[type=search]').fill('uname -r')
            assert loc('.command').count()==1
            nav('history')
            assert loc('.history').count()==8
            nav('settings')
            for n in (60,157,500):
                loc('#zoom').fill(str(n))
                loc('#zoom').press('Enter')
                assert abs(page.evaluate('parseFloat(getComputedStyle(document.documentElement).fontSize)')-17*n/100)<.1
            page.keyboard.press('Control+0')
            assert loc('#zoom').input_value()=='100'
            loc('#bar button').last.click()
            loc('#bar button').first.click()
            page.locator('html[lang=en]').wait_for(state='attached')
            page.set_viewport_size({'width':390,'height':820})
            nav('home')
            assert page.evaluate('document.documentElement.scrollWidth<=innerWidth')
        else:
            assert loc('html').get_attribute('lang')=='en'
            nav('commands')
            loc('.command button:not(.copy)').first.click()
            loc('#sheet pre').wait_for()
            page.keyboard.press('Escape')
        assert not errors
        nav('end')
        loc('dialog .primary').click()
        assert proc.wait(timeout=8)==0
    finally:
        ctx.close()
        if proc.poll() is None:
            proc.terminate()
            proc.wait(timeout=10)

if __name__=='__main__':
    step='browser'
    try:
        with tempfile.TemporaryDirectory() as config,sync_playwright() as pw:
            browser=pw.chromium.launch(executable_path=shutil.which('google-chrome'),headless=True)
            step='installed deb'
            check(browser,['/usr/bin/speeddisc'],config,True)
            step='portable'
            check(browser,[os.environ['RUNNER_TEMP']+'/SpeedDisc-Linux-amd64/SpeedDisc-Linux'],config)
            step='AppImage'
            check(browser,['dist/SpeedDisc-Linux-x86_64.AppImage','--appimage-extract-and-run'],config)
            browser.close()
            print('Browser checks passed for all three packages.')
    except Exception as error:
        import traceback
        print('Failed stage:',step,type(error).__name__,[x.lineno for x in traceback.extract_tb(error.__traceback__) if x.filename.endswith('test-linux.py')])
        raise SystemExit(1) from None
