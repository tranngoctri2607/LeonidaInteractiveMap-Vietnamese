#!/usr/bin/env python3
"""Developer-only, offline check of Module 9.2's pinned dependency; never loads a DLL."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import sys

PINNED_BUNDLE_SHA256 = '72b9356a3600ff18dbf337bcb0f2287bb07acc06bc5eeec1a304429afe649284'
PINNED_DLL_SHA256 = '46392d8109bb86ebf2135725b2ad0a5aefc13c855d362841b74a8f68cbeb6db0'
PINNED_LICENSES = {
    'LICENSE': 'fe15bbb2017be99571f485bf0c811f8aab5ea858ab18d776c45d077245838cfb',
    'NOTICE.md': '9abe4bd8b4924e838dd43582a05581760c42d617ac3e5cdd3250afa29f646f8c',
}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def pe_exports(data):
    def u16(offset):
        return struct.unpack_from('<H', data, offset)[0]
    def u32(offset):
        return struct.unpack_from('<I', data, offset)[0]
    require(data[:2] == b'MZ', 'Not a PE file')
    pe = u32(0x3c)
    require(data[pe:pe + 4] == b'PE\0\0', 'Invalid PE signature')
    coff = pe + 4
    require(u16(coff) == 0x8664, 'Not AMD64')
    require(u16(coff + 18) & 0x2000, 'Not a DLL')
    section_count = u16(coff + 2)
    opt_size = u16(coff + 16)
    opt = coff + 20
    require(opt_size >= 120 and u16(opt) == 0x20b, 'Not PE32+')
    require(u32(opt + 108) >= 1, 'Missing data directory')
    export_rva, export_size = struct.unpack_from('<II', data, opt + 112)
    require(export_rva and export_size >= 40, 'Missing export directory')
    sections = []
    for index in range(section_count):
        section = opt + opt_size + index * 40
        vsize, address, raw_size, raw_start = struct.unpack_from('<IIII', data, section + 8)
        sections.append((address, max(vsize, raw_size), raw_size, raw_start))

    def offset(rva, length):
        for address, extent, raw_size, raw_start in sections:
            delta = rva - address
            if 0 <= delta < extent and delta + length <= raw_size:
                off = raw_start + delta
                require(off + length <= len(data), 'RVA outside file')
                return off
        raise ValueError('Unmapped RVA')

    directory = offset(export_rva, 40)
    count = u32(directory + 24)
    require(0 < count <= 65535, 'Invalid named-export count')
    name_table = offset(u32(directory + 32), count * 4)
    names = set()
    for i in range(count):
        start = offset(u32(name_table + i * 4), 1)
        end = data.find(b'\0', start, min(len(data), start + 1024))
        require(end >= 0, 'Unterminated export name')
        names.add(data[start:end].decode('ascii'))
    require(len(names) == count, 'Duplicate export names')
    return names


def verify(root):
    vendor = root / 'third_party' / 'vicehook'
    bundle_data = (vendor / 'vicehook-bundle.json').read_bytes()
    require(digest(bundle_data) == PINNED_BUNDLE_SHA256, 'Pinned local evidence checksum mismatch')
    require((vendor / 'vicehook-bundle.json.sha256').read_text().split()[0] == PINNED_BUNDLE_SHA256, 'Bundle checksum sidecar mismatch')
    bundle = json.loads(bundle_data)
    require(bundle['schema'] == 1 and bundle['version'] == '0.29.2', 'Wrong pinned local evidence')
    info = next(f for f in bundle['files'] if f['path'] == 'bin/ViceHook.dll')
    menu = next(f for f in bundle['files'] if f['path'] == 'bin/ViceMenu.asi')
    manifest = json.loads((root / 'installer' / 'manifest.json').read_bytes())
    dep = manifest['dependency']
    require(manifest['schema'] == 1 and dep['version'] == bundle['version'] and dep['architecture'] == 'x64', 'Unexpected dependency manifest')
    require(dep['release_zip'] == bundle['zip'] and dep['game_builds'] == bundle['game_builds'], 'Manifest release metadata differs from local evidence')
    require(dep['bundle_evidence'] == {'path': 'third_party/vicehook/vicehook-bundle.json', 'sha256': PINNED_BUNDLE_SHA256}, 'Manifest bundle metadata mismatch')
    require(dep['binary'] == {'path': 'third_party/vicehook/ViceHook.dll', 'target_name': 'ViceHook.dll', 'sha256': PINNED_DLL_SHA256, 'size': info['size']}, 'Manifest DLL metadata mismatch')
    require(info['sha256'] == PINNED_DLL_SHA256, 'Upstream DLL metadata mismatch')
    require(dep['vice_menu']['bundled'] is False and dep['vice_menu']['reference_sha256'] == menu['sha256'], 'ViceMenu policy mismatch')
    require(not (vendor / 'ViceMenu.asi').exists(), 'Unexpected ViceMenu payload')
    data = (vendor / 'ViceHook.dll').read_bytes()
    require(len(data) == info['size'] and digest(data) == PINNED_DLL_SHA256, 'DLL size/hash mismatch')
    require(dep['licenses'] == [{'path': f'third_party/vicehook/{name}', 'sha256': checksum} for name, checksum in PINNED_LICENSES.items()], 'Manifest license metadata mismatch')
    for name, checksum in PINNED_LICENSES.items():
        require(digest((vendor / name).read_bytes()) == checksum, f'{name} checksum mismatch')
    source = (root / 'native-overlay' / 'src' / 'vicehook_dyn.cpp').read_text(encoding='utf-8')
    bindings = re.findall(r'loadProc\(mod, "([^"]+)"', source)
    require(bool(bindings) and bindings == dep['observed_native_bindings'], 'Source API bindings changed; review manifest')
    exports = pe_exports(data)
    require(set(bindings) <= exports, 'Missing native bindings: ' + ', '.join(sorted(set(bindings) - exports)))
    print('PASS pinned local evidence, DLL size/SHA-256, original ZIP LICENSE and NOTICE.md')
    print(f'PASS PE32+ AMD64 DLL; {len(bindings)}/{len(bindings)} source bindings found among {len(exports)} named exports')
    print('PASS manifest consistency and ViceMenu exclusion; no DLL execution')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[2])
    try:
        verify(parser.parse_args().root)
    except (ValueError, OSError, KeyError, TypeError, struct.error, StopIteration, IndexError) as exc:
        print(f'FAIL: {exc}', file=sys.stderr)
        sys.exit(1)
