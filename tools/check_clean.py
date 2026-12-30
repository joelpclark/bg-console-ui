"""Refuse staged files that contain Beamdog's material.

Compares what is staged with the game files kept outside this repo. Set their folders once per clone:
    git config --add bg.reference "<folder>"
A file is refused if it is identical to a reference file, or if it shares RUN or more meaningful lines in a row
with a reference text file.
"""
import hashlib
import os
import subprocess
import sys

RUN = 4
TEXT = ('.menu', '.lua', '.glsl', '.c', '.h', '.txt')
TOO_BIG = 64 * 1024 * 1024


def git(*args):
    return subprocess.run(('git',) + args, capture_output=True).stdout


def lines(data):
    """Meaningful lines only: spacing is ignored, and so are braces and very short lines."""
    out = []
    for line in data.decode('utf-8', 'replace').splitlines():
        line = ''.join(line.split()).lower()
        if len(line) >= 8:
            out.append(line)
    return out


def runs(data):
    kept = lines(data)
    return {tuple(kept[i:i + RUN]) for i in range(len(kept) - RUN + 1)}


def main():
    folders = [f for f in git('config', '--get-all', 'bg.reference').decode().splitlines() if f]
    missing = [f for f in folders if not os.path.isdir(f)]
    if not folders or missing:
        print('check_clean: reference folders not set or missing:', missing or 'none set (git config --add bg.reference <folder>)')
        return 1
    staged = [p for p in git('diff', '--cached', '--name-only', '--diff-filter=ACMR', '-z').decode().split('\0') if p]
    files = {p: git('show', ':' + p) for p in staged}
    sizes = {len(d) for d in files.values()}
    hashes = {hashlib.sha256(d).digest(): p for p, d in files.items() if d}
    wanted = {p: runs(d) for p, d in files.items() if b'\0' not in d}
    bad = []
    for folder in folders:
        for root, _, names in os.walk(folder):
            for name in names:
                path = os.path.join(root, name)
                size = os.path.getsize(path)
                text = name.lower().endswith(TEXT)
                if size > TOO_BIG or not (text or size in sizes):
                    continue
                with open(path, 'rb') as f:
                    data = f.read()
                same = hashes.get(hashlib.sha256(data).digest())
                if same:
                    bad.append(f'{same} is identical to {name}')
                if text:
                    theirs = runs(data)
                    for p, ours in wanted.items():
                        shared = ours & theirs
                        if shared and p != same:
                            bad.append(f'{p} shares lines with {name}, for example: {next(iter(shared))[0][:80]}')
    for line in sorted(set(bad)):
        print('check_clean:', line)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
