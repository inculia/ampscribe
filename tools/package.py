"""Build a local, allow-listed Windows release archive. No API or Git operations."""
from argparse import ArgumentParser
from hashlib import sha256
from pathlib import Path
import os
import re
import struct
import tempfile
import zipfile


ROOT = Path(__file__).resolve().parents[1]
BUNDLE = 'AmpScribe.vst3/Contents/x86_64-win/AmpScribe.vst3'
NOTICES = ('AmpScribe', 'Barlow', 'DPF', 'EGFxSet', 'FreeType', 'Guitar-TECHS',
           'Noto', 'PlutoVG', 'Pugl', 'dr_libs')
# SHA-256 of the exact header used for the 1.0.0 listening and evaluation runs.
MODEL_SHA256 = 'e10a5112cbba3c5aded99d2c5471b4562ee1523bf043ee8db3b04f516d7952d1'


def version():
    code = (ROOT / 'src/Plugin.cpp').read_text(encoding='utf-8')
    match = re.search(r'd_version\((\d+), *(\d+), *(\d+)\)', code)
    if not match:
        raise ValueError('Cannot determine the product version')
    return '.'.join(match.groups())


def check_tag(tag, ver):
    if tag is not None and tag != 'v' + ver:
        raise ValueError(f'Tag {tag!r} does not match v{ver}')


def check_model(path):
    if not path.is_file() or path.is_symlink() or sha256(path.read_bytes()).hexdigest() != MODEL_SHA256:
        raise ValueError('Missing or changed release coefficients. See docs/release.md')


def collect(ver):
    """List individual files. Never recursively copy a build or working directory."""
    guide = 'AmpScribe-Guide-ja-' + ver
    paths = {BUNDLE: ROOT / 'dist' / BUNDLE,
             guide + '.pdf': ROOT / 'build/docs/pdf' / (guide + '.pdf'),
             guide + '.html': ROOT / 'build/docs' / (guide + '.html')}
    for name in ['LICENSE', 'README.txt', 'CHANGELOG.txt',
                 *('licenses/' + item + '.txt' for item in NOTICES)]:
        paths[name] = ROOT / name
    if set((ROOT / 'licenses').glob('*.txt')) != {ROOT / 'licenses' / (n+'.txt') for n in NOTICES}:
        raise ValueError('Review the list of license notices before packaging')
    sources = {}
    for name, path in paths.items():
        if not path.is_file() or path.is_symlink() or path.resolve() != path:
            raise ValueError(f'Missing or linked input: {path.relative_to(ROOT)}')
        sources[name] = path.read_bytes()
        if not sources[name]:
            raise ValueError(f'Empty input: {name}')
    for name in ('README.txt', 'CHANGELOG.txt'):
        if 'AmpScribe ' + ver not in sources[name].decode('utf-8'):
            raise ValueError(f'Version mismatch: {name}')
    html = sources[guide + '.html'].decode('utf-8')
    if ('AmpScribe <b>' + ver + '</b>' not in html or 'data:audio/' in html.lower()
            or not sources[guide + '.pdf'].startswith(b'%PDF-')):
        raise ValueError('Rebuild the user guide for this version')
    if sources[BUNDLE] != (ROOT / 'AmpScribe.vst3').read_bytes():
        raise ValueError('Bundle and linked module differ. Run sh ./build.sh')
    check_module(sources[BUNDLE])
    return sources


def check_module(binary):
    """Cheap packaging guard. Host tests and a VST3 validator are still necessary."""
    if len(binary) < 64 or not binary.startswith(b'MZ'):
        raise ValueError('Not a PE module')
    pe = struct.unpack_from('<I', binary, 60)[0]
    if (binary[pe:pe+6] != b'PE\0\0\x64\x86' or len(binary) < pe + 26
            or not struct.unpack_from('<H', binary, pe+22)[0] & 0x2000
            or struct.unpack_from('<H', binary, pe+24)[0] != 0x20b):
        raise ValueError('Expect a Windows x86_64 DLL')
    for token in (b'GetPluginFactory\0', b'InitDll\0', b'ExitDll\0', b'AmpScribe\0', b'inculia\0'):
        if token not in binary:
            raise ValueError(f'Missing VST3 marker {token!r}')


def checksum(path):
    return sha256(path.read_bytes()).hexdigest() + '  ' + path.name + '\n'


def verify(path, sources):
    line = checksum(path)
    if path.with_suffix('.zip.sha256').read_bytes() != line.encode('ascii'):
        raise ValueError('SHA-256 file does not match')
    with zipfile.ZipFile(path) as archive:
        names = archive.namelist()
        if sorted(names) != sorted(sources):
            raise ValueError('Unexpected, missing, or duplicate ZIP entries')
        for name, expected in sources.items():
            if archive.read(name) != expected:
                raise ValueError(f'ZIP content differs: {name}')
    print(line.strip())
    print(f'{len(sources)} files checked against the local build and license notices')


def package(directory, filename, sources):
    with tempfile.TemporaryDirectory(dir=directory) as temp:
        path = Path(temp) / filename
        with zipfile.ZipFile(path, 'w') as archive:
            for name, content in sorted(sources.items()):
                entry = zipfile.ZipInfo(name)  # fixed timestamp, no local file metadata
                entry.external_attr = 0o100644 << 16
                archive.writestr(entry, content, compress_type=zipfile.ZIP_DEFLATED,
                                 compresslevel=9)
        sidecar = path.with_suffix('.zip.sha256')
        sidecar.write_bytes(checksum(path).encode('ascii'))
        verify(path, sources)
        path.replace(directory / filename)
        sidecar.replace(directory / sidecar.name)


if __name__ == '__main__':
    parser = ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--check', action='store_true', help='Only verify existing local artifacts')
    mode.add_argument('--preflight', action='store_true', help='Only verify the release tag and model')
    args = parser.parse_args()
    ver = version()
    try:
        check_tag(os.environ.get('RELEASE_TAG'), ver)
        check_model(ROOT / 'src/Network.h')
    except ValueError as error:
        parser.error(str(error))
    if args.preflight:
        print(f'AmpScribe {ver} | release model SHA-256 {MODEL_SHA256}')
        raise SystemExit(0)
    inputs = collect(ver)
    dest = ROOT / 'dist' / 'release' / f'AmpScribe-{ver}-Win64.zip'
    if args.check:
        verify(dest, inputs)
    else:
        dest.parent.mkdir(parents=True, exist_ok=True)
        package(dest.parent, dest.name, inputs)
    print(dest)
