"""Where in a new recording the scene of an old clip starts.

findcut.py <new.mp4> <old clip.mp4> <expected start s> [--old-ss S --old-t T] [--span 10] [--ffmpeg PATH]

The old clip's frames (from --old-ss for --old-t seconds, default all) are compared, as 48x27 grey pictures at 10 per second, with the
new recording's from <expected start> - span to + span; the offset with the smallest mean difference is refined at 60 per second over
the clip's first two seconds. Prints the start in the new recording, the mean difference there (0-255) and the next best offset 0.5 s away.
"""
import argparse
import os
import subprocess

import numpy as np

FF = os.environ.get("FFMPEG", "ffmpeg")
W, H = 48, 27


def grey(path, ss, t, fps, ffmpeg):
    cmd = [ffmpeg, "-v", "error", "-ss", f"{max(ss, 0):.3f}", "-t", f"{t:.3f}", "-i", path, "-an",
           "-vf", f"fps={fps},scale={W}:{H}:flags=area,format=gray", "-f", "rawvideo", "-"]
    raw = subprocess.run(cmd, capture_output=True, stdin=subprocess.DEVNULL).stdout
    return np.frombuffer(raw, np.uint8).reshape(-1, H, W).astype(np.float32)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("new")
    ap.add_argument("old")
    ap.add_argument("expected", type=float)
    ap.add_argument("--old-ss", type=float, default=0)
    ap.add_argument("--old-t", type=float, default=None)
    ap.add_argument("--span", type=float, default=10)
    ap.add_argument("--ffmpeg", default=FF)
    a = ap.parse_args()
    old_len = a.old_t
    if old_len is None:
        info = subprocess.run([a.ffmpeg, "-hide_banner", "-i", a.old], capture_output=True, text=True).stderr
        h, m, s = info.split("Duration: ")[1].split(",")[0].split(":")
        old_len = int(h) * 3600 + int(m) * 60 + float(s) - a.old_ss
    old = grey(a.old, a.old_ss, old_len, 10, a.ffmpeg)
    lo = a.expected - a.span
    new = grey(a.new, lo, old_len + 2 * a.span, 10, a.ffmpeg)
    n = len(old)
    scores = [(float(np.abs(new[k:k + n] - old).mean()), k) for k in range(0, len(new) - n + 1)]
    best = min(scores)
    rough = lo + best[1] / 10
    far = min(s for s, k in scores if abs(k - best[1]) >= 5)
    # refine: 60 per second over the first two seconds of the old clip
    fine_old = grey(a.old, a.old_ss, 2, 60, a.ffmpeg)
    fine_new = grey(a.new, rough - 0.5, 3.0, 60, a.ffmpeg)
    m = len(fine_old)
    fine = [(float(np.abs(fine_new[k:k + m] - fine_old).mean()), k) for k in range(0, len(fine_new) - m + 1)]
    f = min(fine)
    start = rough - 0.5 + f[1] / 60
    print(f"start {start:.3f} s in {a.new} (rough {rough:.2f}, whole-clip difference {best[0]:.2f}, fine {f[0]:.2f}, "
          f"best 0.5 s or more away {far:.2f})")


if __name__ == "__main__":
    main()
