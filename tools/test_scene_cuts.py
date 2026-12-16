"""Scene cut detection integration test on a portable copy of the app.
Usage: python tools/test_scene_cuts.py <path\\to\\SequencePlayer.exe> [baseline.exe]
Checks (through the SP_TEST_SHOTS hook, the SP_LOG file and saved .lbsp projects):
  detect     a sequence with two known cuts: both found at the exact frame, confirmed, saved in the project
  reopen     the project restores the boundaries and nothing is analysed on open (no analysis in the log)
  stale      a sequence whose files changed since the analysis is flagged, the boundaries are kept
  nothing    opening a sequence without the hook never starts an analysis
  timing     time to "first frame presented" with and without a project that has boundaries (and the baseline exe)
"""
import os, random, re, shutil, statistics, struct, subprocess, sys, tempfile, zlib
from pathlib import Path

root_repo = Path(__file__).resolve().parents[1]
exe_src = Path(sys.argv[1]).resolve()
baseline = Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else None
work = Path(tempfile.mkdtemp(prefix='shots-', dir=root_repo / 'build'))
log = Path(os.environ['TEMP']) / 'SequencePlayer.log'
W, H = 96, 54

def chunk(n, b):
    return struct.pack('>I', len(b)) + n + b + struct.pack('>I', zlib.crc32(n + b))

def png(path, pixels):
    raw = b''.join(b'\0' + b''.join(bytes(p) for p in pixels[y * W:(y + 1) * W]) for y in range(H))
    path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 2, 0, 0, 0)) +
                     chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))

def scene(sid):
    r = random.Random(sid * 1000 + 7)
    base = [r.randint(40, 200) for _ in range(3)]
    grad = [r.choice([-1, 1]) * r.randint(20, 70) for _ in range(3)]
    rects = [(r.randint(0, 2 * W), r.randint(0, H), r.randint(8, 34), r.randint(6, 22), [r.randint(10, 250) for _ in range(3)]) for _ in range(20)]
    return base, grad, rects

def frame(sid, drift, noise_seed):
    base, grad, rects = scene(sid)
    r = random.Random(noise_seed)
    px = []
    for y in range(H):
        for x in range(W):
            cx = x + drift + W // 2
            u = (cx / (2 * W) - 0.5) * 2
            c = [max(0, min(255, int(base[k] + grad[k] * u))) for k in range(3)]
            for rx, ry, rw, rh, col in rects:
                if rx <= cx < rx + rw and ry <= y < ry + rh:
                    c = col
            n = r.randint(-1, 1)
            px.append([max(0, min(255, v + n)) for v in c])
    return px

def make_sequence(d, cuts=(12, 24), frames=36):
    d.mkdir(parents=True, exist_ok=True)
    for i in range(frames):
        shot = sum(1 for c in cuts if i >= c)
        start = ([0] + list(cuts))[shot]
        png(d / ('shot.%04d.png' % (1001 + i)), frame(shot + 1, i - start, i))
    return d / 'shot.1001.png'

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

def run(app, source, extra=None, timeout=90):
    env = {k: v for k, v in os.environ.items() if not k.startswith('SP_TEST_') and k not in ('SP_DUMP', 'SP_LOG')}
    env['SP_LOG'] = '1'
    env.update(extra or {})
    log.unlink(missing_ok=True)
    r = subprocess.run([str(app), str(source)], env=env, timeout=timeout)
    return r.returncode, log.read_text(encoding='utf-8', errors='replace') if log.exists() else ''

def first_frame_ms(text):
    m = re.search(r'\[\s*([\d.]+)\] first frame presented', text)
    return float(m.group(1)) if m else None

def section(path):
    t = path.read_text(encoding='utf-8')
    return t[t.index('shots:'):] if 'shots:' in t else ''

def check(cond, msg):
    print(('PASS ' if cond else 'FAIL ') + msg)
    if not cond:
        check.failed = True
check.failed = False

app = portable(exe_src, 'app')
first_file = make_sequence(work / 'seq')

# detect
saved = work / 'detected.lbsp'
code, text = run(app, first_file, {'SP_TEST_SHOTS': '0.5', 'SP_TEST_SHOTS_SAVE': str(saved)})
check(code == 0, 'analysis runs and the project is saved (exit code %d)' % code)
check('shots: analysis started' in text and 'shots: analysis done: 36 frames' in text, 'the analysis started on command and finished')
check('shots integration: 2 confirmed [1013:cut,1025:cut]' in text, 'two cuts, at the exact frames 1013 and 1025: ' + (re.search(r'shots integration: .*', text) or re.search('$', text)).group(0))
check('first frame presented' in text and text.index('first frame presented') < text.index('shots: analysis started'), 'the analysis starts after the first frame is presented')
sec = section(saved)
check(sec.count('state: confirmed') == 2 and 'frame: 1013' in sec and 'frame: 1025' in sec and 'count: 36' in sec, 'the project holds the boundaries, their state and the source identity')

# reopen: restored, nothing analysed
again = work / 'again.lbsp'
code, text = run(app, saved, {'SP_TEST_PROJECT_SAVE': str(again)})
check(code == 0 and again.exists(), 'the project opens and saves again')
check(section(again) == sec and sec != '', 'the boundaries are restored exactly')
check('shots: analysis' not in text, 'nothing is analysed when the project opens')
check('shots: 2 confirmed boundaries' in text, 'the confirmed boundaries are published for the temporal filters')
check('stale' not in text, 'unchanged files are not flagged')

# stale: a file was rendered again
for n in (1005, 1030):
    f = work / 'seq' / ('shot.%04d.png' % n)
    png(f, frame(9, 3, n))
stale = work / 'stale.lbsp'
code, text = run(app, saved, {'SP_TEST_PROJECT_SAVE': str(stale)})
check(code == 0 and 'shots: the sequence differs from the one analysed' in text, 'changed files are flagged as possibly stale')
check(section(stale) == sec, 'stale boundaries are kept by frame number, not dropped or rewritten')

# nothing at launch
code, text = run(app, first_file, {'SP_TEST_PROJECT_SAVE': str(work / 'plain.lbsp')})
check('shots:' not in text and 'shots:' not in (work / 'plain.lbsp').read_text(encoding='utf-8'), 'opening a sequence starts nothing, logs nothing about shots, and a project without boundaries has no shots section')

# timing
def timing(exe_path, source, label, runs=7):
    a = portable(exe_path, 'time-' + label)
    xs = []
    for _ in range(runs):
        code, text = run(a, source, {'SP_TEST_PROJECT_SAVE': str(work / 'timing.lbsp')})
        t = first_frame_ms(text)
        if t is not None:
            xs.append(t)
    return xs
make_sequence(work / 'seq2')
rows = []
if baseline:
    rows.append(('baseline exe, sequence', timing(baseline, work / 'seq2' / 'shot.1001.png', 'base')))
rows.append(('new exe, sequence', timing(exe_src, work / 'seq2' / 'shot.1001.png', 'new')))
rows.append(('new exe, project without boundaries', timing(exe_src, work / 'plain.lbsp', 'plain')))
rows.append(('new exe, project with boundaries', timing(exe_src, saved, 'proj')))
for label, xs in rows:
    print('first frame presented, %-34s median %.1f ms  (runs: %s)' % (label, statistics.median(xs), ', '.join('%.0f' % x for x in xs)))
check(statistics.median(rows[-1][1]) <= statistics.median(rows[-2][1]) * 1.15 + 15, 'saved boundaries cost nothing measurable when a project opens')
if baseline:
    check(statistics.median(rows[1][1]) <= statistics.median(rows[0][1]) * 1.15 + 15, 'the new build does not open the sequence slower than the baseline')

shutil.rmtree(work, ignore_errors=True) if not check.failed else print('kept', work)
sys.exit(1 if check.failed else 0)
