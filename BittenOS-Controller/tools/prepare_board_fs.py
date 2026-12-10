"""Build the filesystem for a USB flash on top of what is on the mask now.

A USB filesystem flash replaces everything on it. This takes the image read back off the mask and
makes a folder to build from that is the repo's web pages plus the mask's own state:

  - settings: config.json and configCRC.txt exactly as they are on the mask
  - faces: exactly the mask's set. A face deleted on the mask stays deleted, a face added on the
    mask is kept, and a face changed on the mask keeps the mask's version (--repo-face NAME to
    take the repo's on purpose)
  - screen.json: the repo's, unless the one on the mask was edited in the designer (it matches
    no version ever committed), in which case the mask's is kept (--new-screen to replace it)
  - any other file only the mask has is kept

Nothing in the repo is touched, so there is no git checkout to forget afterwards.

    python -m esptool --port COMx --baud 460800 read-flash 0x610000 0x3E0000 board_fs.bin
    python tools/prepare_board_fs.py board_fs.bin --out <dir>
    (PowerShell) $env:PLATFORMIO_DATA_DIR = '<dir>'; python -m platformio run -t buildfs
    python tools/prepare_board_fs.py board_fs.bin --out <dir> --verify .pio/build/esp32-s3/littlefs.bin
    python -m esptool --port COMx --baud 460800 write-flash 0x610000 .pio/build/esp32-s3/littlefs.bin

--verify mounts the built image and checks every setting and face in it against the mask's,
byte for byte. Don't flash an image that fails it.
"""
import argparse
import binascii
import json
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(HERE)
DATA = os.path.join(PROJECT, 'data')
BLOCK = 4096
SETTINGS = ('config.json', 'configCRC.txt')
DROP = ('webver.txt',)          # says which release the web pages are; these pages are the repo's


def mount(path):
    raw = open(path, 'rb').read()
    if len(raw) < BLOCK * 16:
        sys.exit('%s is far too small to be the filesystem - did the read finish?' % path)
    if not any(raw):
        sys.exit('%s is all zeros, so the read failed. Do not build from it.' % path)
    from littlefs import LittleFS
    fs = LittleFS(block_size=BLOCK, block_count=len(raw) // BLOCK, mount=False)
    fs.context.buffer = bytearray(raw)
    try:
        fs.mount()
    except Exception as e:
        sys.exit('%s would not mount (%s). Read it again.' % (path, e))
    return fs


def files(fs):
    """Every file on the image as {path: bytes}, paths like 'anims/boop.json'."""
    out = {}
    for root, dirs, names in fs.walk('/'):
        for n in names:
            p = (root.rstrip('/') + '/' + n).lstrip('/')
            with fs.open('/' + p, 'rb') as f:
                out[p] = f.read()
    return out


def repo_files():
    out = {}
    for root, dirs, names in os.walk(DATA):
        for n in names:
            full = os.path.join(root, n)
            out[os.path.relpath(full, DATA).replace(os.sep, '/')] = open(full, 'rb').read()
    return out


def committed_screens():
    """Every version of data/screen.json ever committed: a mask copy matching one is not custom."""
    rel = 'BittenOS-Controller/data/screen.json'
    try:
        revs = subprocess.run(['git', 'log', '--format=%H', '--', ':/' + rel], cwd=PROJECT,
                              capture_output=True, text=True, check=True).stdout.split()
    except Exception:
        return None
    seen = []
    for r in revs:
        b = subprocess.run(['git', 'show', '%s:%s' % (r, rel)], cwd=PROJECT, capture_output=True).stdout
        seen.append(b.replace(b'\r\n', b'\n'))
    return seen


def crc_ok(cfg_text, crc_text):
    """The check the firmware makes at boot (genCRC-auto.py computes it the same way)."""
    data = cfg_text.replace('\n', '').replace(' ', '')
    try:
        return binascii.crc32(data.encode()) == int(crc_text.strip())
    except ValueError:
        return False


def plan(board, repo, args):
    """What goes in the build: {path: bytes}, plus the lines that explain it."""
    out, notes, warn = {}, [], []
    # web pages and everything else from the repo, but no faces and no settings
    for p, b in repo.items():
        if p.startswith('anims/') or p in SETTINGS:
            continue
        out[p] = b

    # settings, verbatim
    for p in SETTINGS:
        if p not in board:
            sys.exit('%s is not on the mask image. Not building: it would flash the repo defaults.' % p)
        out[p] = board[p]
    cfg_text = board['config.json'].decode('utf-8')
    try:
        cfg = json.loads(cfg_text)
    except ValueError as e:
        sys.exit('config.json on the mask is not valid JSON (%s). Not building.' % e)
    if crc_ok(cfg_text, board['configCRC.txt'].decode()):
        notes.append('settings: config.json + configCRC.txt from the mask (CRC matches)')
    else:
        warn.append("the mask's config.json and configCRC.txt don't match, so the mask has been running "
                    "on its built-in defaults. Kept as they are; check the settings after flashing.")

    # faces: exactly the mask's set
    bf = {p for p in board if p.startswith('anims/')}
    rf = {p for p in repo if p.startswith('anims/')}
    take_repo = {'anims/' + (n if n.endswith('.json') else n + '.json') for n in args.repo_face}
    for p in sorted(bf):
        name = p[6:]
        if p not in rf:
            out[p] = board[p]; notes.append('face %-16s only on the mask: kept' % name)
        elif board[p].replace(b'\r\n', b'\n') == repo[p].replace(b'\r\n', b'\n'):
            out[p] = repo[p]
        elif p in take_repo:
            out[p] = repo[p]; notes.append("face %-16s changed on the mask: replaced by the repo's (--repo-face)" % name)
        else:
            out[p] = board[p]; notes.append("face %-16s changed on the mask: the mask's version kept" % name)
    for p in sorted(rf - bf):
        notes.append('face %-16s not on the mask (deleted there): left off' % p[6:])
    for n in take_repo - bf:
        warn.append('--repo-face %s: that face is not on the mask, so it was left off' % n[6:])
    faces = sorted(p[6:] for p in bf)

    # screen layout
    if 'screen.json' in board:
        mine = board['screen.json'].replace(b'\r\n', b'\n')
        known = committed_screens()
        if args.new_screen:
            notes.append("screen.json: the repo's (--new-screen)")
        elif known is None:
            out['screen.json'] = board['screen.json']
            warn.append("couldn't read git history, so the mask's screen.json was kept. --new-screen to replace it.")
        elif mine in known:
            notes.append("screen.json: the repo's (the mask had an unedited committed layout)")
        else:
            out['screen.json'] = board['screen.json']
            warn.append("screen.json on the mask was edited in the designer: kept it. "
                        "--new-screen replaces it with the repo's new layout.")

    # anything else only the mask has
    for p in sorted(board):
        if p in out or p.startswith('anims/') or p in SETTINGS or p == 'screen.json':
            continue
        if p in DROP or p.endswith('.part'):
            notes.append('%s: not carried over' % p)
            continue
        if p not in repo:
            out[p] = board[p]; notes.append('%s: only on the mask, kept' % p)

    # settings that name a face which won't be there
    names = set(f[:-5] for f in faces) | set(faces)
    def walk(v, key=''):
        if isinstance(v, dict):
            for k, x in v.items(): walk(x, k)
        elif isinstance(v, list):
            for x in v: walk(x, key)
        elif isinstance(v, str) and v.endswith('.json') and v not in names:
            warn.append('setting %s points at %s, which is not among the faces' % (key, v))
    walk(cfg)
    return out, faces, cfg, notes, warn


def main():
    ap = argparse.ArgumentParser(description="Build folder for a filesystem flash, from the mask's own state")
    ap.add_argument('image', help='the .bin read back from 0x610000')
    ap.add_argument('--out', required=True, help='folder to build from (emptied first)')
    ap.add_argument('--repo-face', action='append', default=[], metavar='NAME',
                    help="take the repo's version of a face the mask has a changed copy of")
    ap.add_argument('--new-screen', action='store_true', help="the repo's screen.json even if the mask's was edited")
    ap.add_argument('--verify', metavar='BUILT_BIN', help='check a built image against the mask image')
    args = ap.parse_args()

    board = files(mount(args.image))
    out, faces, cfg, notes, warn = plan(board, repo_files(), args)

    if args.verify:
        built = files(mount(args.verify))
        bad = []
        for p, b in out.items():
            if built.get(p) != b:
                bad.append('%s differs or is missing' % p)
        for p in built:
            if p not in out:
                bad.append('%s is in the image but should not be' % p)
        for p in SETTINGS:
            if built.get(p) != board[p]:
                bad.append("%s is not byte for byte the mask's" % p)
        if bad:
            print('VERIFY FAILED - do not flash this image:'); [print('  ' + x) for x in bad]
            sys.exit(1)
        print('verify ok: %d files; settings byte for byte the mask\'s; faces: %s' % (len(built), ', '.join(faces)))
        return

    if os.path.isdir(args.out):
        shutil.rmtree(args.out)
    for p, b in out.items():
        full = os.path.join(args.out, *p.split('/'))
        os.makedirs(os.path.dirname(full), exist_ok=True)
        open(full, 'wb').write(b)
    # a copy of everything on the mask, kept next to the build, in case anything is ever needed back
    bk = args.out.rstrip('/\\') + '_mask_backup'
    if os.path.isdir(bk):
        shutil.rmtree(bk)
    for p, b in board.items():
        full = os.path.join(bk, *p.split('/'))
        os.makedirs(os.path.dirname(full), exist_ok=True)
        open(full, 'wb').write(b)

    print('mask image %s: %d files' % (args.image, len(board)))
    for k in ('wifiName', 'bVisor', 'boopCount', 'boopEna', 'speechEna', 'oledEna', 'rmtMac'):
        if k in cfg:
            print('  %-12s %s' % (k, cfg[k]))
    print('faces going on (%d): %s' % (len(faces), ', '.join(faces)))
    for n in notes:
        print('  ' + n)
    for w in warn:
        print('  WARNING: ' + w)
    print('wrote %s (%d files); full copy of the mask in %s' % (args.out, len(out), bk))


if __name__ == '__main__':
    main()
