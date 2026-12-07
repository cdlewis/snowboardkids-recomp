#!/usr/bin/env python3
"""Generate all regional native backends from user-supplied ROMs."""
from pathlib import Path
import hashlib
import os
import subprocess

root = Path(__file__).resolve().parents[1]
suffix = '.exe' if os.name == 'nt' else ''
roms = {}
for region in ('us', 'jp', 'pal'):
    stem = 'snowboardkids' + ('.' + region if region != 'us' else '')
    roms[region] = (root / (stem + '.z64')).read_bytes()
    expected = (root / 'lib/sk1-decomp' / (stem + '.sha1')).read_text().split()[0]
    if hashlib.sha1(roms[region]).hexdigest() != expected:
        raise SystemExit(f'{stem}.z64 does not match the supported original ROM.')
# Each regional audio blob must match the shared aspMain backend exactly.
for region, offset in (('jp', 0xB1390), ('pal', 0xB1A70)):
    if roms['us'][0xB1AA0:0xB28C0] != roms[region][offset:offset + 0xE20]:
        raise SystemExit(f'{region} audio microcode differs; generate a regional RSP backend.')
for region in ('us', 'jp', 'pal'):
    subprocess.run([str(root / ('N64Recomp' + suffix)), f'{region}.toml'], cwd=root, check=True)
subprocess.run([str(root / ('RSPRecomp' + suffix)), 'aspMain.us.toml'], cwd=root, check=True)
