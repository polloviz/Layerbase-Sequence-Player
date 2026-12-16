"""End-to-end ProRes 4444 tests using an isolated portable copy of the app.
Usage: python tools/test_finishing_export.py build/Release/SequencePlayer.exe third_party/ffmpeg/ffmpeg.exe
Writes fixtures/results under build/finishing-export-test; requires no Python packages.
"""
from pathlib import Path
import os
import shutil
import struct
import subprocess
import sys
import zlib


def main():
    binary, ffmpeg = (Path(p).resolve() for p in sys.argv[1:3])
    root = Path(__file__).resolve().parents[1] / "build" / "finishing-export-test"
    root.mkdir(parents=True, exist_ok=True)
    app = root / "SequencePlayer.exe"
    shutil.copy2(binary, app)
    (root / "portable.txt").touch()
    (root / "data").mkdir(exist_ok=True)
    (root / "data" / "settings.ini").write_text(
        "checkUpdates=0\nliveRefresh=0\nffmpegPath=" + str(ffmpeg) + "\n", encoding="utf-8")
    width, height, frames = 320, 180, 3
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))
    rows = bytearray()
    for y in range(height):
        rows.append(0)
        for x in range(width):
            a = min(255, x * 255 // 90)
            if abs(x-width//2)<=3 and abs(y-height//2)<=3:
                v=255 if x==width//2 and y==height//2 else 8
                rows.extend((v,v,v,255))
            else:
                rows.extend((x * a // width, y * a // height, 80 * a // 255, a))
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b"")
    for frame in range(1001, 1001 + frames):
        (root / f"beauty.{frame}.png").write_bytes(png)
    startup = subprocess.STARTUPINFO()
    startup.dwFlags = subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = 0
    results = {}
    for label, filters, proxy, background in [
        ("original", "", 1, 0),
        ("finished", "sharpen,deband,vignette,grain", 1, 3),
        ("repeat-proxy", "sharpen,deband,vignette,grain", 4, 1),
        ("fire", "defirefly", 1, 0),
        ("fire-preview", "defirefly,firepreview", 4, 0),
        ("grade", "", 1, 0),
        ("grade-proxy", "", 4, 0),
    ]:
        env = os.environ.copy()
        # The tool is independent of debug options inherited from a developer's shell.
        for key in list(env):
            if key.startswith("SP_TEST_") or key in ("SP_LOG", "SP_DUMP"):
                del env[key]
        env.update(SP_TEST_FINISH=filters, SP_TEST_BACKGROUND=str(background))
        if label.startswith("grade"):
            env["SP_TEST_GRADE"]="1"
            env["SP_TEST_GRADE_ADVANCED"]="detail,whitebalance,selective,curves,mixer,wheels"
        movie = root / (label + ".mov")
        args = [str(app), str(root / "beauty.1001.png"), "--export", str(movie),
                "--codec", "prores-4444", "--alpha", "--proxy", str(proxy)]
        subprocess.run(args, env=env, startupinfo=startup, check=True, timeout=60)
        result = subprocess.run([str(ffmpeg), "-v", "error", "-i", str(movie), "-f", "rawvideo",
                                 "-pix_fmt", "rgba64le", "-"], capture_output=True, check=True, timeout=30)
        results[label] = result.stdout
        if len(result.stdout) != width * height * 8 * frames:
            raise AssertionError("Export must contain three full-resolution RGBA frames")
    original, finished, repeat = (results[k] for k in ("original", "finished", "repeat-proxy"))
    frame_bytes = width * height * 8
    assert original[:frame_bytes] == original[frame_bytes:frame_bytes * 2], "Fixture frames must be identical"
    assert original != finished, "Finishing must affect the actual encoded movie"
    assert finished[:frame_bytes] != finished[frame_bytes:frame_bytes * 2], "Source-frame grain must animate"
    assert finished == repeat, "Proxy playback and viewer backgrounds must not change full-resolution exports"
    assert original[6::8] == finished[6::8] and original[7::8] == finished[7::8], "Filters must preserve encoded alpha"
    assert results["fire"] != original, "Defirefly must correct an isolated bright pixel"
    assert results["fire"] == results["fire-preview"], "Defirefly preview must never enter an export"
    assert results["grade"]!=original,"Grade must affect the encoded movie"
    assert results["grade"]==results["grade-proxy"],"Grade must be independent of playback proxy"
    assert results["grade"][6::8]==original[6::8] and results["grade"][7::8]==original[7::8],"Grade must preserve alpha"
    # Output dithering of a 10-bit codec: ProRes 4444 fed with 16-bit frames, a very shallow 16-bit ramp.
    rw, rh = 320, 32
    def ramp_png(alpha_ramp):
        ramp = bytearray()
        for y in range(rh):
            ramp.append(0)
            for x in range(rw):
                ramp.extend(struct.pack(">HHHH", 20000 + x * 2, 20000 + x * 2, 20000 + x * 2, 65535 - (x * 100 if alpha_ramp else 0)))
        return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", rw, rh, 16, 6, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(bytes(ramp))) + chunk(b"IEND", b""))
    for frame in (1001, 1002):
        (root / f"ramp.{frame}.png").write_bytes(ramp_png(False))
        (root / f"alpharamp.{frame}.png").write_bytes(ramp_png(True))
    def clean_env(**extra):
        env = os.environ.copy()
        for key in list(env):
            if key.startswith("SP_TEST_") or key in ("SP_LOG", "SP_DUMP"):
                del env[key]
        env.update(extra)
        return env
    truth_dir = root / "ramp-truth"
    shutil.rmtree(truth_dir, ignore_errors=True)
    subprocess.run([str(app), str(root / "ramp.1001.png"), "--export-images", str(truth_dir), "--image-format", "exr-float"],
                   env=clean_env(), startupinfo=startup, check=True, timeout=60)
    truth = subprocess.run([str(ffmpeg), "-v", "error", "-i", str(truth_dir / "frame.1001.exr"), "-f", "rawvideo", "-pix_fmt", "gbrpf32le", "-"],
                           capture_output=True, check=True, timeout=30).stdout
    green = struct.unpack("<" + "f" * (rw * rh), truth[:rw * rh * 4])
    def ramp_movie(label, codec, source="ramp", **env):
        movie = root / (label + (".mov" if codec.startswith("prores") else ".mp4"))
        movie.unlink(missing_ok=True)
        args = [str(app), str(root / (source + ".1001.png")), "--export", str(movie), "--codec", codec] + (["--alpha"] if codec == "prores-4444" else [])
        subprocess.run(args, env=clean_env(**env), startupinfo=startup, check=True, timeout=60)
        return subprocess.run([str(ffmpeg), "-v", "error", "-i", str(movie), "-f", "rawvideo", "-pix_fmt", "yuva444p10le" if codec == "prores-4444" else "yuv420p", "-"],
                              capture_output=True, check=True, timeout=30).stdout
    def band_error(data):
        luma = struct.unpack("<" + "H" * (rw * rh), data[:rw * rh * 2])
        diffs = [sum(luma[y * rw + x] - (64 + 876 * green[y * rw + x]) for y in range(rh) for x in range(b * 16, b * 16 + 16)) / (16 * rh) for b in range(rw // 16)]
        mean = sum(diffs) / len(diffs)   # a constant offset is the codec's matrix, not banding
        return sum(abs(d - mean) for d in diffs) / len(diffs)
    plain = ramp_movie("ramp-off", "prores-4444")
    dithered = ramp_movie("ramp-tpdf", "prores-4444", SP_TEST_DITHER="tpdf")
    assert band_error(dithered) < band_error(plain) * 0.7, "dither must bring 10-bit block averages closer to the float ramp"
    assert ramp_movie("ramp-tpdf-again", "prores-4444", SP_TEST_DITHER="tpdf") == dithered, "a dithered export must be reproducible"
    def alpha_planes(data):   # yuva444p10le: Y, U, V, A planes of 16-bit samples, per frame
        size = rw * rh * 2
        return [data[k * size * 4 + size * 3:(k + 1) * size * 4] for k in range(len(data) // (size * 4))]
    soft_plain, soft_dithered = ramp_movie("alpharamp-off", "prores-4444", "alpharamp"), ramp_movie("alpharamp-tpdf", "prores-4444", "alpharamp", SP_TEST_DITHER="tpdf")
    assert len(set(alpha_planes(soft_plain)[0])) > 8, "the alpha ramp fixture must really vary"
    assert alpha_planes(soft_dithered) == alpha_planes(soft_plain), "dither must leave the encoded alpha untouched"
    assert dithered[:rw * rh * 2] != plain[:rw * rh * 2], "dither must change the encoded luma"
    assert ramp_movie("ramp-h264", "h264", SP_TEST_DITHER="tpdf") != ramp_movie("ramp-h264-off", "h264"), "8-bit H.264 export must be dithered"
    print("PASS: full-resolution export, output dither (ProRes 10 bit, H.264), animated grain, deterministic repeat, proxy, background exclusion, alpha")


if __name__ == "__main__":
    main()
