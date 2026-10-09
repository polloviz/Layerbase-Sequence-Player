"""Two-window lifecycle test using a portable app; works on a one-monitor test machine."""
from pathlib import Path
import os,shutil,subprocess,sys,tempfile,struct,zlib,ctypes
base=Path(__file__).resolve().parents[1]/'build'/'dual-tests';base.mkdir(exist_ok=True)
root=Path(tempfile.mkdtemp(prefix='run-',dir=base));app=root/'SequencePlayer.exe';shutil.copy2(sys.argv[1],app)
(root/'portable.txt').touch();(root/'data').mkdir()
def reset():(root/'data/settings.ini').write_text('checkUpdates=0\nliveRefresh=0\n')
def chunk(n,b):return struct.pack('>I',len(b))+n+b+struct.pack('>I',zlib.crc32(n+b))
raw=b''.join(b'\0'+b''.join(bytes((x*6,y*10,60,255)) for x in range(32)) for y in range(16))
png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',32,16,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(raw))+chunk(b'IEND',b'')
source=root/'source.1001.png';source.write_bytes(png)
startup=subprocess.STARTUPINFO();startup.dwFlags=subprocess.STARTF_USESHOWWINDOW;startup.wShowWindow=0
def run(target,empty=False,**extra):
 reset();env={k:v for k,v in os.environ.items() if not k.startswith('SP_TEST_') and k not in ('SP_DUMP','SP_LOG')}
 env.update(SP_TEST_GRADE='1',SP_TEST_REFRAME='rotate,size',SP_LOG='1',SP_DUMP='1',**extra)
 for name in ['SequencePlayer_video.ppm','SequencePlayer_dump.ppm']:
  (Path(os.environ['TEMP'])/name).unlink(missing_ok=True)
 subprocess.run([str(app)]+([] if empty else [str(source)]),env=env,startupinfo=startup,check=True,timeout=35)
 return target.read_text(encoding='utf-8') if target.exists() else ''
baseline=root/'baseline.lbsp';text=run(baseline,SP_TEST_PROJECT_SAVE=str(baseline))
physical=ctypes.windll.user32.GetSystemMetrics(80)>=2
for mode in ['window','cycle','window-deferred-cycle']+(['physical','physical-deferred'] if physical else []):
 output=root/(mode+'.lbsp');actual=run(output,SP_TEST_DUAL=mode,SP_TEST_DUAL_SAVE=str(output))
 assert actual.split('viewer:')[0]==text.split('viewer:')[0],'dual screen changed source/edit/filter state'
 dump=Path(os.environ['TEMP'])/'SequencePlayer_video.ppm';data=dump.read_bytes();parts=data.split(b'\n',3);assert parts[0]==b'P6'
 w,h=map(int,parts[1].split());pixels=parts[3];assert len(pixels)==w*h*3 and max(pixels)-min(pixels)>40,'video window did not render'
 shutil.copy2(dump,root/(mode+'.ppm'))
 controls=Path(os.environ['TEMP'])/'SequencePlayer_dump.ppm'
 if controls.exists():shutil.copy2(controls,root/(mode+'-controls.ppm'))
for mode in ['window','window-deferred-cycle']+(['physical-deferred'] if physical else []):
 output=root/('empty-'+mode+'.lbsp')
 assert run(output,empty=True,SP_TEST_DUAL=mode,SP_TEST_DUAL_SAVE=str(output))=='','empty viewer must not save a project'
 assert (Path(os.environ['TEMP'])/'SequencePlayer_video.ppm').exists(),'empty dual viewer did not render'
loaded=root/'loaded-after-dual.lbsp'
assert 'source.1001.png' in run(loaded,empty=True,SP_TEST_DUAL='window-deferred',SP_TEST_DUAL_OPEN=str(source),SP_TEST_DUAL_SAVE=str(loaded)),'opening media from empty dual viewer failed'
print('PASS empty viewer: startup/deferred activation, close/reopen and opening media after activation')
print('PASS dual window: shared video rendering, close-to-single fallback, reopen cycle, unchanged grade/reframe/project state; physical monitor placement '+('checked' if physical else 'skipped (one monitor)')+'; unplug requires manual validation')
