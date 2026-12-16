"""Motion blur integration test on a portable copy of the app.
Usage: python tools/test_motion_blur.py build/Release/SequencePlayer.exe build/Release/ImageWriterTests.exe [baseline.exe]
A generated EXR sequence: a textured bright square moving (10, 3) px per frame over a still textured
background, with a motion vector layer. Linear EXR exports (--motion-blur, --export-images) check:
  aov        the vector layer is used: streak length and direction, energy kept
  estimate   motion estimated from the frames: same streak within a tolerance; first and last frame one-sided
  order      a frame gives the same pixels exported alone, in a range starting next to it and in the full range
  cache      a warm disk cache reuses the flows (log) when only the blur changes, with identical pixels
  boundary   confirmed shot boundaries around a frame (project) leave it without blur, logged
  gap        a frame isolated by gaps in the numbering is left without blur, logged
  off        without the filter nothing about motion runs; first frame time against the baseline exe
"""
import os, re, shutil, statistics, struct, subprocess, sys, tempfile, time
from pathlib import Path
import numpy as np

repo = Path(__file__).resolve().parents[1]
exe_src = Path(sys.argv[1]).resolve()
helper = Path(sys.argv[2]).resolve()
baseline = Path(sys.argv[3]).resolve() if len(sys.argv) > 3 else None
base = repo / 'build' / 'motion-blur-tests'
base.mkdir(parents=True, exist_ok=True)
work = Path(tempfile.mkdtemp(prefix='run-', dir=base))
W, H = 192, 108
SPEED = (10, 3)
SIZE = 16
FRAMES = list(range(1001, 1011))
startup = subprocess.STARTUPINFO()
startup.dwFlags = subprocess.STARTF_USESHOWWINDOW
startup.wShowWindow = 0

def check(cond, msg):
    print(('PASS ' if cond else 'FAIL ') + msg, flush=True)
    if not cond:
        check.failed = True
check.failed = False

# --- fixture -------------------------------------------------------------------------------------
def write_exr(path, channels):
    """Uncompressed FLOAT scanline EXR; `channels` maps names to HxW float arrays."""
    names = sorted(channels)
    def attr(name, typ, data):
        return name.encode() + b'\0' + typ.encode() + b'\0' + struct.pack('<i', len(data)) + data
    ch = b''.join(n.encode() + b'\0' + struct.pack('<iB3xii', 2, 0, 1, 1) for n in names) + b'\0'
    box = struct.pack('<iiii', 0, 0, W - 1, H - 1)
    header = b'\x76\x2f\x31\x01' + struct.pack('<i', 2) + attr('channels', 'chlist', ch) + attr('compression', 'compression', b'\0')
    header += attr('dataWindow', 'box2i', box) + attr('displayWindow', 'box2i', box) + attr('lineOrder', 'lineOrder', b'\0')
    header += attr('pixelAspectRatio', 'float', struct.pack('<f', 1)) + attr('screenWindowCenter', 'v2f', struct.pack('<ff', 0, 0))
    header += attr('screenWindowWidth', 'float', struct.pack('<f', 1)) + b'\0'
    size = W * 4 * len(names)
    blocks = [struct.pack('<ii', y, size) + b''.join(channels[n][y].astype('<f4').tobytes() for n in names) for y in range(H)]
    offsets, at = [], len(header) + 8 * H
    for b in blocks:
        offsets.append(at)
        at += len(b)
    tmp = path.with_suffix('.tmp')
    tmp.write_bytes(header + struct.pack('<%dQ' % H, *offsets) + b''.join(blocks))
    os.replace(tmp, path)

rng = np.random.default_rng(5)
def smooth_noise(scale, seed):
    r = np.random.default_rng(seed).random((H // scale + 3, W // scale + 3))
    ys, xs = np.arange(H) / scale, np.arange(W) / scale
    y0, x0 = ys.astype(int), xs.astype(int)
    fy, fx = (ys - y0)[:, None], (xs - x0)[None, :]
    a = r[y0][:, x0] * (1 - fx) + r[y0][:, x0 + 1] * fx
    b = r[y0 + 1][:, x0] * (1 - fx) + r[y0 + 1][:, x0 + 1] * fx
    return a * (1 - fy) + b * fy
BG = (0.05 + 0.15 * smooth_noise(5, 1) + 0.1 * smooth_noise(13, 2)).astype(np.float32)
TEX = (2.0 + 1.5 * smooth_noise(3, 3)).astype(np.float32)   # the square's own texture, moves with it

def origin(f):
    return 40 + SPEED[0] * (f - 1001), 30 + SPEED[1] * (f - 1001)

def frame_channels(f, vectors=True):
    ox, oy = origin(f)
    rgb = np.repeat(BG[None], 3, 0).copy()
    mx, my = np.zeros((H, W), np.float32), np.zeros((H, W), np.float32)
    sq = TEX[:SIZE, :SIZE]
    rgb[0, oy:oy + SIZE, ox:ox + SIZE] = sq
    rgb[1, oy:oy + SIZE, ox:ox + SIZE] = sq * 0.8
    rgb[2, oy:oy + SIZE, ox:ox + SIZE] = sq * 0.6
    mx[oy:oy + SIZE, ox:ox + SIZE] = SPEED[0]
    my[oy:oy + SIZE, ox:ox + SIZE] = SPEED[1]
    c = {'R': rgb[0], 'G': rgb[1], 'B': rgb[2], 'A': np.ones((H, W), np.float32)}
    if vectors:
        c.update({'motion.R': mx, 'motion.G': my})
    return c

def make_sequence(d, frames, vectors=True):
    d.mkdir(parents=True, exist_ok=True)
    old = time.time() - 120   # finished renders: results of files written seconds ago are not stored
    for f in frames:
        p = d / ('shot.%04d.exr' % f)
        write_exr(p, frame_channels(f, vectors))
        os.utime(p, (old, old))
    return d / ('shot.%04d.exr' % frames[0])

seq = make_sequence(work / 'seq', FRAMES)
gap_frames = [1001, 1002, 1003, 1004, 1006, 1008, 1009, 1010]
gap_seq = make_sequence(work / 'gap', gap_frames, vectors=False)

# --- app runs ------------------------------------------------------------------------------------
def portable(name, exe=exe_src, extra=''):
    d = work / name
    d.mkdir()
    shutil.copy2(exe, d / 'SequencePlayer.exe')
    (d / 'portable.txt').touch()
    (d / 'data').mkdir()
    (d / 'data' / 'settings.ini').write_text('checkUpdates=0\nliveRefresh=0\ndiskCache=0\nmotionBlurShutter=360\n' + extra, encoding='utf-8')
    return d / 'SequencePlayer.exe'

def run(app, source, name, env=None, args=(), blur=True, rng_in=None, rng_out=None, timeout=300):
    out = work / ('out-' + name)
    logs = work / ('log-' + name)
    logs.mkdir()
    e = {k: v for k, v in os.environ.items() if not k.startswith('SP_')}
    e.update(SP_LOG='1', TEMP=str(logs), TMP=str(logs), SP_TEST_DISK_CACHE_DRAIN='1')
    e.update(env or {})
    a = [str(app), str(source), '--export-images', str(out), '--image-format', 'exr-float', '--linear'] + list(args)
    if blur:
        a.append('--motion-blur')
    if rng_in:
        a += ['--range-in', str(rng_in), '--range-out', str(rng_out)]
    t = time.time()
    r = subprocess.run(a, env=e, startupinfo=startup, timeout=timeout)
    secs = time.time() - t
    log = (logs / 'SequencePlayer.log').read_text(encoding='utf-8', errors='replace') if (logs / 'SequencePlayer.log').exists() else ''
    if r.returncode != 0:
        print('  run %s: exit code %d' % (name, r.returncode))
    return out, log, secs

def frames_of(folder):
    out = {}
    for p in sorted(folder.glob('*.exr')):
        m = re.search(r'(\d+)\.exr$', p.name)
        raw = work / 'inspect.bin'
        subprocess.run([str(helper), '--read-exr', str(p), str(raw)], check=True)
        b = raw.read_bytes()
        w, h = struct.unpack('<ii', b[:8])
        out[int(m.group(1))] = np.frombuffer(b[8:], '<f4').reshape(h, w, 4).copy()
    return out

def background_rgb():
    return np.stack([BG, BG, BG], -1)

def streak(img, f):
    """Excess over the still background around the square of frame f: extent along x on the centre
    row, principal direction (degrees) and the total excess energy of the red channel."""
    ox, oy = origin(f)
    ex = img[:, :, 0] - BG
    y0, y1, x0, x1 = max(0, oy - 12), min(H, oy + SIZE + 12), max(0, ox - 20), min(W, ox + SIZE + 20)
    win = np.clip(ex[y0:y1, x0:x1], 0, None)
    row = ex[oy + SIZE // 2, :]
    cols = np.where(row > 0.03)[0]
    width = (cols.max() - cols.min() + 1) if len(cols) else 0
    ys, xs = np.mgrid[y0:y1, x0:x1]
    m = win.sum()
    cx, cy = (win * xs).sum() / m, (win * ys).sum() / m
    cxx, cyy, cxy = (win * (xs - cx) ** 2).sum() / m, (win * (ys - cy) ** 2).sum() / m, (win * (xs - cx) * (ys - cy)).sum() / m
    angle = 0.5 * np.degrees(np.arctan2(2 * cxy, cxx - cyy))
    return width, angle, m

def to_png(img, path):
    """Quick sRGB preview (8-bit PNG) to look at."""
    import zlib
    v = np.clip(img[:, :, :3], 0, None)
    v = np.where(v <= 0.0031308, v * 12.92, 1.055 * np.power(v, 1 / 2.4) - 0.055)
    v = (np.clip(v / 1.0, 0, 1) * 255 + 0.5).astype(np.uint8)
    h, w = v.shape[:2]
    raw = b''.join(b'\0' + v[y].tobytes() for y in range(h))
    def chunk(n, b):
        return struct.pack('>I', len(b)) + n + b + struct.pack('>I', zlib.crc32(n + b))
    path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))

expected_width = SIZE + SPEED[0]          # 360 degrees, centered: half a frame of motion each way
expected_angle = np.degrees(np.arctan2(SPEED[1], SPEED[0]))
app = portable('app')

# plain reference (no blur)
plain_dir, log, _ = run(app, seq, 'plain', blur=False)
plain = frames_of(plain_dir)
check(len(plain) == len(FRAMES) and 'motion' not in log, 'export without the filter: %d frames, nothing about motion in the log' % len(plain))
_, _, plain_energy = streak(plain[1005], 1005)

# aov
aov_dir, log, secs = run(app, seq, 'aov')
aov = frames_of(aov_dir)
w, a, e = streak(aov[1005], 1005)
check(len(aov) == len(FRAMES) and abs(w - expected_width) <= 2, 'vectors: streak %d px wide on the centre row (expected %d)' % (w, expected_width))
check(abs(a - expected_angle) <= 4, 'vectors: streak direction %.1f deg (expected %.1f)' % (a, expected_angle))
check(abs(e - plain_energy) <= 0.03 * plain_energy, 'vectors: energy over the background kept (%.1f vs %.1f)' % (e, plain_energy))
check('flow estimated' not in log and 'left without blur' not in log, 'vectors: no estimation, every frame blurred')
to_png(plain[1005], work / 'plain-1005.png')
to_png(aov[1005], work / 'aov-1005.png')

# estimate
est_env = {'SP_TEST_MOTION': 'estimate'}
est_dir, log, secs = run(app, seq, 'estimate', env=est_env)
est = frames_of(est_dir)
w, a, e = streak(est[1005], 1005)
check(abs(w - expected_width) <= 3, 'estimated: streak %d px wide (expected %d)' % (w, expected_width))
check(abs(a - expected_angle) <= 6, 'estimated: streak direction %.1f deg (expected %.1f)' % (a, expected_angle))
check(abs(e - plain_energy) <= 0.05 * plain_energy, 'estimated: energy over the background kept (%.1f vs %.1f)' % (e, plain_energy))
check(log.count('flow estimated') >= 2 * (len(FRAMES) - 1) and 'left without blur' not in log, 'estimated: %d flows estimated, no frame left without blur' % log.count('flow estimated'))
for f in (1001, 1010):
    wf, af, _ = streak(est[f], f)
    check(abs(wf - expected_width) <= 3 and not np.array_equal(est[f], plain[f]), 'estimated: frame %d (one neighbour) blurred one-sided, %d px wide' % (f, wf))
to_png(est[1005], work / 'estimated-1005.png')
print('  exported %d frames with estimation in %.1f s (whole run)' % (len(FRAMES), secs))

# order: alone, in a range starting next to it, full range
alone_dir, _, _ = run(app, seq, 'alone', env=est_env, rng_in=1005, rng_out=1005)
alone = frames_of(alone_dir)
part_dir, _, _ = run(app, seq, 'part', env=est_env, rng_in=1004, rng_out=1007)
part = frames_of(part_dir)
check(set(alone) == {1005} and np.array_equal(alone[1005], est[1005]), 'frame 1005 exported alone is identical to the full export')
check(all(np.array_equal(part[f], est[f]) for f in part) and len(part) == 4, 'frames 1004-1007 exported as a range are identical to the full export')

# cache: cold, warm (same settings: frames from the cache), warm with another shutter (flows from the cache).
# While exporting the disk cache keeps at most two writes waiting and drops the rest, so one export
# does not store everything: repeated exports fill it in, and each one must reuse what is stored.
cache_dir = work / 'cache'
capp = portable('cached', extra='diskCache=1\ndiskCacheGB=1\ndiskCacheDir=%s\n' % cache_dir)
cold_dir, log_cold, t_cold = run(capp, seq, 'cold', env=est_env)
runs, same, estimated = [], True, [log_cold.count('flow estimated')]
for i in range(8):
    d, lg, _ = run(capp, seq, 'warm%d' % i, env=est_env)
    fr = frames_of(d)
    same = same and all(np.array_equal(fr[f], est[f]) for f in FRAMES)
    estimated.append(lg.count('flow estimated'))
    runs.append(lg)
    if ' hits, 0 misses' in lg and 'disk cache: hit' in lg and 'flow estimated' not in lg:
        break
cold = frames_of(cold_dir)
check(same and all(np.array_equal(cold[f], est[f]) for f in FRAMES), 'cold and warm disk cache runs give the same pixels as without the cache')
# The writes of one export are bounded (a few wait, the rest are dropped), so how many flows the cold run stored depends
# on timing: the first warm run may find none. What must hold is that stored flows are reused by the later runs.
check(len(estimated) > 1 and min(estimated[1:]) < estimated[0] and any('flow read from the disk cache' in r for r in runs),
      'warm runs reuse stored flows (flows estimated per run: %s)' % estimated)
log_warm = runs[-1]
check(' hits, 0 misses' in log_warm and 'disk cache: hit' in log_warm and 'flow estimated' not in log_warm,
      'after %d exports every blurred frame is read from the cache, nothing estimated (flows estimated per run: %s)' % (len(runs) + 1, estimated))
(capp.parent / 'data' / 'settings.ini').write_text((capp.parent / 'data' / 'settings.ini').read_text().replace('motionBlurShutter=360', 'motionBlurShutter=270'))
s270_dir, log_270, _ = run(capp, seq, 'warm-270', env=est_env)
napp = portable('nocache-270', extra='motionBlurShutter=270\n')
n270_dir, _, _ = run(napp, seq, 'nocache-270', env=est_env)
s270, n270 = frames_of(s270_dir), frames_of(n270_dir)
check(log_270.count('flow read from the disk cache') > log_270.count('flow estimated'),
      'another shutter angle: %d flows read from the disk cache, %d estimated' % (log_270.count('flow read from the disk cache'), log_270.count('flow estimated')))
check(all(np.array_equal(s270[f], n270[f]) for f in FRAMES) and not np.array_equal(s270[1005], est[1005]),
      'flows from the disk cache give the same pixels as flows just estimated')

# boundary: confirmed boundaries at 1005 and 1006 leave frame 1005 alone in its shot
proj = work / 'base.lbsp'
pe = {k: v for k, v in os.environ.items() if not k.startswith('SP_')}
pe.update(SP_LOG='1', SP_TEST_PROJECT_SAVE=str(proj), SP_TEST_MOTION='estimate')
subprocess.run([str(app), str(seq)], env=pe, startupinfo=startup, timeout=120)
text = proj.read_text(encoding='utf-8') if proj.exists() else ''
text += ('shots:\n  algorithm: 1\n  sensitivity: 0.5\n  first: 0\n  last: 0\n  boundaries:\n'
         '    - {frame: 1005, kind: cut, origin: manual, state: confirmed, confidence: 1}\n'
         '    - {frame: 1006, kind: cut, origin: manual, state: confirmed, confidence: 1}\n')
cut = work / 'cuts.lbsp'
cut.write_text(text, encoding='utf-8')
cut_dir, log, _ = run(app, cut, 'boundary')
cutf = frames_of(cut_dir)
check(1005 in cutf and np.array_equal(cutf[1005], plain[1005]), 'frame 1005 between two confirmed boundaries is left without blur')
check('frame 1005 left without blur: previous shot boundary, next shot boundary' in log, 'the frame left without blur is logged with the reason')
check(not np.array_equal(cutf[1004], plain[1004]) and not np.array_equal(cutf[1006], plain[1006]), 'frames next to the boundaries keep a one-sided blur')
check(not np.array_equal(cutf[1004], est[1004]), 'frame 1004 does not use the frame across the boundary')

# queue: two movie jobs whose looks differ only in the confirmed boundaries; each is rendered with its own
# (a movie job does not rebuild the decode plan when it starts, so the boundaries must have been published at the switch)
ffmpeg = exe_src.parent / 'ffmpeg.exe'
shutil.copy2(ffmpeg, app.parent / 'ffmpeg.exe')
qout = work / 'queue-out'
def app_run(src, args, env_extra, logs=None):
    qe = {k: v for k, v in os.environ.items() if not k.startswith('SP_')}
    qe.update(SP_LOG='1', SP_TEST_MOTION='estimate')
    if logs:
        qe.update(TEMP=str(logs), TMP=str(logs))
    qe.update(env_extra)
    return subprocess.run([str(app), str(src), *args], env=qe, startupinfo=startup, timeout=300).returncode
def queue_add(src, name, job_spec):
    p = work / name
    app_run(src, [], dict(SP_TEST_QUEUE_ADD=job_spec, SP_TEST_QUEUE_SAVE=str(p)))
    return p
def decode_rgba(path):
    return subprocess.run([str(ffmpeg), '-v', 'error', '-i', str(path), '-f', 'rawvideo', '-pix_fmt', 'rgba', '-'], capture_output=True, check=True).stdout
job_fmt = 'kind=movie;codec=apng;name=%s;dest=' + str(qout) + '\\%s'
blurred = work / 'blurred.lbsp'   # --motion-blur does not apply to a queue: the look of the project has the filter on
assert '  motionBlur: false' in proj.read_text(encoding='utf-8')
blurred.write_text(proj.read_text(encoding='utf-8').replace('  motionBlur: false', '  motionBlur: true', 1), encoding='utf-8')
q1 = queue_add(blurred, 'q1.lbsp', job_fmt % ('Plain', 'plain'))
q1cut = work / 'q1cut.lbsp'
q1cut.write_text(q1.read_text(encoding='utf-8').rstrip('\n') + '\n' + text[text.index('shots:'):], encoding='utf-8')
q2 = queue_add(q1cut, 'q2.lbsp', job_fmt % ('Cut', 'cut'))
qlogs = work / 'log-queue'
qlogs.mkdir()
code = app_run(q2, ['--run-deliveries'], {}, qlogs)
direct = work / 'queue-direct'
direct.mkdir()
app_run(blurred, ['--export', str(direct / 'plain.png'), '--codec', 'apng'], {})
app_run(q1cut, ['--export', str(direct / 'cut.png'), '--codec', 'apng'], {})
qplain, qcut = decode_rgba(qout / 'plain.png'), decode_rgba(qout / 'cut.png')
dplain, dcut = decode_rgba(direct / 'plain.png'), decode_rgba(direct / 'cut.png')
check(code == 0 and qplain and qcut and qplain != qcut and dplain != dcut, 'queue: both jobs ran (exit code %d) and the boundaries change the result' % code)
check(qplain == dplain, 'queue: the job without boundaries equals a direct export without them')
check(qcut == dcut, 'queue: the job with confirmed boundaries equals a direct export with them')

# gap: 1006 has no neighbours in the numbering
gap_dir, log, _ = run(app, gap_seq, 'gap', env=est_env)
gplain_dir, _, _ = run(app, gap_seq, 'gap-plain', blur=False)
gap, gplain = frames_of(gap_dir), frames_of(gplain_dir)
check(np.array_equal(gap[1006], gplain[1006]) and 'frame 1006 left without blur: previous gap in the numbering, next gap in the numbering' in log,
      'a frame isolated by gaps in the numbering is left without blur and logged')
check(not np.array_equal(gap[1004], gplain[1004]) and not np.array_equal(gap[1008], gplain[1008]), 'frames next to a gap keep a one-sided blur')

# off: first frame time, filter off, against the baseline; and with the filter on from a project
def open_times(exe_path, source, label, runs=7, env=None, marker='first frame presented'):
    a = portable('time-' + label, exe=exe_path)
    xs = []
    for i in range(runs):
        logs = work / ('tlog-%s-%d' % (label, i))
        logs.mkdir()
        e = {k: v for k, v in os.environ.items() if not k.startswith('SP_')}
        e.update(SP_LOG='1', TEMP=str(logs), TMP=str(logs), SP_TEST_PROJECT_SAVE=str(work / ('t-%s.lbsp' % label)))
        e.update(env or {})
        subprocess.run([str(a), str(source)], env=e, startupinfo=startup, timeout=120)
        t = (logs / 'SequencePlayer.log').read_text(encoding='utf-8', errors='replace')
        m = re.search(r'\[\s*([\d.]+)\] ' + marker, t)
        if m:
            xs.append(float(m.group(1)))
        if i == 0 and label == 'new':
            check('motion' not in t, 'opening a sequence with the filter off logs nothing about motion')
    return xs
rows = []
if baseline:
    rows.append(('baseline exe', open_times(baseline, seq, 'base')))
rows.append(('new exe, filter off', open_times(exe_src, seq, 'new')))
for label, xs in rows:
    if xs:
        print('  first frame presented, %-22s median %.1f ms (runs: %s)' % (label, statistics.median(xs), ', '.join('%.0f' % x for x in xs)))
if baseline and all(r[1] for r in rows):
    check(statistics.median(rows[1][1]) <= statistics.median(rows[0][1]) * 1.15 + 15, 'the filter off costs nothing measurable at open')

print('previews:', work)
if check.failed:
    print('kept', work)
sys.exit(1 if check.failed else 0)
