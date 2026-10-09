"""Project app integration: python tools/test_projects.py build/Release/SequencePlayer.exe"""
from pathlib import Path
import os, shutil, struct, subprocess, sys, zlib

root=Path(__file__).resolve().parents[1]/'build'/'project-tests'
root.mkdir(parents=True,exist_ok=True)
app=root/'SequencePlayer.exe';shutil.copy2(sys.argv[1],app)
(root/'portable.txt').touch();(root/'data').mkdir(exist_ok=True)
(root/'data'/'settings.ini').write_text('checkUpdates=0\nliveRefresh=0\n',encoding='utf-8')
def chunk(n,b):return struct.pack('>I',len(b))+n+b+struct.pack('>I',zlib.crc32(n+b))
png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',8,8,8,6,0,0,0))
png+=chunk(b'IDAT',zlib.compress((b'\0'+bytes([120,60,30,128])*8)*8))+chunk(b'IEND',b'')
for name in ['beauty.1001.png','beauty.1002.png','pass.1001.png','pass.1002.png']:(root/name).write_bytes(png)
startup=subprocess.STARTUPINFO();startup.dwFlags=subprocess.STARTF_USESHOWWINDOW;startup.wShowWindow=0
def run(source,target,expected=0,args=(),**extra):
    env={k:v for k,v in os.environ.items() if not k.startswith('SP_TEST_')}
    env.update(SP_TEST_PROJECT_SAVE=str(target),**extra)
    p=subprocess.run([str(app),str(source),*args],env=env,startupinfo=startup,timeout=30)
    assert p.returncode==expected,(source,p.returncode,expected)
first=root/'edit.lbsp';second=root/'again.lbsp'
run(root/'beauty.1001.png',first,SP_TEST_FINISH='sharpen,deband,vignette,grain,defirefly',SP_TEST_STACK=str(root/'pass.1001.png'),SP_TEST_GRADE='1',SP_TEST_GRADE_ADVANCED='detail,whitebalance,selective,curves,mixer,wheels',SP_TEST_REFRAME='rotate,size')
run(first,second)
text=first.read_text(encoding='utf-8');assert text==second.read_text(encoding='utf-8'),'state changed on reopen'
assert str(root) not in text,'media paths should be relative'
pick=root/'neutral.lbsp'
pick_env={k:v for k,v in os.environ.items() if not k.startswith('SP_TEST_')};pick_env['SP_TEST_PICK_SAVE']=str(pick)
picked=subprocess.run([str(app),str(root/'beauty.1001.png')],env=pick_env,startupinfo=startup,timeout=30)
assert picked.returncode==0 and 'grade.whiteBalanceEnabled: true' in pick.read_text(),'neutral picker failed'
pick_env['SP_TEST_PICK_SELECTIVE']='1';pick_env['SP_TEST_PICK_SAVE']=str(root/'selected-color.lbsp')
picked=subprocess.run([str(app),str(root/'beauty.1001.png')],env=pick_env,startupinfo=startup,timeout=30)
assert picked.returncode==0 and 'grade.selectiveEnabled: true' in (root/'selected-color.lbsp').read_text(),'color picker failed'
legacy=root/'legacy.lbsp'
legacy.write_text('\n'.join(line for line in text.splitlines() if not any(key in line for key in ['grade.curve','grade.mixer','grade.wheel']))+'\n',encoding='utf-8')
run(legacy,root/'legacy-result.lbsp')
legacy_text=(root/'legacy-result.lbsp').read_text(encoding='utf-8')
assert 'grade.curvesEnabled: false' in legacy_text and 'grade.mixerEnabled: false' in legacy_text and 'grade.wheelsEnabled: false' in legacy_text,'old projects must default new modules off'
run(first,root/'overrides.lbsp',args=('--fps','24','--proxy','4'))
override=(root/'overrides.lbsp').read_text(encoding='utf-8')
assert 'fps: 24' in override and 'proxy: 4' in override,'explicit CLI settings must override project'
moved=root/'relocated';moved.mkdir(exist_ok=True)
for f in root.glob('*.png'):shutil.copy2(f,moved/f.name)
shutil.copy2(first,moved/first.name)
run(moved/first.name,moved/'again.lbsp')
assert text==(moved/'again.lbsp').read_text(encoding='utf-8'),'relocation changed state'
for name,bad in [('version',text.replace('version: 1','version: 999')),('missing',text.replace('beauty.1001.png','absent.png')),('parameter',text.replace('finishing.grainSize: 1','finishing.grainSize: .nan')),('curve-order',text.replace('grade.curve0.point1.x: 0.25','grade.curve0.point1.x: 0')),('curve-split',text.replace('grade.curveSplit0: -5','grade.curveSplit0: 8'))]:
    source=root/(name+'.lbsp');source.write_text(bad,encoding='utf-8')
    target=root/(name+'-result.lbsp')
    if target.exists():target.unlink()
    run(source,target,1);assert not target.exists(),'invalid project was saved'
run(first,root/'beauty.1001.png',1)
assert (root/'beauty.1001.png').read_bytes()==png,'saving project overwrote source'
print('PASS: project/stack/filter roundtrip, relative paths, relocation, invalid version/parameter, missing dependency, source protection')
