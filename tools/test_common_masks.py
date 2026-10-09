"""Common-mask integration across real decode, GPU, projects and float exports."""
from pathlib import Path
import os, shutil, struct, subprocess, sys, tempfile, zlib
base=Path(__file__).resolve().parents[1]/'build'/'mask-tests';base.mkdir(exist_ok=True)
root=Path(tempfile.mkdtemp(prefix='run-',dir=base));app=root/'SequencePlayer.exe'
shutil.copy2(sys.argv[1],app)
plugin=Path(sys.argv[1]).resolve().parent/'LayerbaseBloom.dll'
if plugin.exists():shutil.copy2(plugin,root/plugin.name)
helper=Path(sys.argv[2]).resolve();(root/'portable.txt').touch();(root/'data').mkdir()
startup=subprocess.STARTUPINFO();startup.dwFlags=subprocess.STARTF_USESHOWWINDOW;startup.wShowWindow=0
def png(path,v,w=8,h=4):
 def chunk(n,b):return struct.pack('>I',len(b))+n+b+struct.pack('>I',zlib.crc32(n+b))
 raw=b''.join(b'\0'+b''.join(bytes(v(x,y)) for x in range(w)) for y in range(h))
 path.write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(raw))+chunk(b'IEND',b''))
source=root/'source';source.mkdir();masks=root/'masks';masks.mkdir()
for n in [1001,1002,1003]:png(source/f'beauty.{n}.png',lambda x,y:(100,70,40,128))
png(masks/'mask.1001.png',lambda x,y:(0,0,0,255));png(masks/'mask.1003.png',lambda x,y:(255,255,255,255))
subprocess.run([str(helper),'--mask-fixture',str(source)],check=True)
def env(**extra):
 e={k:v for k,v in os.environ.items() if not k.startswith('SP_TEST_')};e.update(extra);return e
def reset(): (root/'data/settings.ini').write_text('checkUpdates=0\nliveRefresh=0\n')
def run(name,src=None,args=(),**extra):
 reset();target=root/name
 p=subprocess.run([str(app),str(src or source/'beauty.1001.png'),'--export-images',str(target),'--image-format','exr-float',*args],env=env(**extra),startupinfo=startup,timeout=40)
 assert p.returncode==0,(name,p.returncode)
 return target
def read(folder,n=1001):
 raw=root/'read.bin';subprocess.run([str(helper),'--read-exr',str(folder/f'frame.{n}.exr'),str(raw)],check=True)
 b=raw.read_bytes();w,h=struct.unpack_from('<ii',b);return struct.unpack_from('<'+'f'*(w*h*4),b,8)
original=run('original');graded=run('graded',SP_TEST_GRADE='1')
assert read(original)!=read(graded),'grade fixture inactive'
params=dict(SP_TEST_GRADE='1',SP_TEST_MASK_TARGET='0',SP_TEST_MASK_FILE=str(masks/'mask.1001.png'))
local=run('local',**params);inv=run('inverted',**dict(params,SP_TEST_MASK_INVERT='1'));preview=run('preview',args=('--proxy','4'),**dict(params,SP_TEST_MASK_PREVIEW='1'))
for n in [1001,1002,1003]:
 assert read(local,n)==read(original if n!=1003 else graded,n),('number match',n)
 assert read(inv,n)==read(graded if n==1001 else original,n),('missing inversion',n)
 assert read(preview,n)==read(local,n),('proxy/preview',n)
 assert read(local,n)[3::4]==read(original,n)[3::4],('alpha',n)
missing=run('missing',**dict(params,SP_TEST_MASK_FILE=str(masks/'absent.1001.png'),SP_TEST_MASK_INVERT='1'))
assert read(missing)==read(original),'missing mask must never enable global effect'
# Real source-alpha mask coverage, independent of beauty alpha.
lo=run('linear-original',args=('--linear',));lg=run('linear-grade',args=('--linear',),SP_TEST_GRADE='1')
alpha=run('alpha',args=('--linear',),SP_TEST_GRADE='1',SP_TEST_MASK_TARGET='0',SP_TEST_MASK_SOURCE='1')
a,b,c=read(lo),read(lg),read(alpha)
assert all(abs(c[i]-(a[i]+(b[i]-a[i])*128/255))<2e-5 for i in range(len(a)) if i%4!=3),'source alpha coverage'
# CPU filter before proxy, with an isolated bright pixel.
for n in [1001,1002,1003]:png(source/f'spike.{n}.png',lambda x,y:(255,255,255,128) if (x,y)==(16,16) else (10,10,10,128),32,32)
spike=source/'spike.1001.png';clean=run('spike-original',spike);fire=run('fire',spike,SP_TEST_FINISH='defirefly')
assert read(clean)!=read(fire),'Defirefly fixture inactive'
firemask=run('fire-mask',spike,args=('--proxy','4'),SP_TEST_FINISH='defirefly',SP_TEST_MASK_TARGET='7',SP_TEST_MASK_FILE=str(masks/'mask.1001.png'))
assert read(firemask)==read(clean) and read(firemask,1002)==read(clean,1002) and read(firemask,1003)==read(fire,1003),'CPU mask coverage/export'
if plugin.exists():
 bloom=run('bloom',spike,SP_TEST_FINISH='bloom');assert read(bloom)!=read(clean),'Bloom fixture inactive'
 bm=run('bloom-mask',spike,SP_TEST_FINISH='bloom',SP_TEST_MASK_TARGET='9',SP_TEST_MASK_FILE=str(masks/'mask.1001.png'))
 assert read(bm)==read(clean) and read(bm,1002)==read(clean,1002) and read(bm,1003)==read(bloom,1003),'Bloom result mask'
# Independent Cryptomatte coverage from the source and from an external file.
crypto=source/'crypto.1001.exr';co=run('crypto-original',crypto,args=('--linear',));cg=run('crypto-grade',crypto,args=('--linear',),SP_TEST_GRADE='1')
cp=dict(SP_TEST_GRADE='1',SP_TEST_MASK_TARGET='0',SP_TEST_MASK_SOURCE='5',SP_TEST_MASK_LAYER='CryptoObject',SP_TEST_MASK_IDS='3f800000')
cm=run('crypto-local',crypto,args=('--linear',),**cp)
a,b,c=read(co),read(cg),read(cm)
assert c[3::4]==a[3::4],'crypto must not replace beauty alpha'
for y in range(8):
 for x in range(16):
  for channel in range(3):
   i=(y*16+x)*4+channel;assert abs(c[i]-(a[i]+(b[i]-a[i])*(.25 if x<8 else .75)))<1e-5,('crypto coverage',x,y,channel,c[i],a[i],b[i])
ce=run('crypto-external',crypto,args=('--linear',),**dict(cp,SP_TEST_MASK_FILE=str(crypto)))
assert read(ce)==c,'external Cryptomatte'
broken=root/'broken';broken.mkdir()
shutil.copy2(source/'crypto.1001.exr',broken/'mask.1001.exr')
shutil.copy2(co/'frame.1002.exr',broken/'mask.1002.exr')
shutil.copy2(source/'crypto.1003.exr',broken/'mask.1003.exr')
cb=run('crypto-missing-group',crypto,args=('--linear',),**dict(cp,SP_TEST_MASK_FILE=str(broken/'mask.1001.exr'),SP_TEST_MASK_INVERT='1'))
assert read(cb,1002)==read(co,1002),'missing Cryptomatte group with inversion must give zero coverage'
gaps=root/'crypto-gaps';gaps.mkdir();shutil.copy2(source/'crypto.1003.exr',gaps/'mask.1003.exr')
cc=run('crypto-missing-first',crypto,args=('--linear',),**dict(cp,SP_TEST_MASK_FILE=str(gaps/'mask.1001.exr')))
assert read(cc)==read(co) and read(cc,1003)==read(cm,1003),'missing configured first mask frame must retain later frames'
# Persist relative mask paths, allow missing mask dependencies, retain inversion.
reset();project=root/'mask.lbsp'
p=subprocess.run([str(app),str(source/'beauty.1001.png')],env=env(**dict(params,SP_TEST_PROJECT_SAVE=str(project))),startupinfo=startup,timeout=30);assert p.returncode==0
text=project.read_text(encoding='utf-8');assert 'mask0.path: masks/mask.1001.png' in text or 'mask0.path: masks\\mask.1001.png' in text,'mask path must be relative'
again=root/'again.lbsp';p=subprocess.run([str(app),str(project)],env=env(SP_TEST_PROJECT_SAVE=str(again)),startupinfo=startup,timeout=30);assert p.returncode==0 and again.read_text(encoding='utf-8')==text,'mask project roundtrip'
missing_project=root/'missing.lbsp';missing_project.write_text(text.replace('mask.1001.png','lost.1001.png'),encoding='utf-8')
restored=run('missing-project',missing_project);assert read(restored)==read(original),'missing project mask must be zero coverage'
print('PASS common masks: GPU and CPU coverage, source alpha, independent/external Cryptomatte, exact frame gaps, missing/inverted, proxy/preview exclusion, relative projects')
