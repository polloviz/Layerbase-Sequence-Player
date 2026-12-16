"""Animated GIF / APNG / WebP export tests on an isolated portable copy of the app.
Usage: python tools/test_animated_exports.py build/Release/SequencePlayer.exe third_party/ffmpeg/ffmpeg.exe
Exports small generated sequences through the command line (--export with --codec gif|apng|webp and --anim ...) and
checks the files: container fields read directly from the bytes (frame count, delay, loop, palettes), pixels decoded with
the given FFmpeg and compared to the 8-bit frames the app renders (taken from a 16-bit PNG export of the same pipeline).
Needs no Python packages. Writes under build/animated-export-test.
"""
from pathlib import Path
import os
import shutil
import struct
import subprocess
import sys
import zlib

W, H, N = 64, 48, 6


def chunk(name, data):
    return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))


def write_png(path, w, h, rows_rgba, alpha=True):
    ch = 4 if alpha else 3
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        raw.extend(rows_rgba[y])
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6 if alpha else 2, 0, 0, 0)
    Path(path).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw))) + chunk(b"IEND", b""))


def frame_pixels(f, alpha=True):
    rows = []
    for y in range(H):
        row = bytearray()
        for x in range(W):
            if x < W // 2:
                px = (0, 160, 0, 255)
            else:
                px = (200, 100, 20, 255)
            sx = 4 + 8 * f
            if sx <= x < sx + 12 and 18 <= y < 30:
                px = (0, 0, 220, 255)
            if 4 <= x < 14 and 4 <= y < 14:
                px = (20 * f, 255 - 30 * f, 40 + 10 * f, 255)          # changes color with the frame
            if alpha:
                if x >= W - 16 and y < 12:
                    px = (255, 255, 255, 0)                            # transparent corner
                if y >= 40 and y < 44:
                    px = (90, 90, 90, 100)                             # soft stripe
            row.extend(px if alpha else px[:3])
        rows.append(row)
    return rows


def read_png16(path):
    """RGBA 16-bit PNG written by the app -> (w, h, [8-bit samples]) using /257 rounding."""
    data = Path(path).read_bytes()
    pos, idat, w, h, ctype, depth = 8, b"", 0, 0, 0, 0
    while pos < len(data):
        n, name = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        if name == b"IHDR":
            w, h, depth, ctype = struct.unpack(">IIBB", body[:10])
        elif name == b"IDAT":
            idat += body
        pos += 12 + n
    assert depth == 16 and ctype == 6, "expected RGBA16"
    raw = zlib.decompress(idat)
    bpp, stride = 8, w * 8
    out, prev = [], bytearray(stride)
    p = 0
    for _ in range(h):
        ft = raw[p]
        line = bytearray(raw[p + 1:p + 1 + stride])
        p += 1 + stride
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if ft == 1:
                line[i] = (line[i] + a) & 255
            elif ft == 2:
                line[i] = (line[i] + b) & 255
            elif ft == 3:
                line[i] = (line[i] + ((a + b) >> 1)) & 255
            elif ft == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                pr = a if pa <= pb and pa <= pc else b if pb <= pc else c
                line[i] = (line[i] + pr) & 255
        out.append(line)
        prev = line
    samples = []
    for line in out:
        for i in range(0, stride, 2):
            samples.append((((line[i] << 8) | line[i + 1]) + 128) // 257)
    return w, h, samples


def gif_info(path):
    d = Path(path).read_bytes()
    assert d[:6] in (b"GIF89a", b"GIF87a"), "not a GIF"
    w, h, flags = struct.unpack("<HHB", d[6:11])
    pos = 13
    global_table = None
    if flags & 0x80:
        size = 3 * (2 << (flags & 7))
        global_table = d[pos:pos + size]
        pos += size
    info = dict(w=w, h=h, frames=0, delays=[], loops=None, local_tables=[], global_table=global_table, transparent=False)
    while pos < len(d) and d[pos] != 0x3B:
        if d[pos] == 0x21:
            label = d[pos + 1]
            pos += 2
            first = pos
            if label == 0xF9:
                gflags, delay = struct.unpack("<BH", d[pos + 1:pos + 4])
                info["delays"].append(delay)
                info["transparent"] |= bool(gflags & 1)
            elif label == 0xFF and d[pos + 1:pos + 12] == b"NETSCAPE2.0":
                info["loops"] = struct.unpack("<H", d[pos + 14:pos + 16])[0]
            while d[pos]:
                pos += 1 + d[pos]
            pos += 1
        elif d[pos] == 0x2C:
            lflags = d[pos + 9]
            pos += 10
            if lflags & 0x80:
                size = 3 * (2 << (lflags & 7))
                info["local_tables"].append(d[pos:pos + size])
                pos += size
            pos += 1
            while d[pos]:
                pos += 1 + d[pos]
            pos += 1
            info["frames"] += 1
        else:
            raise AssertionError("bad GIF block %02x" % d[pos])
    return info


def apng_info(path):
    d = Path(path).read_bytes()
    pos, info = 8, dict(frames=0, plays=None, delays=[], w=0, h=0)
    while pos < len(d):
        n, name = struct.unpack(">I4s", d[pos:pos + 8])
        body = d[pos + 8:pos + 8 + n]
        if name == b"IHDR":
            info["w"], info["h"] = struct.unpack(">II", body[:8])
        elif name == b"acTL":
            info["frames"], info["plays"] = struct.unpack(">II", body)
        elif name == b"fcTL":
            num, den = struct.unpack(">HH", body[20:24])
            info["delays"].append(num / (den or 100))
        pos += 12 + n
    return info


def webp_info(path):
    d = Path(path).read_bytes()
    assert d[:4] == b"RIFF" and d[8:12] == b"WEBP", "not a WebP"
    pos, info = 12, dict(frames=0, loops=None, durations=[], alpha=False, w=0, h=0)
    while pos + 8 <= len(d):
        name, n = struct.unpack("<4sI", d[pos:pos + 8])
        body = d[pos + 8:pos + 8 + n]
        if name == b"VP8X":
            info["alpha"] = bool(body[0] & 0x10)
            info["w"] = 1 + int.from_bytes(body[4:7], "little")
            info["h"] = 1 + int.from_bytes(body[7:10], "little")
        elif name == b"ANIM":
            info["loops"] = struct.unpack("<H", body[4:6])[0]
        elif name == b"ANMF":
            info["frames"] += 1
            info["durations"].append(int.from_bytes(body[12:15], "little"))
        pos += 8 + n + (n & 1)
    return info


def main():
    binary, ffmpeg = (Path(p).resolve() for p in sys.argv[1:3])
    root = Path(__file__).resolve().parents[1] / "build" / "animated-export-test"
    shutil.rmtree(root, ignore_errors=True)
    root.mkdir(parents=True)
    app = root / "SequencePlayer.exe"
    shutil.copy2(binary, app)
    (root / "portable.txt").touch()
    (root / "data").mkdir()
    settings = root / "data" / "settings.ini"
    startup = subprocess.STARTUPINFO()
    startup.dwFlags = subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = 0

    def reset_settings():   # every run starts from the same saved options
        settings.write_text("checkUpdates=0\nliveRefresh=0\nffmpegPath=" + str(ffmpeg) + "\n", encoding="utf-8")

    def env(**extra):
        e = {k: v for k, v in os.environ.items() if not k.startswith("SP_TEST_") and k not in ("SP_LOG", "SP_DUMP")}
        e.update(extra)
        return e

    def make_sequence(name, alpha=True, frames=N, size=(W, H), same_size=True):
        d = root / name
        d.mkdir()
        for f in range(frames):
            w, h = size
            if not same_size and f == 3:
                w, h = size[0] + 8, size[1]
            rows = frame_pixels(f, alpha) if (w, h) == (W, H) else [bytearray(b"\x40" * (w * 4)) for _ in range(h)]
            write_png(d / f"{name}.{1001 + f}.png", w, h, rows, alpha)
        return d

    def export(seq, out, codec, anim="", fps="25", expect=0, keep_existing=False, **extra_env):
        reset_settings()
        if not keep_existing:
            Path(out).unlink(missing_ok=True)
        args = [str(app), str(next(iter(sorted(Path(seq).glob("*.png"))))), "--fps", fps, "--export", str(out), "--codec", codec]
        if anim:
            args += ["--anim", anim]
        r = subprocess.run(args, env=env(**extra_env), startupinfo=startup, timeout=120)
        assert r.returncode == expect, f"{codec} {anim}: exit code {r.returncode}, expected {expect}"
        return out

    def ffmpeg_rgba(path):
        return subprocess.run([str(ffmpeg), "-v", "error", "-i", str(path), "-f", "rawvideo", "-pix_fmt", "rgba", "-"],
                              capture_output=True, check=True, timeout=60).stdout

    def decode_webp(path):
        """FFmpeg cannot decode animated WebP: decode every frame as a still image, then compose them as the format says."""
        d = Path(path).read_bytes()
        pos, canvas, out, prev = 12, None, bytearray(), None
        cw = ch = 0
        n = 0
        while pos + 8 <= len(d):
            name, size = struct.unpack("<4sI", d[pos:pos + 8])
            body = d[pos + 8:pos + 8 + size]
            pos += 8 + size + (size & 1)
            if name == b"VP8X":
                cw, ch = 1 + int.from_bytes(body[4:7], "little"), 1 + int.from_bytes(body[7:10], "little")
                canvas = [bytearray(4) for _ in range(cw * ch)]
            if name != b"ANMF":
                continue
            x0, y0 = 2 * int.from_bytes(body[0:3], "little"), 2 * int.from_bytes(body[3:6], "little")
            fw, fh = 1 + int.from_bytes(body[6:9], "little"), 1 + int.from_bytes(body[9:12], "little")
            flags = body[15]
            payload = body[16:]
            still = root / "frame_tmp.webp"
            if payload[4:8] == b"VP8L":
                inner = payload
            else:   # ALPH + VP8 need the extended header to carry the alpha flag
                x = b"VP8X" + struct.pack("<I", 10) + bytes([0x10, 0, 0, 0]) + (fw - 1).to_bytes(3, "little") + (fh - 1).to_bytes(3, "little")
                inner = x + payload
            still.write_bytes(b"RIFF" + struct.pack("<I", 4 + len(inner)) + b"WEBP" + inner)
            rgba = ffmpeg_rgba(still)
            assert len(rgba) == fw * fh * 4, "frame decode"
            if prev and prev[1]:   # the previous frame is cleared to the background (transparent) before this one
                px0, py0, pw, ph = prev[0]
                for yy in range(py0, py0 + ph):
                    for xx in range(px0, px0 + pw):
                        canvas[yy * cw + xx] = bytearray(4)
            for yy in range(fh):
                for xx in range(fw):
                    o = (yy * fw + xx) * 4
                    s4 = rgba[o:o + 4]
                    dst = canvas[(y0 + yy) * cw + x0 + xx]
                    if flags & 2 or s4[3] == 255:
                        dst[:] = s4
                    elif s4[3] > 0:
                        a = s4[3] / 255.0
                        da = dst[3] / 255.0
                        oa = a + da * (1 - a)
                        for c in range(3):
                            dst[c] = int(round((s4[c] * a + dst[c] * da * (1 - a)) / oa))
                        dst[3] = int(round(oa * 255))
            prev = ((x0, y0, fw, fh), flags & 1)
            for px_ in canvas:
                out += px_
            n += 1
        return bytes(out) if n else ffmpeg_rgba(path)   # identical frames are merged: a single still image may remain

    def decode(path):
        return decode_webp(path) if str(path).endswith(".webp") else ffmpeg_rgba(path)

    def leftovers(out):
        return [p.name for p in Path(out).parent.iterdir() if p.name.startswith(Path(out).name) and p.name != Path(out).name]

    seq = make_sequence("clip")
    opaque_seq = make_sequence("flat", alpha=False)

    # Truth: the 8-bit frames of the render pipeline (16-bit PNG export /257), straight alpha.
    truth_dir = root / "truth"
    reset_settings()
    subprocess.run([str(app), str(seq / "clip.1001.png"), "--export-images", str(truth_dir), "--image-format", "png16"],
                   env=env(), startupinfo=startup, check=True, timeout=60)
    truth = []
    for f in sorted(truth_dir.glob("*.png")):
        w, h, s = read_png16(f)
        assert (w, h) == (W, H)
        truth.append(s)
    assert len(truth) == N, "truth frames"
    assert truth[0][4 * (4 * W + W - 5) + 3] == 0 and truth[0][4 * (41 * W + 10) + 3] == 100, "fixture alpha must reach the render"

    def truth_rgba(f, x, y):
        return tuple(truth[f][4 * (y * W + x):4 * (y * W + x) + 4])

    def px(data, f, x, y):
        o = ((f * H + y) * W + x) * 4
        return tuple(data[o:o + 4])

    # --- GIF: global palette, 25 fps, loop forever
    g = export(seq, root / "a.gif", "gif")
    gi = gif_info(g)
    assert (gi["w"], gi["h"], gi["frames"]) == (W, H, N), gi
    assert set(gi["delays"]) == {4}, "25 fps must be 4/100 s per frame: %s" % gi["delays"]
    assert gi["loops"] == 0, "loop forever"
    assert not gi["local_tables"] and gi["global_table"], "global palette: one table for every frame"
    assert not leftovers(g), "no work files left: %s" % leftovers(g)
    dec = decode(g)
    assert len(dec) == W * H * 4 * N
    # 24 fps asks for 4.17 hundredths: the real rate is 25
    gi = gif_info(export(seq, root / "b.gif", "gif", fps="24"))
    assert set(gi["delays"]) == {4}, "24 fps is written as 4/100 s"
    # fewer frames: 10 fps from a 25 fps shot uses every 2.5th frame, 10/100 s each
    gi = gif_info(export(seq, root / "c.gif", "gif", "fps=10"))
    assert gi["frames"] == 3 and set(gi["delays"]) == {10}, gi
    # loops: once writes no loop block, N times writes N-1 repeats
    assert gif_info(export(seq, root / "d.gif", "gif", "loops=1"))["loops"] is None
    assert gif_info(export(seq, root / "e.gif", "gif", "loops=3"))["loops"] == 2
    # per-frame palettes differ between frames
    gi = gif_info(export(seq, root / "f.gif", "gif", "palette=frame,colors=64"))
    assert gi["frames"] == N and len(gi["local_tables"]) >= 2 and len(set(gi["local_tables"])) >= 2, "per-frame palettes"
    dec = decode(export(seq, root / "f2.gif", "gif", "colors=8"))
    assert len({dec[i:i + 3] for i in range(0, len(dec), 4)}) <= 8, "palette size"
    # size: scale and max width
    gi = gif_info(export(seq, root / "g.gif", "gif", "scale=50"))
    assert (gi["w"], gi["h"]) == (W // 2, H // 2), gi
    gi = gif_info(export(seq, root / "g2.gif", "gif", "maxwidth=40"))
    assert (gi["w"], gi["h"]) == (40, 30), gi
    # transparency: threshold on the alpha of the render; the soft stripe (alpha 100) follows the threshold
    t = export(seq, root / "t.gif", "gif", "alpha=keep,threshold=128,colors=128")
    assert gif_info(t)["transparent"], "GIF must carry a transparent color"
    dec = decode(t)
    for f in range(N):
        for (x, y) in [(W - 5, 4), (20, 41)]:
            assert px(dec, f, x, y)[3] == 0, "alpha under the threshold becomes transparent"
        assert px(dec, f, 40, 20)[3] == 255, "alpha above the threshold is opaque"
    assert {dec[i] for i in range(3, len(dec), 4)} <= {0, 255}, "GIF alpha is 1 bit"
    dec = decode(export(seq, root / "t2.gif", "gif", "alpha=keep,threshold=60"))
    assert px(dec, 1, 20, 41)[3] == 255 and px(dec, 1, W - 5, 4)[3] == 0, "a lower threshold keeps the soft stripe opaque"
    # opaque over a background: no transparency, the transparent corner takes the color
    o = export(seq, root / "o.gif", "gif", "alpha=opaque,background=#ff0000,colors=256,dither=none")
    dec = decode(o)   # (the encoder may still flag a color transparent to store unchanged pixels between frames)
    assert set(dec[3::4]) == {255}, "an opaque GIF has no transparent pixel once decoded"
    assert px(dec, 0, W - 5, 4) == (255, 0, 0, 255), px(dec, 0, W - 5, 4)

    # --- APNG: lossless, alpha 8 bit
    a = export(seq, root / "a.png", "apng", "alpha=keep,loops=0")
    ai = apng_info(a)
    assert (ai["w"], ai["h"], ai["frames"], ai["plays"]) == (W, H, N, 0), ai
    assert all(abs(d - 0.04) < 1e-6 for d in ai["delays"]), ai["delays"]
    assert not leftovers(a)
    dec = decode(a)
    assert len(dec) == W * H * 4 * N
    for f in range(N):
        t8 = truth[f]
        for y in range(H):
            for x in range(W):
                o = ((f * H + y) * W + x) * 4
                tv = t8[(y * W + x) * 4:(y * W + x) * 4 + 4]
                assert dec[o + 3] == tv[3], f"alpha must be exact (frame {f} {x},{y})"
                if tv[3] > 0:
                    assert tuple(dec[o:o + 3]) == tuple(tv[:3]), f"APNG must be pixel exact (frame {f} {x},{y}): {tuple(dec[o:o+3])} vs {tuple(tv[:3])}"
    assert apng_info(export(seq, root / "a1.png", "apng", "loops=1"))["plays"] == 1
    assert apng_info(export(seq, root / "a3.png", "apng", "loops=3"))["plays"] == 3
    ai = apng_info(export(seq, root / "a4.png", "apng", "fps=10"))
    assert ai["frames"] == 3 and all(abs(d - 0.1) < 1e-6 for d in ai["delays"]), ai
    # scaling keeps transparency clean: an opaque white shape on a transparent black surround, scaled to 50%, has soft
    # edges in alpha only; the color of an edge pixel must stay white (no dark halo from the transparent neighbours)
    halo = root / "halo"
    halo.mkdir()
    for f in range(2):
        rows = [bytearray(b"\x00\x00\x00\x00" * W) for _ in range(H)]
        for y in range(9, 37):
            for x in range(9, 37):
                rows[y][4 * x:4 * x + 4] = bytes((255, 255, 255, 255))
        rows[20][4 * 20:4 * 20 + 4] = bytes((250 - 5 * f, 250, 250, 255))   # frames must differ: identical ones are merged into one
        write_png(halo / f"halo.{1001 + f}.png", W, H, rows)
    export(halo, root / "halo.png", "apng", "alpha=keep,scale=50,loops=1")
    dec = subprocess.run([str(ffmpeg), "-v", "error", "-i", str(root / "halo.png"), "-fps_mode", "passthrough", "-f", "rawvideo", "-pix_fmt", "rgba", "-"],
                         capture_output=True, check=True, timeout=60).stdout
    hw, hh = W // 2, H // 2
    assert len(dec) == hw * hh * 4 * 2, "scaled APNG size %d" % len(dec)
    edge = [dec[i:i + 4] for i in range(0, hw * hh * 4, 4) if 0 < dec[i + 3] < 255]
    visible = [p for p in edge if p[3] >= 32]   # at an alpha of a few levels the color is below what 8 bits can hold
    assert edge, "the scaled shape must have soft alpha edges"
    solid = sorted(dec[i] for i in range(0, hw * hh * 4, 4) if dec[i + 3] == 255)
    white = solid[len(solid) // 2]   # the view transform maps the white of the source to this level
    assert visible and all(min(p[:3]) >= white - 16 for p in visible), "edge pixels of a scaled transparent export picked up color from transparent neighbours: " + str(min(visible, key=lambda p: min(p[:3])))
    # opaque over a color: alpha is gone, the transparent corner is the color, opaque pixels are untouched
    dec = decode(export(seq, root / "ao.png", "apng", "alpha=opaque,background=#102030"))
    assert px(dec, 0, W - 5, 4) == (16, 32, 48, 255)
    assert px(dec, 0, 40, 20) == truth_rgba(0, 40, 20) and set(dec[3::4]) == {255}
    # the viewer background (mode 2 = its color, display values 0.18 -> 46) and a checkerboard that cannot fill a clip
    dec = decode(export(seq, root / "av.png", "apng", "alpha=opaque,background=viewer", SP_TEST_BACKGROUND="2"))
    assert px(dec, 0, W - 5, 4) == (46, 46, 46, 255), px(dec, 0, W - 5, 4)
    dec = decode(export(seq, root / "aw.png", "apng", "alpha=opaque,background=white"))
    assert px(dec, 0, W - 5, 4) == (255, 255, 255, 255)
    refused = root / "ac.png"
    export(seq, refused, "apng", "alpha=opaque,background=viewer", expect=1, SP_TEST_BACKGROUND="3")
    assert not refused.exists() and not leftovers(refused), "a checkerboard background is refused, nothing written"
    # a source without alpha stays opaque even when transparency is asked for
    dec = decode(export(opaque_seq, root / "ak.png", "apng", "alpha=keep"))
    assert set(dec[3::4]) == {255}

    # --- WebP
    wl = export(seq, root / "l.webp", "webp", "lossless=1,alpha=keep,loops=0")
    wi = webp_info(wl)
    assert (wi["w"], wi["h"], wi["frames"], wi["loops"], wi["alpha"]) == (W, H, N, 0, True), wi
    assert all(abs(d - 40) <= 1 for d in wi["durations"]), wi["durations"]
    assert not leftovers(wl)
    dec = decode(wl)
    assert len(dec) == W * H * 4 * N
    for f in range(N):
        for y in range(H):
            for x in range(W):
                o = ((f * H + y) * W + x) * 4
                tv = truth[f][(y * W + x) * 4:(y * W + x) * 4 + 4]
                assert dec[o + 3] == tv[3] and (tv[3] == 0 or tuple(dec[o:o + 3]) == tuple(tv[:3])), f"lossless WebP must be pixel exact (frame {f} {x},{y})"
    assert webp_info(export(seq, root / "l3.webp", "webp", "lossless=1,loops=3"))["loops"] == 3
    wy = export(seq, root / "y.webp", "webp", "lossless=0,quality=60,alpha=keep")
    dec = decode(wy)
    assert len(dec) == W * H * 4 * N and px(dec, 0, W - 5, 4)[3] == 0 and px(dec, 0, 40, 20)[3] == 255, "lossy WebP keeps alpha"
    wo = export(seq, root / "o.webp", "webp", "lossless=1,alpha=opaque,background=#102030")
    assert px(decode(wo), 0, W - 5, 4) == (16, 32, 48, 255)

    # --- output dither: used by lossless 8-bit outputs, replaced by the palette dither for GIF, useless for lossy WebP
    ramp = root / "ramp"
    ramp.mkdir()
    rows = []
    for y in range(H):
        row = bytearray()
        for x in range(W):
            v = 100 + x // 16
            row.extend((v, v, v, 255))
        rows.append(row)
    for f in range(2):
        if f:
            rows[0][0:4] = bytes((255, 0, 0, 255))   # the second frame differs, so the encoders keep two frames
        write_png(ramp / f"ramp.{1001 + f}.png", W, H, rows)
    plain = decode(export(ramp, root / "d0.png", "apng"))
    assert plain == decode(export(ramp, root / "d0b.png", "apng"))
    dith = export(ramp, root / "d1.png", "apng", SP_TEST_DITHER="tpdf")
    gif_plain = (root / "dg0.gif")
    export(ramp, gif_plain, "gif")
    export(ramp, root / "dg1.gif", "gif", SP_TEST_DITHER="tpdf")
    assert gif_plain.read_bytes() == (root / "dg1.gif").read_bytes(), "output dither must not change a GIF"
    export(ramp, root / "dw0.webp", "webp", "lossless=0")
    export(ramp, root / "dw1.webp", "webp", "lossless=0", SP_TEST_DITHER="tpdf")
    assert (root / "dw0.webp").read_bytes() == (root / "dw1.webp").read_bytes(), "output dither must not change a lossy WebP"
    assert decode(dith) != plain, "output dither must reach a lossless 8-bit APNG"
    assert decode(export(ramp, root / "d2.png", "apng", SP_TEST_DITHER="tpdf")) == decode(dith), "a dithered export must be reproducible"
    export(ramp, root / "dw2.webp", "webp", "lossless=1")
    export(ramp, root / "dw3.webp", "webp", "lossless=1", SP_TEST_DITHER="tpdf")
    assert decode(root / "dw2.webp") != decode(root / "dw3.webp"), "output dither must reach a lossless WebP"

    # --- safety: limits, source protection, failures leave nothing behind and keep an existing file
    big = root / "big"
    big.mkdir()
    bw, bh = 2300, 1900
    big_rows = [bytearray(b"\xff" * (bw * 4))] * bh
    for f in range(2):
        write_png(big / f"big.{1001 + f}.png", bw, bh, big_rows)
    huge = root / "huge.gif"
    export(big, huge, "gif", expect=1)
    assert not huge.exists() and not leftovers(huge), "a frame beyond the GIF limit is refused with nothing written"
    ok = export(big, root / "huge_scaled.gif", "gif", "scale=50")
    assert gif_info(ok)["w"] == bw // 2, "the same clip passes once it is smaller"

    src = seq / "clip.1001.png"
    before = src.read_bytes()
    export(seq, src, "apng", expect=1, keep_existing=True)
    assert src.read_bytes() == before, "the source frame must never be overwritten"

    bad = make_sequence("bad", same_size=False)
    for codec, anim in [("gif", ""), ("gif", "palette=frame"), ("apng", ""), ("webp", "")]:
        out = root / ("keep." + {"gif": "gif", "apng": "png", "webp": "webp"}[codec])
        out.write_bytes(b"previous file")
        export(bad, out, codec, anim, expect=1, keep_existing=True)
        assert out.read_bytes() == b"previous file", f"{codec}: a failed export must not touch an existing output"
        assert not leftovers(out), f"{codec}: work files left after a failure: {leftovers(out)}"
    # success replaces an existing file
    out = root / "replace.gif"
    out.write_bytes(b"old")
    export(seq, out, "gif", keep_existing=True)
    assert out.read_bytes()[:3] == b"GIF" and not leftovers(out)

    print("PASS: GIF (global/per-frame palette, delay, loops, size, 1-bit alpha, background), APNG and WebP lossless pixel exact, "
          "alpha, loops, frame skipping, dither interplay, limits, source protection, failure cleanup")


if __name__ == "__main__":
    main()
