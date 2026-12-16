"""Timeline thumbnails integration test on a portable copy of the app.
Usage: python tools/test_thumbnails.py <path\\to\\SequencePlayer.exe> [baseline.exe]
Checks (through the SP_TEST_THUMBS hook and the SP_LOG file):
  strip      filmstrip on: thumbnails are made after the first frame, textures exist, the screenshot differs from "off"
  hover      preview under the cursor: the frame gets a texture
  hover+bad  a corrupt file shows the unreadable placeholder state
  off        both options off: no thread, no texture, nothing decoded
  timing     time to "first frame presented" with the filmstrip off / on (and the baseline exe if given)
"""
import os, re, shutil, statistics, subprocess, sys, tempfile
from pathlib import Path

root_repo = Path(__file__).resolve().parents[1]
exe_src = Path(sys.argv[1]).resolve()
baseline = Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else None
work = Path(tempfile.mkdtemp(prefix='thumbs-', dir=root_repo / 'build'))
log = Path(os.environ['TEMP']) / 'SequencePlayer.log'
dump = Path(os.environ['TEMP']) / 'SequencePlayer_dump.ppm'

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

def sequence(name, frames=24, corrupt=None):
    d = work / name
    subprocess.run([sys.executable, str(root_repo / 'tools' / 'make_test_sequence.py'), str(d), str(frames), '320', '180'],
                   check=True, stdout=subprocess.DEVNULL)
    if corrupt is not None:
        f = d / ('test_shot.%04d.exr' % corrupt)
        f.write_bytes(f.read_bytes()[:120])   # header only: unreadable
    return d / 'test_shot.1001.exr'

def run(app, seq, hook=None, extra=None, dump_ms=None):
    env = {k: v for k, v in os.environ.items() if not k.startswith('SP_TEST_') and k not in ('SP_DUMP', 'SP_LOG')}
    env['SP_LOG'] = '1'
    if hook:
        env['SP_TEST_THUMBS'] = hook
    if dump_ms:
        env['SP_DUMP'] = str(dump_ms)   # also makes the idle loop poll, so the 2 s check of the hook runs
        dump.unlink(missing_ok=True)
    env.update(extra or {})
    log.unlink(missing_ok=True)
    r = subprocess.run([str(app), str(seq)], env=env, timeout=60)
    return r.returncode, log.read_text(encoding='utf-8', errors='replace') if log.exists() else ''

def first_frame_ms(text):
    m = re.search(r'\[\s*([\d.]+)\] first frame presented', text)
    return float(m.group(1)) if m else None

def check(cond, msg):
    print(('PASS ' if cond else 'FAIL ') + msg)
    if not cond:
        check.failed = True
check.failed = False

app = portable(exe_src, 'app')
seq = sequence('seq')

# strip
code, text = run(app, seq, 'strip', dump_ms=1500)
check(code == 0 and 'thumbnails integration (mode 1): PASS' in text, 'filmstrip on: thumbnails made, textures exist, worker running')
check(len(re.findall(r'thumbnails: frame \d+ ready', text)) >= 3, 'filmstrip on: >= 3 thumbnails logged')
made = int(re.search(r'made (\d+)\s*$', text, re.M).group(1))
check(made < 24, 'filmstrip on: made %d of 24 frames (visible ones only)' % made)
check(first_frame_ms(text) is not None and text.index('first frame presented') < text.index('thumbnails: frame'),
      'filmstrip on: the first thumbnail comes after "first frame presented"')
strip_dump = dump.read_bytes() if dump.exists() else b''
if strip_dump:
    shutil.copy2(dump, work / 'strip.ppm')

# off
code, text = run(app, seq, 'off', dump_ms=1500)
check(code == 0 and 'thumbnails integration (mode 3): PASS' in text and 'thumbnails: thread 0, textures 0, made 0' in text,
      'both options off: no thread, no texture, nothing decoded')
check('thumbnails: frame' not in text, 'both options off: no thumbnail decode logged')
off_dump = dump.read_bytes() if dump.exists() else b''
check(bool(strip_dump) and bool(off_dump) and strip_dump != off_dump, 'filmstrip changes the window (screenshots differ)')

# hover
code, text = run(app, seq, 'hover', dump_ms=1500)
check(code == 0 and 'thumbnails integration (mode 2): PASS' in text, 'hover preview: the hovered frame gets a texture')
check(len(re.findall(r'thumbnails: frame \d+ ready', text)) == 1, 'hover preview: only the hovered frame was decoded')

# unreadable frame under the cursor
bad = sequence('bad', corrupt=1013)   # hover test frame is index n/2 = 12 -> number 1013
code, text = run(app, bad, 'hover', extra={'SP_TEST_THUMBS_EXPECT': 'error'}, dump_ms=1500)
check(code == 0 and 'thumbnails: frame 12 unreadable' in text, 'unreadable frame: placeholder state, no crash')

# timing: time to "first frame presented"
def timing(exe_path, hook, label, runs=7):
    a = portable(exe_path, 'time-' + label)
    xs = []
    for _ in range(runs):
        out = work / 'timing.lbsp'
        code, text = run(a, seq, hook, extra={'SP_TEST_PROJECT_SAVE': str(out)})
        t = first_frame_ms(text)
        if t is not None:
            xs.append(t)
    return xs
rows = []
if baseline:
    rows.append(('baseline exe', timing(baseline, None, 'base')))
rows.append(('new exe, thumbnails off', timing(exe_src, 'off', 'off')))
rows.append(('new exe, filmstrip on', timing(exe_src, 'strip', 'strip')))
for label, xs in rows:
    print('first frame presented, %-26s median %.1f ms  (runs: %s)' % (label, statistics.median(xs), ', '.join('%.0f' % x for x in xs)))
off_med = statistics.median(rows[-2][1]); on_med = statistics.median(rows[-1][1])
check(on_med <= off_med * 1.15 + 15, 'filmstrip on does not delay the first frame (%.1f vs %.1f ms)' % (on_med, off_med))

shutil.rmtree(work, ignore_errors=True) if not check.failed else print('kept', work)
sys.exit(1 if check.failed else 0)

