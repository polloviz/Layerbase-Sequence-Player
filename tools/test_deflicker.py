"""Deflicker integration test on a portable copy of the app.
Usage: python tools/test_deflicker.py <SequencePlayer.exe> <ImageWriterTests.exe> [baseline.exe]
A constant picture with a known random exposure flicker per frame (EXR). Checks, through the SP_TEST_FLICKER hook,
the SP_LOG file, saved .lbsp projects and --export-images:
  analyse    the measurement runs on command, after the first frame, and the project holds the table
  correct    linear EXR and display PNG exports: the per-frame mean varies far less, the mean level is kept
  order      a frame exported alone, in a short range, after seeking elsewhere or in the whole sequence is the same pixels
  reopen     the project restores the table and the filter state; nothing is analysed
  stale      a frame rewritten after the analysis gets no correction (said in the log), the others are unchanged
  off        without the filter nothing is logged, saved or measured
  timing     time to "first frame presented" without the filter, with a project that has it on, and the baseline exe
"""
import importlib.util, math, os, random, re, shutil, statistics, struct, subprocess, sys, tempfile, zlib
from pathlib import Path

repo = Path(__file__).resolve().parents[1]
exe_src = Path(sys.argv[1]).resolve()
helper = Path(sys.argv[2]).resolve()
baseline = Path(sys.argv[3]).resolve() if len(sys.argv) > 3 else None
base = repo / 'build' / 'deflicker-tests'
base.mkdir(parents=True, exist_ok=True)
work = Path(tempfile.mkdtemp(prefix='run-', dir=base))
log = Path(os.environ['TEMP']) / 'SequencePlayer.log'
spec = importlib.util.spec_from_file_location('make_test_sequence', repo / 'tools' / 'make_test_sequence.py')
maker = importlib.util.module_from_spec(spec)
spec.loader.exec_module(maker)

W, H, N = 48, 27, 30
rnd = random.Random(11)
flicker = [0.3 * sum(rnd.random() for _ in range(12)) - 1.8 for _ in range(N)]   # stops, about normal, sigma 0.3

def make_sequence(d):
    d.mkdir(parents=True, exist_ok=True)
    for i in range(N):
        g = 2.0 ** flicker[i]
        def pixel(x, y, g=g):
            u, v = x / (W - 1), y / (H - 1)
            return (0.06 + 0.5 * u) * g, (0.05 + 0.4 * v) * g, (0.04 + 0.15 * (u + v)) * g, 1.0
        maker.write_exr(str(d / ('fl.%04d.exr' % (1001 + i))), W, H, pixel)
    return d / 'fl.1001.exr'

def portable(exe, name):
    d = work / name
    d.mkdir()
    shutil.copy2(exe, d / 'SequencePlayer.exe')
    ff = exe.parent / 'ffmpeg.exe'
    if ff.exists():
        shutil.copy2(ff, d / 'ffmpeg.exe')
    (d / 'portable.txt').touch()
    (d / 'data').mkdir()
    (d / 'data' / 'settings.ini').write_text('checkUpdates=0\nliveRefresh=0\n')
    return d / 'SequencePlayer.exe'

startup = subprocess.STARTUPINFO()
startup.dwFlags = subprocess.STARTF_USESHOWWINDOW
startup.wShowWindow = 0

def run(app, source, args=(), extra=None, timeout=120):
    env = {k: v for k, v in os.environ.items() if not k.startswith('SP_TEST_') and k not in ('SP_DUMP', 'SP_LOG')}
    env['SP_LOG'] = '1'
    env.update(extra or {})
    log.unlink(missing_ok=True)
    r = subprocess.run([str(app), str(source), *args], env=env, timeout=timeout, startupinfo=startup)
    return r.returncode, log.read_text(encoding='utf-8', errors='replace') if log.exists() else ''

def export(app, source, name, fmt='exr-float', args=(), extra=None):
    target = work / name
    code, text = run(app, source, ['--export-images', str(target), '--image-format', fmt, *args], extra)
    return code, text, target

def exr(path):
    raw = work / 'inspect.bin'
    subprocess.run([str(helper), '--read-exr', str(path), str(raw)], check=True)
    data = raw.read_bytes()
    w, h = struct.unpack_from('<ii', data)
    return struct.unpack_from('<' + 'f' * (w * h * 4), data, 8)

def png_mean(path):
    data = path.read_bytes()
    at, comp, w, h = 8, bytearray(), 0, 0
    while at < len(data):
        n = struct.unpack_from('>I', data, at)[0]
        tag = data[at + 4:at + 8]
        body = data[at + 8:at + 8 + n]
        if tag == b'IHDR':
            w, h, depth, color = struct.unpack('>IIBB', body[:10])
            assert depth == 16 and color == 6
        if tag == b'IDAT':
            comp += body
        at += 12 + n
    raw = zlib.decompress(comp)
    stride = w * 8
    rows = bytearray()
    prev = bytearray(stride)
    for y in range(h):
        f = raw[y * (stride + 1)]
        row = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for x in range(stride):
            a = row[x - 8] if x >= 8 else 0
            b = prev[x]
            c = prev[x - 8] if x >= 8 else 0
            if f == 1: row[x] = (row[x] + a) & 255
            elif f == 2: row[x] = (row[x] + b) & 255
            elif f == 3: row[x] = (row[x] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                row[x] = (row[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows += row
        prev = row
    vals = struct.unpack('>' + 'H' * (w * h * 4), rows)
    return sum(vals[1::4]) / (w * h) / 65535.0

def mean_green(path):
    px = exr(path)
    return sum(px[1::4]) / (len(px) // 4)

def spread(means):
    return statistics.pstdev([math.log2(m) for m in means])

def check(cond, msg):
    print(('PASS ' if cond else 'FAIL ') + msg)
    if not cond:
        check.failed = True
check.failed = False

def section(path):
    t = path.read_text(encoding='utf-8')
    return t[t.index('deflicker:'):] if 'deflicker:' in t else ''

def first_frame_ms(text):
    m = re.search(r'\[\s*([\d.]+)\] first frame presented', text)
    return float(m.group(1)) if m else None

app = portable(exe_src, 'app')
first_file = make_sequence(work / 'seq')

# analyse
saved = work / 'analysed.lbsp'
code, text = run(app, first_file, extra={'SP_TEST_FLICKER': 'analyse,window=15,save=' + str(saved)})
check(code == 0 and saved.exists(), 'the analysis runs and the project is saved (exit code %d)' % code)
check('deflicker: analysis started' in text and 'deflicker: analysis done: 30 frames' in text, 'the analysis started on command and finished')
check('first frame presented' in text and text.index('first frame presented') < text.index('deflicker: analysis started'), 'the analysis starts after the first frame is presented')
m = re.search(r'deflicker integration: (\d+) measured, (\d+) corrected of (\d+), (\d+) not measurable', text)
check(bool(m) and m.groups() == ('30', '30', '30', '0'), 'every frame was measured and is corrected: ' + (m.group(0) if m else 'no result line'))
sec = section(saved)
check('count: 30' in sec and 'frames: 1001-1030' in sec and 'data:' in sec, 'the project holds the measurements in a compact section')
check(len(sec) < 2500, 'the section is small (%d bytes for 30 frames)' % len(sec))

# correct: linear EXR and display PNG16, from the project and from the plain sequence
code, text, raw_dir = export(app, first_file, 'raw-linear', args=('--linear',))
code2, text2, fixed_dir = export(app, saved, 'fixed-linear', args=('--linear',))
check(code == 0 and code2 == 0, 'both linear exports succeed')
names = ['frame.%04d.exr' % (1001 + i) for i in range(N)]
raw_means = [mean_green(raw_dir / n) for n in names]
fixed_means = [mean_green(fixed_dir / n) for n in names]
check(abs(spread(raw_means) - statistics.pstdev([f for f in flicker])) < 0.08, 'the source flicker is what was generated (%.3f stops)' % spread(raw_means))
check(spread(fixed_means) < spread(raw_means) * 0.35, 'linear EXR: the per-frame mean varies far less (%.3f -> %.3f stops)' % (spread(raw_means), spread(fixed_means)))
level = statistics.mean(fixed_means) / statistics.mean(raw_means)
check(abs(level - 1) < 0.04, 'linear EXR: the mean level is preserved (%.3f)' % level)
check('deflicker: ' not in text.replace('deflicker: analysis', ''), 'a fully analysed export logs no warning')
code, _, raw_png = export(app, first_file, 'raw-png', 'png16')
code2, _, fixed_png = export(app, saved, 'fixed-png', 'png16')
pn = ['frame.%04d.png' % (1001 + i) for i in range(N)]
rm = [png_mean(raw_png / n) for n in pn]
fm = [png_mean(fixed_png / n) for n in pn]
check(code == 0 and code2 == 0 and spread(fm) < spread(rm) * 0.6, 'display PNG16: the per-frame mean varies far less (%.3f -> %.3f stops)' % (spread(rm), spread(fm)))

# order: the same pixels whatever happened before
code, _, part = export(app, saved, 'fixed-part', args=('--linear', '--range-in', '1010', '--range-out', '1014'))
check(code == 0 and all((part / n).read_bytes() == (fixed_dir / n).read_bytes() for n in names[9:14]), 'a frame exported in a short range equals the one of the whole sequence')
code, text = run(app, first_file, extra={'SP_TEST_FLICKER': 'analyse,seek'})
check(code == 0 and 'deflicker seek: PASS' in text, 'the same frame rendered again after seeking elsewhere gives the same pixels')
code, _, again = export(app, saved, 'fixed-again', args=('--linear',))
check(code == 0 and all((again / n).read_bytes() == (fixed_dir / n).read_bytes() for n in names), 'exporting twice gives identical files')

# queue: a delivery job under a look with the filter on gets the same gains as a direct export of that look
qout = work / 'queue-out'
qproj = work / 'queue.lbsp'
job = 'kind=images;format=exr-float;linear=1;name=Flicker;dest=%s;prefix=frame' % qout
code, _ = run(app, saved, extra={'SP_TEST_QUEUE_ADD': job, 'SP_TEST_QUEUE_SAVE': str(qproj)})
qreport = work / 'queue-report.txt'
code2, text = run(app, qproj, args=('--run-deliveries', '--deliveries-report', str(qreport)))
check(code == 0 and code2 == 0 and qout.is_dir() and len(list(qout.glob('*.exr'))) == N, 'the delivery queue runs the job (exit codes %d, %d)' % (code, code2))
check(all(exr(qout / n) == exr(fixed_dir / n) for n in names), 'a queue job with the filter on is pixel identical to the direct export (EXR)')
check('\tdone\t' in qreport.read_text(encoding='utf-8') and not re.search(r'deflicker: \d+ [a-z ]+ \d+', qreport.read_text(encoding='utf-8')) and 'get no correction' not in text, 'a fully analysed queue job reports no warning')

# reopen: restored, nothing analysed
resaved = work / 'resaved.lbsp'
code, text = run(app, saved, extra={'SP_TEST_PROJECT_SAVE': str(resaved)})
check(code == 0 and resaved.exists() and section(resaved) == sec and sec != '', 'the project reopens with the table, and saves it again unchanged')
check('deflicker: analysis' not in text and 'deflicker: 30 measured frames restored' in text, 'nothing is analysed when the project opens')
check('deflicker.enabled: 1' in resaved.read_text(encoding='utf-8') or 'deflicker.enabled: true' in resaved.read_text(encoding='utf-8'), 'the filter state and parameters are in the project')

# stale: a frame is rendered again after the analysis
src = work / 'seq' / 'fl.1010.exr'
rewritten = random.Random(1)
maker.write_exr(str(src), W, H, lambda x, y: ((0.06 + 0.5 * x / (W - 1)) * 3, (0.05 + 0.4 * y / (H - 1)) * 3, 0.1, 1.0))
code, text, stale_dir = export(app, saved, 'stale-linear', args=('--linear',))
code2, _, stale_raw = export(app, work / 'seq' / 'fl.1001.exr', 'stale-raw', args=('--linear',))
check(code == 0 and re.search(r'deflicker: 1 of 30 frames of the export get no correction \(0 not analysed, 1 changed since the analysis', text) is not None, 'the export says that one frame has no correction')
check((stale_dir / 'frame.1010.exr').read_bytes() == (stale_raw / 'frame.1010.exr').read_bytes(), 'the rewritten frame is exported as it is')
# the unusable sample leaves the smoothing of its neighbours (window 15, radius 7); frames further away are untouched
check(all((stale_dir / n).read_bytes() == (fixed_dir / n).read_bytes() for i, n in enumerate(names) if abs(i - 9) > 8), 'frames beyond the smoothing window are corrected as before')

# queue with a rewritten frame: no dialog; the job is done with a warning in its message and in the log
shutil.rmtree(qout)
code, text = run(app, qproj, args=('--run-deliveries', '--deliveries-report', str(qreport)))
lines = qreport.read_text(encoding='utf-8').splitlines()
check(code == 0 and any('\tdone\t' in l and re.search(r'deflicker: 1 [a-z ]+ 30', l.split('\t')[2]) for l in lines), 'a queue job with an unmeasured frame is done with a warning in its message: ' + ' | '.join(lines)[:200])
check(re.search(r'deflicker: 1 of 30 frames of the export get no correction', text) is not None, 'the queue job logs the missing correction')
check((qout / 'frame.1010.exr').read_bytes() == (stale_raw / 'frame.1010.exr').read_bytes() and all((qout / n).read_bytes() == (stale_dir / n).read_bytes() for n in names), 'the queue job output equals the direct export of the same stale project')

# off: nothing logged, nothing saved
plain = work / 'plain.lbsp'
code, text = run(app, work / 'seq' / 'fl.1001.exr', extra={'SP_TEST_PROJECT_SAVE': str(plain)})
check(code == 0 and 'deflicker' not in text and 'deflicker:' not in plain.read_text(encoding='utf-8'), 'with the filter off nothing is logged or saved')

# timing
def timing(exe_path, source, label, runs=7):
    a = portable(exe_path, 'time-' + label)
    xs = []
    for _ in range(runs):
        code, text = run(a, source, extra={'SP_TEST_PROJECT_SAVE': str(work / 'timing.lbsp')})
        t = first_frame_ms(text)
        if t is not None:
            xs.append(t)
    return xs
rows = []
# the table is valid again for the original sequence
make_sequence(work / 'seq')
code, text = run(app, first_file, extra={'SP_TEST_FLICKER': 'analyse,save=' + str(saved)})
if baseline:
    rows.append(('baseline exe, sequence', timing(baseline, first_file, 'base')))
rows.append(('new exe, sequence', timing(exe_src, first_file, 'new')))
rows.append(('new exe, project without the filter', timing(exe_src, plain, 'plainproj')))
rows.append(('new exe, project with the filter on and a table', timing(exe_src, saved, 'proj')))
for label, xs in rows:
    print('first frame presented, %-50s median %6.1f ms  (runs: %s)' % (label, statistics.median(xs) if xs else float('nan'), ', '.join('%.0f' % x for x in xs)))
plain_ms = statistics.median(rows[-2][1])
seq_ms = statistics.median(rows[-3][1])
proj_ms = statistics.median(rows[-1][1])
check(proj_ms < plain_ms * 1.15 + 30, 'a project with the filter on and a table does not delay the first frame (%.0f vs %.0f ms for the same project without it)' % (proj_ms, plain_ms))
if baseline:
    base_ms = statistics.median(rows[0][1])
    check(seq_ms < base_ms * 1.5 + 100, 'opening a sequence is not slower than the baseline (%.0f vs %.0f ms)' % (seq_ms, base_ms))

print('kept', work)
sys.exit(1 if check.failed else 0)
