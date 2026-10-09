"""App image-export integration; usage: python tools/test_image_exports.py build/Release/SequencePlayer.exe build/Release/ImageWriterTests.exe"""
from pathlib import Path
import os,shutil,struct,subprocess,sys,tempfile,zlib

base=Path(__file__).resolve().parents[1]/'build'/'image-export-tests';base.mkdir(parents=True,exist_ok=True)
root=Path(tempfile.mkdtemp(prefix='run-',dir=base));app=root/'SequencePlayer.exe';helper=Path(sys.argv[2]).resolve()
shutil.copy2(sys.argv[1],app);(root/'portable.txt').touch();(root/'data').mkdir()
(root/'data'/'settings.ini').write_text('checkUpdates=0\nliveRefresh=0\n',encoding='utf-8')
source=root/'sequenza_\u00e8';source.mkdir()
subprocess.run([str(helper),'--fixture',str(source)],check=True)
startup=subprocess.STARTUPINFO();startup.dwFlags=subprocess.STARTF_USESHOWWINDOW;startup.wShowWindow=0
def run(name,fmt='png16',args=(),expected=0,source_file=None,**env_extra):
    target=root/name
    env={k:v for k,v in os.environ.items() if not k.startswith('SP_TEST_')}
    env.update(env_extra)
    command=[str(app),str(source_file or source/'hdr.1001.exr'),'--export-images',str(target),'--image-format',fmt,*args]
    result=subprocess.run(command,env=env,startupinfo=startup,timeout=60)
    assert result.returncode==expected,(name,result.returncode,expected)
    assert not list(target.glob('*.tmp')),'temporary output left behind'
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
print('PASS image exports: PNG16/TIFF16/EXR half+float, full resolution, HDR/negative, alpha, grade, proxy, background/preview exclusion, range gaps/naming, cancellation, collisions, source protection')
