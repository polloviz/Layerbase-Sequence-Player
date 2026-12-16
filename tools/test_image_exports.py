"""App image-export integration; usage: python tools/test_image_exports.py build/Release/SequencePlayer.exe build/Release/ImageWriterTests.exe"""
from pathlib import Path
import os,re,shutil,struct,subprocess,sys,tempfile,zlib

base=Path(__file__).resolve().parents[1]/'build'/'image-export-tests';base.mkdir(parents=True,exist_ok=True)
root=Path(tempfile.mkdtemp(prefix='run-',dir=base));app=root/'SequencePlayer.exe';helper=Path(sys.argv[2]).resolve()
shutil.copy2(sys.argv[1],app);(root/'portable.txt').touch();(root/'data').mkdir()
(root/'data'/'settings.ini').write_text('checkUpdates=0\nliveRefresh=0\n',encoding='utf-8')
source=root/'sequenza_\u00e8';source.mkdir()
subprocess.run([str(helper),'--fixture',str(source)],check=True)
startup=subprocess.STARTUPINFO();startup.dwFlags=subprocess.STARTF_USESHOWWINDOW;startup.wShowWindow=0
def run(name,fmt='png16',args=(),expected=0,source_file=None,check_tmp=True,**env_extra):
    target=root/name
    env={k:v for k,v in os.environ.items() if not k.startswith('SP_TEST_')}
    env.update(env_extra)
    command=[str(app),str(source_file or source/'hdr.1001.exr'),'--export-images',str(target),'--image-format',fmt,*args]
    result=subprocess.run(command,env=env,startupinfo=startup,timeout=60)
    assert result.returncode==expected,(name,result.returncode,expected)
    assert not check_tmp or not list(target.glob('*.tmp')),'temporary output left behind'
    return target
def exr(path):
    raw=root/'inspect.bin';subprocess.run([str(helper),'--read-exr',str(path),str(raw)],check=True)
    data=raw.read_bytes();w,h=struct.unpack_from('<ii',data);return w,h,struct.unpack_from('<'+'f'*(w*h*4),data,8)
def png(path):
    data=path.read_bytes();at=8;compressed=bytearray();w=h=0
    while at<len(data):
        n=struct.unpack_from('>I',data,at)[0];tag=data[at+4:at+8];body=data[at+8:at+8+n]
        assert zlib.crc32(tag+body)==struct.unpack_from('>I',data,at+8+n)[0]
        if tag==b'IHDR':w,h,depth,color,*_=struct.unpack('>IIBBBBB',body);assert depth==16 and color==6
        if tag==b'IDAT':compressed+=body
        at+=12+n
    raw=zlib.decompress(compressed);stride=w*8;rows=bytearray()
    for y in range(h):
        row=bytearray(raw[y*(stride+1)+1:(y+1)*(stride+1)]);assert raw[y*(stride+1)]==1
        for x in range(8,stride):row[x]=(row[x]+row[x-8])&255
        rows+=row
    return w,h,struct.unpack('>'+'H'*(w*h*4),rows)

display=run('display');files=sorted(display.glob('*.png'));assert len(files)==3
w,h,rgba=png(files[0]);assert(w,h)==(32,16) and rgba[3]==32768
finished=run('finished',SP_TEST_FINISH='grain,vignette',SP_TEST_GRADE='1')
repeat=run('repeat',args=('--proxy','4'),SP_TEST_FINISH='grain,vignette',SP_TEST_GRADE='1',SP_TEST_BACKGROUND='3')
assert png(finished/'frame.1001.png')[2]!=rgba,'display filters ignored'
for file in finished.glob('*.png'):assert file.read_bytes()==(repeat/file.name).read_bytes(),'proxy/background affected export'
assert png(finished/'frame.1001.png')[2][3::4]==rgba[3::4],'filters changed alpha'
tiff=run('tiff','tiff16');assert len(list(tiff.glob('*.tif')))==3
fire=run('fire-preview',args=('--proxy','4'),SP_TEST_FINISH='defirefly,firepreview')
assert png(fire/'frame.1001.png')[2]==rgba,'Defirefly diagnostic preview leaked into export'
linear=run('linear','exr-float',('--linear',));w,h,linear_px=exr(linear/'frame.1001.exr')
assert(w,h)==(32,16) and linear_px[0]<-1 and linear_px[1]>7 and linear_px[3]==.5,'linear HDR/negative/alpha lost'
roundtrip=run('straight-roundtrip','exr-float',('--linear',),source_file=linear/'frame.1001.exr')
assert exr(roundtrip/'frame.1001.exr')[2]==linear_px,'straight EXR alpha was interpreted as premultiplied on reopen'
precise=run('precise','exr-float',('--linear','--proxy','4'),source_file=source/'float.1001.exr')
precise_px=exr(precise/'frame.1001.exr')[2]
assert abs(precise_px[1]-70000)<.01 and abs(precise_px[2]-.12345679)<1e-7,'FLOAT source was reduced to half'
gray=run('gray','exr-float',('--linear',),source_file=source/'gray.1001.exr')
gray_px=exr(gray/'frame.1001.exr')[2]
assert gray_px[:4]==(70000,70000,70000,.5),'FLOAT Y + HALF alpha lost luminance or precision'
layer=run('float-layer','exr-float',('--linear','--layer','precise'),source_file=source/'mixed.1001.exr')
stack=run('float-stack','exr-float',('--linear',),source_file=source/'mixed.1001.exr',SP_TEST_STACK='precise:normal,hidebase')
assert exr(layer/'frame.1001.exr')[2]==precise_px,'FLOAT AOV/overscan lost precision or alpha association'
assert exr(stack/'frame.1001.exr')[2]==precise_px,'mixed HALF/FLOAT stack decode lost precision or alpha association'
run('half-overflow','exr-half',('--linear',),source_file=source/'float.1001.exr',expected=1)
linear_finish=run('linear-finish','exr-float',('--linear','--proxy','4'),SP_TEST_FINISH='grain,vignette')
assert exr(linear_finish/'frame.1001.exr')[2]==linear_px,'display finishing leaked into linear export'
graded=run('linear-grade','exr-float',('--linear',),SP_TEST_GRADE='1')
assert exr(graded/'frame.1001.exr')[2]!=linear_px,'grade missing from linear export'
for module in ['whitebalance','selective','curves','mixer','wheels','whitebalance,selective,curves,mixer,wheels']:
    advanced=run('advanced-'+module,'exr-float',('--linear',),SP_TEST_GRADE_ADVANCED=module)
    again=run('advanced-proxy-'+module,'exr-float',('--linear','--proxy','4'),SP_TEST_GRADE_ADVANCED=module)
    advanced_px=exr(advanced/'frame.1001.exr')[2]
    assert advanced_px!=linear_px and advanced_px[3::4]==linear_px[3::4],module+' missing or changed alpha'
    assert advanced_px==exr(again/'frame.1001.exr')[2],module+' depends on proxy'
    display_advanced=run('advanced-display-'+module,SP_TEST_GRADE_ADVANCED=module)
    assert png(display_advanced/'frame.1001.png')[2]!=rgba,module+' missing from display export'
half=run('half','exr-half',('--linear','--range-in','1002','--range-out','1004','--start-number','42','--padding','5'))
assert sorted(p.name for p in half.glob('*.exr'))==['frame.00042.exr','frame.00043.exr'],'range/gap/numbering error'
premult=run('premult','exr-float',('--linear','--image-premultiplied'))
assert abs(exr(premult/'frame.1001.exr')[2][1]-linear_px[1]*.5)<.001,'premultiplication error'
opaque=run('opaque','exr-float',('--linear','--no-image-alpha'))
assert exr(opaque/'frame.1001.exr')[2][3]==1,'alpha channel was not omitted'
cancelled=run('cancelled',expected=2,SP_TEST_IMAGE_CANCEL_AFTER='1');assert len(list(cancelled.glob('*.png')))==1
existing=root/'existing';existing.mkdir();sentinel=existing/'frame.1004.png';sentinel.write_bytes(b'keep me')
run('existing',expected=1);assert sentinel.read_bytes()==b'keep me' and len(list(existing.iterdir()))==1,'preflight overwrite protection failed'
source_bytes={p.name:p.read_bytes() for p in source.iterdir()}
run(source.name,'exr-float',('--linear','--image-prefix','hdr'),expected=1)
assert source_bytes=={p.name:p.read_bytes() for p in source.iterdir()},'source images changed'
run('bad-domain','png16',('--linear',),expected=1)
# Output dithering (16-bit PNG here; the 8/10-bit paths are covered by FinishingTests and test_finishing_export.py).
grad=root/'gradient';subprocess.run([str(helper),'--gradient-fixture',str(grad)],check=True);grad1=grad/'grad.1001.exr'
truth_px=exr(run('grad-truth','exr-float',source_file=grad1)/'frame.1001.exr')[2]   # display values, never dithered
def block_error(path):
    w,h,px=png(path);total=0
    for b in range(w//32):
        got=sum(px[(y*w+x)*4+1] for y in range(h) for x in range(b*32,b*32+32))/(32*h)
        want=sum(truth_px[(y*w+x)*4+1]*65535 for y in range(h) for x in range(b*32,b*32+32))/(32*h)
        total+=abs(got-want)
    return total/(w//32)
plain=run('grad-plain',source_file=grad1);plain_error=block_error(plain/'frame.1001.png')
for method in ('tpdf','bayer'):
    dithered=run('grad-'+method,source_file=grad1,SP_TEST_DITHER=method)
    assert block_error(dithered/'frame.1001.png')<plain_error*.5,method+' dither did not bring block averages closer to the float value'
    again=run('grad-'+method+'-again',source_file=grad1,SP_TEST_DITHER=method)
    for name in ('frame.1001.png','frame.1002.png','frame.1003.png'):
        assert (dithered/name).read_bytes()==(again/name).read_bytes(),method+' dither is not reproducible'
    assert (dithered/'frame.1001.png').read_bytes()!=(plain/'frame.1001.png').read_bytes(),method+' dither changed nothing'
    assert png(dithered/'frame.1001.png')[2][3::4]==png(plain/'frame.1001.png')[2][3::4],method+' dither touched alpha'
    assert png(dithered/'frame.1001.png')[2]==png(dithered/'frame.1002.png')[2],method+' static dither changed between frames'
    moving=run('grad-'+method+'-moving',source_file=grad1,SP_TEST_DITHER=method+',animated')
    assert png(moving/'frame.1001.png')[2]!=png(moving/'frame.1002.png')[2],method+' animated dither did not change per frame'
    repeat_moving=run('grad-'+method+'-moving2',source_file=grad1,SP_TEST_DITHER=method+',animated')
    assert (moving/'frame.1002.png').read_bytes()==(repeat_moving/'frame.1002.png').read_bytes(),method+' animated dither is not reproducible'
    seeded=run('grad-'+method+'-seed',source_file=grad1,SP_TEST_DITHER=method+',seed=9')
    assert (seeded/'frame.1001.png').read_bytes()!=(dithered/'frame.1001.png').read_bytes(),'the seed changed nothing'
for fmt,extra in (('exr-float',()),('exr-half',()),('exr-float',('--linear',))):
    off=run('exr-off-'+fmt+str(len(extra)),fmt,extra,source_file=grad1);on=run('exr-on-'+fmt+str(len(extra)),fmt,extra,source_file=grad1,SP_TEST_DITHER='tpdf')
    assert (off/'frame.1001.exr').read_bytes()==(on/'frame.1001.exr').read_bytes(),'EXR output must be bit-identical with dither on'
tiff_off=run('grad-tiff-off','tiff16',source_file=grad1);tiff_on=run('grad-tiff-on','tiff16',source_file=grad1,SP_TEST_DITHER='tpdf')
assert (tiff_off/'frame.1001.tif').read_bytes()!=(tiff_on/'frame.1001.tif').read_bytes(),'TIFF 16-bit must be dithered'
no_alpha=run('grad-noalpha',args=('--no-image-alpha',),source_file=grad1,SP_TEST_DITHER='tpdf');assert(no_alpha/'frame.1001.png').stat().st_size>0

# Resume of an interrupted export: finished files are kept and skipped, nothing is overwritten.
def listing(folder):return {p.name:(p.read_bytes(),p.stat().st_mtime_ns) for p in folder.iterdir() if p.suffix=='.png'}
resume=run('resume',expected=2,SP_TEST_IMAGE_CANCEL_AFTER='1',check_tmp=False)
first=listing(resume);assert list(first)==['frame.1001.png'],first.keys();assert (resume/'frame.sp-export.txt').exists()
def png_signature_temp(name,age):
    path=resume/name;path.write_bytes(b'\x89PNG partial');old=path.stat().st_mtime-age;os.utime(path,(old,old));return path
stale=png_signature_temp('lbiA1B2.tmp',3600);fresh=png_signature_temp('lbi0001.tmp',0)
foreign=resume/'notes.tmp';foreign.write_bytes(b'mine');old=foreign.stat().st_mtime-3600;os.utime(foreign,(old,old))
run('resume',args=('--no-image-alpha','--image-resume'),expected=1,check_tmp=False)
assert listing(resume)==first,'a refused resume changed the folder'
run('resume',args=('--image-resume',),expected=1,check_tmp=False,SP_TEST_GRADE='1')
assert listing(resume)==first,'a resume with another grade changed the folder'
run('resume',expected=1,check_tmp=False);assert listing(resume)==first,'a plain export over existing frames must still be refused'
log=Path(tempfile.gettempdir())/'SequencePlayer.log'
run('resume',args=('--image-resume',),check_tmp=False,SP_LOG='1')
after=listing(resume);assert sorted(after)==['frame.1001.png','frame.1003.png','frame.1004.png'],after.keys()
assert after['frame.1001.png']==first['frame.1001.png'],'the frame written by the first run was touched'
assert not stale.exists() and fresh.exists() and foreign.exists(),'only old temporaries of ours may be removed'
if log.exists():
    text=log.read_text(errors='replace')
    if 'image export:' in text:assert re.search(r'\(2 (written|scritti), 1 (skipped|saltati)\)',text),'progress must count skipped files separately'
complete=listing(resume);run('resume',args=('--image-resume',),check_tmp=False);assert listing(resume)==complete,'resuming a complete export changed it'
nodescription=root/'resume-nodescription';nodescription.mkdir();shutil.copy2(resume/'frame.1001.png',nodescription/'frame.1001.png')
run('resume-nodescription',args=('--image-resume',),expected=1);assert [p.name for p in nodescription.iterdir()]==['frame.1001.png'],'resume without a description must be refused'
empty=root/'resume-empty';empty.mkdir();(empty/'frame.1001.png').write_bytes(b'')
run('resume-empty',args=('--image-resume',),expected=1);assert (empty/'frame.1001.png').read_bytes()==b''
dithered_first=run('resume-dither',args=(),expected=2,SP_TEST_IMAGE_CANCEL_AFTER='1',SP_TEST_DITHER='tpdf')
run('resume-dither',args=('--image-resume',),expected=1);assert [p.name for p in dithered_first.glob('*.png')]==['frame.1001.png'],'resume must refuse other dither settings'
run('resume-dither',args=('--image-resume',),SP_TEST_DITHER='tpdf');assert len(list(dithered_first.glob('*.png')))==3
# The look is part of the description: motion blur and the confirmed shot boundaries are refused on resume too.
def project(name,extra=''):
    path=root/name;env={k:v for k,v in os.environ.items() if not k.startswith('SP_TEST_')};env['SP_TEST_PROJECT_SAVE']=str(path)
    subprocess.run([str(app),str(source/'hdr.1001.exr')],env=env,startupinfo=startup,timeout=60,check=True)
    if extra:path.write_text(path.read_text(encoding='utf-8').rstrip('\n')+'\n'+extra,encoding='utf-8')
    return path
plain_project=project('look-plain.lbsp')
shots_project=project('look-shots.lbsp','shots:\n  algorithm: 1\n  sensitivity: 0.5\n  boundaries:\n    - {frame: 1003, kind: cut, origin: manual, state: confirmed, confidence: 1}\n')
look=run('resume-look',expected=2,source_file=plain_project,SP_TEST_IMAGE_CANCEL_AFTER='1',check_tmp=False)
look_first=listing(look);assert list(look_first)==['frame.1001.png'],look_first.keys()
run('resume-look',args=('--image-resume','--motion-blur'),expected=1,source_file=plain_project,check_tmp=False)
assert listing(look)==look_first,'a resume with motion blur toggled changed the folder'
run('resume-look',args=('--image-resume',),expected=1,source_file=shots_project,check_tmp=False)
assert listing(look)==look_first,'a resume with a confirmed shot boundary added changed the folder'
run('resume-look',args=('--image-resume',),source_file=plain_project,check_tmp=False)
assert sorted(listing(look))==['frame.1001.png','frame.1003.png','frame.1004.png'],'the same look must still resume'
print('PASS image exports: output dither, resume, PNG16/TIFF16/EXR half+float, full resolution, HDR/negative, alpha, grade, proxy, background/preview exclusion, range gaps/naming, cancellation, collisions, source protection')
