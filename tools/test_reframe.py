"""Real app reframe exports and project integration; outputs isolated under build/."""
from pathlib import Path
import os,shutil,struct,subprocess,sys,tempfile,zlib
base=Path(__file__).resolve().parents[1]/'build'/'reframe-tests';base.mkdir(exist_ok=True)
root=Path(tempfile.mkdtemp(prefix='run-',dir=base));app=root/'SequencePlayer.exe';helper=Path(sys.argv[2]).resolve();ffmpeg=Path(sys.argv[3]).resolve()
shutil.copy2(sys.argv[1],app);(root/'portable.txt').touch();(root/'data').mkdir()
(root/'data/settings.ini').write_text('checkUpdates=0\nliveRefresh=0\nffmpegPath='+str(ffmpeg)+'\n')
def chunk(n,b):return struct.pack('>I',len(b))+n+b+struct.pack('>I',zlib.crc32(n+b))
raw=b''.join(b'\0'+b''.join(bytes((x*4,y*8,64,128)) for x in range(32)) for y in range(16))
png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',32,16,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(raw))+chunk(b'IEND',b'')
for n in [1001,1002]:(root/f'source.{n}.png').write_bytes(png)
startup=subprocess.STARTUPINFO();startup.dwFlags=subprocess.STARTF_USESHOWWINDOW;startup.wShowWindow=0
def env(**extra):
 e={k:v for k,v in os.environ.items() if not k.startswith('SP_TEST_')};e.update(extra);return e
def read(path):
 raw=root/'read.bin';subprocess.run([str(helper),'--read-exr',str(path),str(raw)],check=True);b=raw.read_bytes();w,h=struct.unpack_from('<ii',b);return w,h,struct.unpack_from('<'+'f'*(w*h*4),b,8)
for linear in [False,True]:
 results=[]
 for proxy in [1,4]:
  target=root/f'images-{linear}-{proxy}'
  subprocess.run([str(app),str(root/'source.1001.png'),'--export-images',str(target),'--image-format','exr-float','--proxy',str(proxy),*(['--linear'] if linear else [])],env=env(SP_TEST_REFRAME='rotate,size',SP_TEST_FINISH='grain,vignette',SP_TEST_GRADE='1',**({'SP_TEST_DUAL':'window'} if proxy==4 else {})),startupinfo=startup,check=True,timeout=40)
  w,h,p=read(target/'frame.1001.exr');assert (w,h)==(16,12);assert all(0<=a<=1 for a in p[3::4]);results.append(p)
 assert results[0]==results[1],'reframe export must ignore playback proxy'
movies=[]
for proxy in [1,4]:
 out=root/f'movie-{proxy}.mov'
 subprocess.run([str(app),str(root/'source.1001.png'),'--export',str(out),'--codec','prores-4444','--alpha','--proxy',str(proxy)],env=env(SP_TEST_REFRAME='rotate,size',SP_TEST_FINISH='grain,vignette',**({'SP_TEST_DUAL':'window'} if proxy==4 else {})),startupinfo=startup,check=True,timeout=60)
 decoded=subprocess.run([str(ffmpeg),'-v','error','-i',str(out),'-f','rawvideo','-pix_fmt','rgba64le','-'],capture_output=True,check=True).stdout
 assert len(decoded)==16*12*8*2,'movie output dimensions';movies.append(decoded)
assert movies[0]==movies[1],'movie proxy parity'
print('PASS reframe: rotated/resized linear+display float exports, ProRes 4444, output dimensions, alpha and full-resolution proxy parity')
