#!/usr/bin/env python3
"""The game's movies in a codec Windows 11 still has, in work/movies/.

DATA/WOFIP/*.pop are .avi files: Indeo 5 pictures (640x480, 25 a second) and plain PCM sound.
Windows 11 has no Indeo any more, so the original game shows no movies there either. This
writes each one again with ffmpeg as Motion JPEG, which Windows' own DirectShow plays; the
sound is copied. The user's files stay as they are: the host opens the new one in place of
the old (host.c, shim_MultiByteToWideChar).

    py -3 tools/movies.py [--out DIR]       # finished ones are skipped
"""
import argparse
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)


def one(job):
    src, dst = job
    if os.path.exists(dst) and os.path.getmtime(dst) >= os.path.getmtime(src):
        return os.path.basename(dst), 'there already'
    tmp = dst + '.part'
    r = subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', src, '-c:v', 'mjpeg', '-q:v', '3',
                        '-pix_fmt', 'yuvj422p', '-c:a', 'copy', '-f', 'avi', tmp],
                       capture_output=True, text=True)
    if r.returncode:
        if os.path.exists(tmp):
            os.remove(tmp)
        return os.path.basename(dst), 'FAILED: ' + r.stderr.strip()[-300:]
    os.replace(tmp, dst)
    return os.path.basename(dst), '%.0f MB' % (os.path.getsize(dst) / 1e6)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--game', default=os.path.join(ROOT, 'game'))
    ap.add_argument('--out', default=os.path.join(ROOT, 'work', 'movies'))
    a = ap.parse_args()
    src = os.path.join(a.game, 'DATA', 'WOFIP')
    os.makedirs(a.out, exist_ok=True)
    jobs = [(os.path.join(src, f), os.path.join(a.out, f)) for f in sorted(os.listdir(src)) if f.lower().endswith('.pop')]
    bad = 0
    with ThreadPoolExecutor(max(1, (os.cpu_count() or 4) // 4)) as ex:
        for name, msg in ex.map(one, jobs):
            print('%-14s %s' % (name, msg), flush=True)
            bad += msg.startswith('FAILED')
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
