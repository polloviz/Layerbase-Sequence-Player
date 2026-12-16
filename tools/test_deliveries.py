"""Delivery queue integration; usage: python tools/test_deliveries.py build/Release/SequencePlayer.exe build/Release/ImageWriterTests.exe third_party/ffmpeg/ffmpeg.exe

Builds a queue of three jobs from one shot, each added under a different look (grade / reframe / vignette), through the
SP_TEST_QUEUE_* hooks and saved in a project, then runs it with --run-deliveries and compares every output with a direct
single export made under the same look (EXR pixel-exact, H.264 and GIF as decoded pictures). Also checks that later edits
to the shot do not change a prepared job, that an explicit update does, that the user's state is restored (a project saved
before and after the run is the same), collisions, a failing job in the middle, cancellation, sharing of identical looks
and the project round trip.
"""
from pathlib import Path
import os, re, shutil, struct, subprocess, sys, tempfile

base = Path(__file__).resolve().parents[1] / 'build' / 'delivery-tests'
base.mkdir(parents=True, exist_ok=True)
root = Path(tempfile.mkdtemp(prefix='run-', dir=base))
app = root / 'SequencePlayer.exe'
helper = Path(sys.argv[2]).resolve()
ffmpeg = Path(sys.argv[3]).resolve()
shutil.copy2(sys.argv[1], app)
shutil.copy2(ffmpeg, root / 'ffmpeg.exe')
(root / 'portable.txt').touch()
(root / 'data').mkdir()
(root / 'data' / 'settings.ini').write_text('checkUpdates=0\nliveRefresh=0\n', encoding='utf-8')
source = root / 'shot'
source.mkdir()
subprocess.run([str(helper), '--fixture', str(source)], check=True)
first = source / 'hdr.1001.exr'
startup = subprocess.STARTUPINFO()
startup.dwFlags = subprocess.STARTF_USESHOWWINDOW
startup.wShowWindow = 0
out = root / 'out'


def run(args, expected=0, **env_extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith('SP_TEST_')}
    env.update({k: str(v) for k, v in env_extra.items()})
    result = subprocess.run([str(app), *map(str, args)], env=env, startupinfo=startup, timeout=180)
    assert result.returncode == expected, (args, env_extra, result.returncode, expected)


def exr(path):
    raw = root / 'inspect.bin'
    subprocess.run([str(helper), '--read-exr', str(path), str(raw)], check=True)
    data = raw.read_bytes()
    w, h = struct.unpack_from('<ii', data)
    return w, h, struct.unpack_from('<' + 'f' * (w * h * 4), data, 8)


def decode(path):
    """Raw RGB frames of a movie / GIF as decoded by FFmpeg."""
    raw = root / 'decoded.rgb'
    subprocess.run([str(ffmpeg), '-v', 'error', '-y', '-i', str(path), '-f', 'rawvideo', '-pix_fmt', 'rgb24', str(raw)], check=True)
    return raw.read_bytes()


def strip_queue(text):
    # Without the queue; and without the zoom, which follows the window while the viewer is set to fit it.
    text = text.split('\ndeliveryLooks:')[0].split('\ndeliveries:')[0]
    assert re.search(r'^\s*fit: true', text, re.M)
    return re.sub(r'^\s*zoom:.*$', '', text, flags=re.M)


def rmtree(path):
    if path.exists():
        shutil.rmtree(path)


def files(folder):
    # the description of an image export (resume) is not a frame
    return sorted(p.name for p in folder.iterdir() if not p.name.endswith('.sp-export.txt')) if folder.exists() else []


GRADE = dict(SP_TEST_GRADE='1')
REFRAME = dict(SP_TEST_REFRAME='rotate,size')
JOB_A = 'kind=movie;codec=h264;name=Master;dest=%s\\{shot}_{job}_{width}x{height}' % out
JOB_B = 'kind=images;format=exr-float;linear=1;name=EXR linear;dest=%s\\exr_{job};prefix={shot}' % out
JOB_C = 'kind=movie;codec=gif;name=Preview;dest=%s\\{job}_{codec}' % out

# --- build the queue: three runs, each adds one job under the look of that moment ---------------------------------------
p1, p2, p3 = root / 'one.lbsp', root / 'two.lbsp', root / 'three.lbsp'
run([first], SP_TEST_QUEUE_ADD=JOB_A, SP_TEST_QUEUE_SAVE=p1, **GRADE)
run([p1], SP_TEST_QUEUE_ADD=JOB_B, SP_TEST_QUEUE_SAVE=p2, **REFRAME)
run([p2], SP_TEST_QUEUE_ADD=JOB_C, SP_TEST_QUEUE_SAVE=p3, SP_TEST_FINISH='vignette')
text3 = p3.read_text(encoding='utf-8')
assert len(re.findall(r'^\s*- filters:', text3, re.M)) == 3 and '\ndeliveries:' in text3, 'three distinct looks expected'
assert str(root) not in text3.split('\ndeliveryLooks:')[1].split('\ndeliveries:')[0], 'paths in the looks must be relative'

# --- the same queue saved and loaded again is the same text ----------------------------------------------------------------
p3b = root / 'three-again.lbsp'
run([p3], SP_TEST_QUEUE_UPDATE='-1', SP_TEST_QUEUE_SAVE=p3b)
assert p3b.read_text(encoding='utf-8') == text3, 'queue changed by a save / load round trip'

# --- direct single exports under the same looks -----------------------------------------------------------------------------
ref = root / 'ref'
ref.mkdir()
run([first, '--export', ref / 'a.mp4', '--codec', 'h264'], **GRADE)
run([first, '--export-images', ref / 'b', '--image-format', 'exr-float', '--linear', '--image-prefix', 'hdr'], **GRADE, **REFRAME)
run([first, '--export', ref / 'c.gif', '--codec', 'gif'], **GRADE, **REFRAME, SP_TEST_FINISH='vignette')


def check_outputs(tag, b_reference=None, exact_video=True):
    a = out / 'hdr_Master_32x16.mp4'
    b = out / 'exr_EXR linear'
    c = out / 'Preview_gif.gif'
    assert a.exists() and c.exists() and b.is_dir(), tag + ': outputs missing: ' + ', '.join(files(out))
    assert files(b) == ['hdr.1001.exr', 'hdr.1003.exr', 'hdr.1004.exr'], tag + ': ' + str(files(b))
    ref_b = b_reference or (ref / 'b')
    for name in files(b):
        assert exr(b / name) == exr(ref_b / name), tag + ': EXR differs from the direct export ' + name
    assert decode(c) == decode(ref / 'c.gif'), tag + ': GIF differs from the direct export'
    video, direct = decode(a), decode(ref / 'a.mp4')
    assert len(video) == len(direct), tag + ': H.264 length'
    diff = sum(abs(x - y) for x, y in zip(video, direct)) / max(1, len(video))
    assert diff < 0.5, tag + ': H.264 differs from the direct export (%.3f)' % diff
    assert not [p for p in out.rglob('*') if p.suffix in ('.part', '.tmp') or p.name.endswith('.palette.png')], tag + ': work files left'


# --- run: outputs equal the direct exports, the user's state is back, no preferences touched ----------------------------------
before, after, report = root / 'before.lbsp', root / 'after.lbsp', root / 'report.txt'
settings_before = (root / 'data' / 'settings.ini').read_bytes()
run([p3, '--run-deliveries', '--deliveries-report', report], SP_TEST_QUEUE_SAVE_BEFORE=before, SP_TEST_QUEUE_SAVE_AFTER=after)
check_outputs('run')
summary = report.read_text(encoding='utf-8')
assert summary.count('\tdone\t') == 3 and '3 done\t0 failed' in summary, summary
assert strip_queue(before.read_text(encoding='utf-8')) == strip_queue(after.read_text(encoding='utf-8')), 'the user state was not restored'
assert (root / 'data' / 'settings.ini').read_bytes() == settings_before, 'preferences were rewritten'
first_run = {p.name: p.read_bytes() for p in out.rglob('*') if p.is_file()}

# --- a later change of the shot does not change a prepared job ----------------------------------------------------------------
p4 = root / 'four.lbsp'
run([p3], SP_TEST_QUEUE_SAVE=p4, SP_TEST_GRADE_ADVANCED='mixer,curves', SP_TEST_FINISH='grain')
rmtree(out)
run([p4, '--run-deliveries'])
check_outputs('edited shot')
second_run = {p.name: p.read_bytes() for p in out.rglob('*') if p.is_file()}
assert second_run['hdr.1001.exr'] == first_run['hdr.1001.exr'], 'EXR of a prepared job changed with the shot'

# --- an explicit update does: job 1 takes the current look (with the mixer) ---------------------------------------------------
p5 = root / 'five.lbsp'
run([p3], SP_TEST_QUEUE_UPDATE='1', SP_TEST_QUEUE_SAVE=p5, SP_TEST_GRADE_ADVANCED='mixer')
rmtree(out)
run([p5, '--run-deliveries'])
updated_ref = root / 'ref-updated'
run([first, '--export-images', updated_ref, '--image-format', 'exr-float', '--linear', '--image-prefix', 'hdr'], **GRADE, **REFRAME, SP_TEST_GRADE_ADVANCED='mixer')
b_out = out / 'exr_EXR linear'
for name in files(b_out):
    assert exr(b_out / name) == exr(updated_ref / name), 'updated job differs from a direct export under the new look'
assert exr(b_out / 'hdr.1001.exr') != exr(ref / 'b' / 'hdr.1001.exr'), 'the update changed nothing'
assert decode(out / 'Preview_gif.gif') == decode(ref / 'c.gif'), 'the other jobs must keep their look'

# --- collisions are refused; the jobs that do not collide still run ----------------------------------------------------------
rmtree(out)
out.mkdir()
twin = 'kind=movie;codec=h264;name=Twin;dest=%s\\twin|kind=movie;codec=h264;name=Twin copy;dest=%s\\twin' % (out, out)
fine = 'kind=movie;codec=h264;name=Fine;dest=%s\\fine' % out
exists_job = 'kind=movie;codec=h264;name=Taken;dest=%s\\taken' % out
over_source = 'kind=images;format=exr-half;name=Overwrite;dest=%s;prefix=hdr' % source
pc = root / 'collisions.lbsp'
run([first], SP_TEST_QUEUE_ADD='|'.join([twin, fine, exists_job, over_source]), SP_TEST_QUEUE_SAVE=pc)
(out / 'taken.mp4').write_bytes(b'keep me')
source_bytes = {p.name: p.read_bytes() for p in source.iterdir()}
run([pc, '--run-deliveries', '--deliveries-report', report], expected=1)
assert (out / 'fine.mp4').exists(), 'a job without collisions must run'
assert not (out / 'twin.mp4').exists(), 'jobs with the same output must not start'
assert (out / 'taken.mp4').read_bytes() == b'keep me', 'an existing file was replaced without asking'
assert source_bytes == {p.name: p.read_bytes() for p in source.iterdir()}, 'a source image was touched'
lines = report.read_text(encoding='utf-8').splitlines()
assert sum('\tfailed\t' in l for l in lines) == 4 and sum('\tdone\t' in l for l in lines) == 1, lines
# a job may be allowed to replace its file
replace_job = 'kind=movie;codec=h264;name=Taken;dest=%s\\taken;replace=1' % out
pr = root / 'replace.lbsp'
run([first], SP_TEST_QUEUE_ADD=replace_job, SP_TEST_QUEUE_SAVE=pr)
run([pr, '--run-deliveries'])
assert (out / 'taken.mp4').read_bytes() != b'keep me' and (out / 'taken.mp4').stat().st_size > 1000, 'replace was not honoured'

# --- a job that cannot run does not stop the others ---------------------------------------------------------------------------
rmtree(out)
broken = text3
matches = list(re.finditer(r"^(\s*)lut: *(''|\"\")?\s*$", broken, re.M))
assert len(matches) >= 4, len(matches)
m = matches[2]   # the look of job 1 (the first one is the project's own)
broken = broken[:m.start()] + m.group(1) + 'lut: missing_lut.cube' + broken[m.end():]
pb = root / 'broken.lbsp'
pb.write_text(broken, encoding='utf-8')
run([pb, '--run-deliveries', '--deliveries-report', report], expected=1)
assert (out / 'hdr_Master_32x16.mp4').exists() and (out / 'Preview_gif.gif').exists(), 'jobs after and before the failing one must run'
assert not (out / 'exr_EXR linear').exists(), 'the failing job wrote something'
lines = report.read_text(encoding='utf-8').splitlines()
assert any(l.startswith('EXR linear\tfailed\t') and 'missing_lut' in l for l in lines), lines
# ... unless asked to stop on the first error: the rest is skipped
rmtree(out)
run([pb, '--run-deliveries', '--stop-on-error', '--deliveries-report', report], expected=1)
assert (out / 'hdr_Master_32x16.mp4').exists() and not (out / 'Preview_gif.gif').exists(), 'stop on error did not stop'
assert any('\tskipped\t' in l for l in report.read_text(encoding='utf-8').splitlines())

# --- cancellation leaves no partial files ---------------------------------------------------------------------------------------
rmtree(out)
run([p3, '--run-deliveries', '--deliveries-report', report], expected=2, SP_TEST_QUEUE_CANCEL_JOB='0')
assert not (out / 'hdr_Master_32x16.mp4').exists(), 'a cancelled movie left a file'
assert not [p for p in out.rglob('*') if p.name.endswith(('.part', '.tmp', '.palette.png'))], 'work files left'
assert (out / 'Preview_gif.gif').exists() and (out / 'exr_EXR linear').is_dir(), 'cancelling one job must not cancel the others'
assert any(l.startswith('Master\tcancelled\t') for l in report.read_text(encoding='utf-8').splitlines())
rmtree(out)
pi = root / 'images.lbsp'
run([first], SP_TEST_QUEUE_ADD=JOB_B, SP_TEST_QUEUE_SAVE=pi)
run([pi, '--run-deliveries', '--deliveries-report', report], expected=2, SP_TEST_IMAGE_CANCEL_AFTER='1')
written = files(out / 'exr_EXR linear')
assert written == ['hdr.1001.exr'], written   # only finished frames; no temporary file
assert any('\tcancelled\t' in l for l in report.read_text(encoding='utf-8').splitlines())

# --- identical looks are stored once -----------------------------------------------------------------------------------------------
share = root / 'share.lbsp'
run([first], SP_TEST_QUEUE_ADD='|'.join([JOB_A, JOB_B, JOB_C]), SP_TEST_QUEUE_SAVE=share, **GRADE)
shared = share.read_text(encoding='utf-8')
assert len(re.findall(r'^\s*- filters:', shared, re.M)) == 1 and len(re.findall(r'^\s*- name:', shared, re.M)) == 3, 'looks of the same moment must be shared'

# --- nothing to run / not a project --------------------------------------------------------------------------------------------------
run([p1, '--run-deliveries', '--deliveries-report', report])   # job done in no earlier run: runs
run([first, '--run-deliveries'], expected=1)
print('PASS deliveries: looks per job, outputs equal to direct exports, edits and updates, state restored, collisions, failures, cancel, sharing, round trip')
