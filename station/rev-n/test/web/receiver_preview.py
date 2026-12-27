"""Browser scenarios for the desk. Zero physical device traffic.
Run from controller root with python3 test/web/receiver_preview.py [image-directory].
Install Python Playwright and Chromium, or set CHROMIUM_PATH to the browser executable.
"""
from pathlib import Path
import json, os, subprocess, sys, tempfile
from playwright.sync_api import sync_playwright
with tempfile.TemporaryDirectory() as temp, sync_playwright() as pw:
    out=Path(sys.argv[1] if len(sys.argv)>1 else temp).resolve()
    out.mkdir(exist_ok=True,parents=True)
    html=Path(temp)/'demo.html'
    subprocess.run([sys.executable,'scripts/preview.py',str(html)],check=True)
    browser=pw.chromium.launch(executable_path=os.getenv('CHROMIUM_PATH'))
    p=browser.new_page(viewport={'width':1280,'height':820})
    errors=[]; remote=[]
    p.on('pageerror',lambda e:errors.append(str(e)))
    p.on('request',lambda r: remote.append(r.url) if not r.url.startswith('file:') else None)
    p.set_default_timeout(3500)
    p.goto(html.as_uri())
    def text(css):return p.locator(css).text_content()
    def click(css):p.locator(css).click()
    def shot(name):p.screenshot(path=out/('W6CX_RevN_'+name+'.png'),full_page=True)
    def check(program,expected,out1='Keyed'):
        assert text('#program strong')==program
        assert p.locator('.key.on b').all_text_contents()==expected
        assert text('#out strong')==out1
    assert text('#mode')=='Auto' and text('#out strong')=='Released'
    shot('Boot')
    click('#start');assert text('#mode')=='Manual'
    click('#clear');click('#arm');p.select_option('#polarity','low');p.check('#verified');click('#arming button[type=submit]')
    click('#rx1');click('#rx2');click('#pc2')
    check('Multi View',['KEY 1'])
    assert text('#preview strong')=='PC2'
    assert p.locator('.receiver').count()==6
    shot('Multi')
    click('#pc2');assert text('#preview strong')=='RX2'
    click('#rx2');check('Multi View',['KEY 1','KEY 4'])
    p.evaluate("window.receiverSimulation.skip(17000)");p.wait_for_timeout(270)
    assert text('#hold') in ['00:43','00:42','00:41'];shot('Key4')
    for id in ['pc1','pc2','rx2','rx3','rx4']:
        click('#'+id);check('Multi View',['KEY 1'])
        assert text('#preview strong')==id.upper() and p.locator('#step').is_disabled()
        click('#'+id);check('Multi View',['KEY 1','KEY 4'])
        assert text('#preview strong')=='RX1'
    click('#step');check('RX1',['DSK 1']);shot('Single')
    click('#rx2');click('#rx3');click('#rx1');check('Multi View',[])
    click('#rx1');check('Multi View',['KEY 1']);assert text('#preview strong')=='RX1'
    click('#rx2');click('#rx3');check('Multi View',['KEY 1','KEY 4'])
    click('#clear');check('MP1',[]);assert text('#tx') in ['02:00','01:59']
    assert p.locator('#step').is_disabled()
    p.evaluate("window.receiverSimulation.skip(26000)");p.wait_for_timeout(270);shot('Idle')
    click('#pc2');check('MP1',[])
    assert p.locator('#end').is_enabled()
    click('#pc2');click('#rx1');check('RX1',['DSK 1'])
    assert p.locator('#end').is_disabled()
    click('#clear');click('#end');check('MP1',[],'Released');shot('Timeout')
    click('#pc1');check('PC1',['DSK 1'],'Released')
    click('#rx1');check('Multi View',['KEY 1'],'Released')
    assert text('#preview strong')=='PC1'
    click('#rx1');check('PC1',['DSK 1'],'Released')
    click('#clear');click('#rx1');check('RX1',['DSK 1'],'Released')
    click('#stop');click('#setup');p.fill('#ip','999.0.0.3');click('#apply')
    assert 'unicast' in text('#configNote')
    p.fill('#ip','192.0.2.33');click('#apply');click('#start')
    check('RX1',['DSK 1'],'Released')
    click('#stop');click('#arm');click('#arming button[type=submit]')
    assert p.locator('#confirm').is_visible()
    p.select_option('#polarity','low');p.check('#verified');click('#arming button[type=submit]')
    check('RX1',['DSK 1'])
    click('#clear');click('#end');click('#stop')
    click('#arm');p.select_option('#polarity','low');p.check('#verified');click('#arming button[type=submit]')
    click('#rx4');check('MP1',[],'Armed');shot('Waiting')
    click('#rx1');click('#rx4');check('MP1',[],'Armed')
    click('#clear');click('#rx1');check('RX1',['DSK 1'])
    click('#clear');click('#pc1');check('PC1',['DSK 1'])
    click('#rx2');check('Multi View',['KEY 3']);assert text('#preview strong')=='RX2'
    shot('PC1_Key3')
    click('#rx1');check('Multi View',['KEY 1']);assert text('#preview strong')=='PC1'
    click('#rx2');shot('PC1_RX1')
    click('#pc1');check('Multi View',['KEY 1','KEY 4'])
    click('#pc1');click('#rx1');check('PC1',['DSK 1'])
    click("#simulateMode"); assert text("#mode")=="Manual" and text("#out strong")=="Released";shot("Manual")
    click("#start"); assert text("#mode")=="Auto" and text("#out strong")=="Released";shot("Auto")
    click("#start");assert text("#mode")=="Manual"
    click("#simulateMode");assert text("#mode")=="Auto"
    assert text('#switchState')=='IN8 closed · IN8'
    click('#start');assert text('#mode')=='Manual' and text('#switchState')=='IN8 closed · Web'
    click('#simulateMode');assert text('#mode')=='Manual' and text('#switchState')=='IN8 open · IN8'
    click('#simulateMode');assert text('#mode')=='Auto' and text('#out strong')=='Released'
    print("PASS: maintained IN8, web override, same-mode edge, disarm and video-only resume")
    click('#reset')
    s=p.evaluate("JSON.parse(JSON.stringify(window.receiverSimulation.api('desk')))")
    for width in [320,390,600,768,990,1280]:
        p.set_viewport_size(dict(width=width,height=830))
        p.wait_for_timeout(250)
        assert p.evaluate("document.documentElement.scrollWidth<=innerWidth"),width
        if width==390:shot('Mobile')
    assert not remote and not errors,(remote,errors)
    print('PASS: demo, secondary and lead loss, queue, timers, re-lock, release, arm, setup, 6 widths, zero remote requests.')
    p.close()
    p=browser.new_page()
    p.on('pageerror',lambda e:errors.append(str(e)))
    p.set_default_timeout(3500)
    writes=[]
    def mock(route):
        r=route.request
        path=r.url.split('desk.invalid/')[-1]
        if path=='api/desk':return route.fulfill(json=s)
        if path.startswith('api/'):
            writes.append((path,r.headers.get('x-csrf-token'),r.post_data_json))
            return route.fulfill(json={'ok':True})
        if path in ('','station.js','station.css'):
            return route.fulfill(path=Path('web')/(path or 'station.html'))
        route.abort()
    p.route('**/*',mock)
    p.goto('http://desk.invalid/')
    p.locator('#program.live').wait_for()
    assert p.locator('#sim').is_hidden() and p.locator('button.receiver').count()==0
    s['desk']['pending']=True;s['desk']['targetProgram']=5
    p.wait_for_function("document.querySelector('#reason').textContent.includes('target RX3')")
    assert text('#program strong')=='Multi View'
    s['atem']['keys']['live']=False
    p.wait_for_function("document.querySelector('#program strong').textContent==='—'")
    assert not p.locator('.key.on').count()
    click('#stop');p.wait_for_timeout(120)
    assert writes==[('api/ptt','offline',{'action':'release'})],writes
    s['mode']='manual'
    s['ptt'].update(released=True,armed=False,applied=False,ready=True)
    s['atem']['keys'].update(live=True,ready=True,air=[False]*4,fill=[5,None,4,None])
    s['desk'].update(phase='paused',key1Ready=False,pending=False,blockedBy='Verify KEY 1')
    p.wait_for_function("document.querySelector('#fillState').textContent.includes('RX3')")
    click('#setup');click('#assign')
    p.wait_for_timeout(150)
    assert writes[-1]==('api/action','offline',dict(action='key',op='fill',target=1,expected=5,value=3,generation=1))
    assert 'confirmed' not in text('#fillState')
    s['atem']['keys']['fill'][0]=3
    s['desk'].update(key1Ready=True,blockedBy='')
    p.wait_for_function("document.querySelector('#fillState').textContent.includes('RX1 confirmed')")
    assert not p.locator('#assign').is_visible()
    assert not errors,errors
    assert p.locator('#in2').is_disabled()
    click('#assign3');p.wait_for_timeout(200)
    assert writes[-1]==('api/action','offline',dict(action='key',op='fill',target=3,expected=4,value=1,generation=1))
    s['atem']['keys']['fill'][2]=1
    p.wait_for_function("document.querySelector('#fill3').textContent.includes('PC1 confirmed')")
    print('PASS: PC1 and RX1 starters, KEY 3, PC1 Preview priority, PC2 TCP label and locked polarity.')
    print('PASS: embedded assets with mock /api/desk, independent Program, KEY 1 fill and tally readbacks, offline ATEM and CSRF release.')
    browser.close()
