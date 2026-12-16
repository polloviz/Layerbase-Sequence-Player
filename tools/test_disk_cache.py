"""Disk cache integration; usage: python tools/test_disk_cache.py build/Release/SequencePlayer.exe build/Release/ImageWriterTests.exe
A defirefly sequence (no download, no license) exported with the cache off, cold and warm must give the
same pixels; the warm run reads every frame from the cache; a rewritten frame and changed settings miss."""
from pathlib import Path
import os,random,shutil,struct,subprocess,sys,tempfile,time

base=Path(__file__).resolve().parents[1]/'build'/'disk-cache-tests';base.mkdir(parents=True,exist_ok=True)
root=Path(tempfile.mkdtemp(prefix='run-',dir=base));app=root/'SequencePlayer.exe';helper=Path(sys.argv[2]).resolve()
shutil.copy2(sys.argv[1],app);(root/'portable.txt').touch();(root/'data').mkdir()
cache=root/'cache';source=root/'render';source.mkdir()
W,H,FRAMES=64,48,list(range(1001,1006))

def write_exr(path,seed):
    """Uncompressed FLOAT RGBA scanline EXR: a dim gradient with isolated fireflies."""
    rng=random.Random(seed);px=[]
    for y in range(H):
        for x in range(W):
            v=0.1+0.2*x/W+0.05*y/H;px.append([v,v*0.9,v*0.8,1.0])
    for _ in range(40):px[rng.randrange(W*H)][:3]=[60.0,50.0,40.0]
    def attr(name,typ,data):return name.encode()+b'\0'+typ.encode()+b'\0'+struct.pack('<i',len(data))+data
    ch=b''.join(c.encode()+b'\0'+struct.pack('<iB3xii',2,0,1,1) for c in 'ABGR')+b'\0'
    box=struct.pack('<iiii',0,0,W-1,H-1)
    header=b'\x76\x2f\x31\x01'+struct.pack('<i',2)+attr('channels','chlist',ch)+attr('compression','compression',b'\0')
    header+=attr('dataWindow','box2i',box)+attr('displayWindow','box2i',box)+attr('lineOrder','lineOrder',b'\0')
    header+=attr('pixelAspectRatio','float',struct.pack('<f',1))+attr('screenWindowCenter','v2f',struct.pack('<ff',0,0))
    header+=attr('screenWindowWidth','float',struct.pack('<f',1))+b'\0'
    blocks=[];size=W*4*4
    for y in range(H):
        row=px[y*W:(y+1)*W];data=b''
        for c in (3,2,1,0):data+=struct.pack('<%df'%W,*[p[c] for p in row])
        blocks.append(struct.pack('<ii',y,size)+data)
    offsets=[];at=len(header)+8*H
    for b in blocks:offsets.append(at);at+=len(b)
    tmp=path.with_suffix('.tmp');tmp.write_bytes(header+struct.pack('<%dQ'%H,*offsets)+b''.join(blocks));os.replace(tmp,path)
for f in FRAMES:write_exr(source/f'beauty.{f}.exr',f);os.utime(source/f'beauty.{f}.exr',(time.time()-60,)*2)   # finished renders: results of files written seconds ago are not stored

startup=subprocess.STARTUPINFO();startup.dwFlags=subprocess.STARTF_USESHOWWINDOW;startup.wShowWindow=0
def settings(enabled=True,folder=cache,extra=''):
    (root/'data'/'settings.ini').write_text(f'checkUpdates=0\nliveRefresh=0\ndiskCache={int(enabled)}\ndiskCacheGB=1\ndiskCacheDir={folder}\n{extra}',encoding='utf-8')
def run(name,finish='defirefly',proxy=None):
    target=root/name;logs=root/('log-'+name);logs.mkdir()
    env={k:v for k,v in os.environ.items() if not k.startswith('SP_')}
    env.update(SP_LOG='1',TEMP=str(logs),TMP=str(logs),SP_TEST_DISK_CACHE_DRAIN='1')
    if finish:env['SP_TEST_FINISH']=finish
    args=[str(app),str(source/'beauty.1001.exr'),'--export-images',str(target),'--image-format','exr-float','--linear']
    if proxy:args+=['--proxy',str(proxy)]
    result=subprocess.run(args,env=env,startupinfo=startup,timeout=120)
    assert result.returncode==0,(name,result.returncode)
    log=(logs/'SequencePlayer.log').read_text(encoding='utf-8',errors='replace')
    return target,log
def pixels(folder):
    out={}
    for f in FRAMES:
        raw=root/'inspect.bin';subprocess.run([str(helper),'--read-exr',str(folder/f'frame.{f}.exr'),str(raw)],check=True)
        out[f]=raw.read_bytes()
    return out
def entries():return sorted(cache.glob('*.lbc')) if cache.exists() else []
def count(log,what):return log.count('disk cache: '+what+' frame')

settings(enabled=False)
off,log=run('off');assert count(log,'hit')+count(log,'miss')==0 and not entries(),'cache switched off but used'
plain,log=run('plain',finish=None)
assert pixels(plain)!=pixels(off),'defirefly did not change the fixture'
settings()
plain2,log=run('plain-on',finish=None)
assert not entries() and count(log,'miss')==0,'a full-resolution EXR decode is not worth caching'
cold,log=run('cold')
assert count(log,'miss')==len(FRAMES) and count(log,'hit')==0,'cold run'
assert len(entries())==len(FRAMES),('every filtered frame stored',len(entries()))
assert not list(cache.glob('*.tmp')),'temporary entry left behind'
warm,log=run('warm')
assert count(log,'hit')==len(FRAMES) and count(log,'miss')==0,'warm run did not read every frame from the cache'
reference=pixels(off);assert pixels(cold)==reference and pixels(warm)==reference,'cache changed the exported pixels'

# A new render of one frame (other size and time) is decoded again, never served from the old entry.
time.sleep(0.05);write_exr(source/'beauty.1003.exr',777)
with open(source/'beauty.1003.exr','ab') as f:f.write(b'\0'*16)   # trailing bytes: another size, same pixels in every reader
old=time.time()-120;os.utime(source/'beauty.1003.exr',(old,old))   # not "still being written"
fresh,log=run('rewritten')
assert count(log,'miss')==1 and count(log,'hit')==len(FRAMES)-1,'rewritten frame not detected'
settings(enabled=False);fresh_off,_=run('rewritten-off');settings()
assert pixels(fresh)==pixels(fresh_off) and pixels(fresh)[1003]!=reference[1003],'rewritten frame served stale pixels'
# Other filter settings, other entries.
settings(extra='defireflyThreshold=3\n');changed,log=run('threshold')
assert count(log,'miss')==len(FRAMES),'changed defirefly threshold reused old entries'
settings()
# An unusable folder leaves the normal path working.
blocker=root/'not-a-folder';blocker.write_text('x')
settings(folder=blocker/'cache');broken,log=run('unwritable')
assert pixels(broken)==pixels(fresh_off),'unusable cache folder changed the result'
print('PASS disk cache: off/cold/warm identical, warm reads every frame, rewritten frame and new settings miss, plain EXR not stored, unusable folder harmless')
