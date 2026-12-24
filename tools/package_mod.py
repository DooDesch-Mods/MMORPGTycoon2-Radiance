"""Pack the built plugin and its public documents into dist/. package_mod.py [--tag vX.Y.Z]"""
from pathlib import Path
import argparse
import hashlib
import json
import re
import zipfile

ROOT = Path(__file__).resolve().parents[1]
PREFIX = 'mods/doodesch.radiance/'
FILES = ('mod.json', 'README.md', 'CHANGELOG.md', 'LICENSE.md', 'THIRD_PARTY_NOTICES.md',
         'licenses/MT2Framework-LICENSE', 'licenses/nlohmann-json-LICENSE.MIT')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--tag', help='the release tag, which must name the version of mod.json')
    tag = parser.parse_args().tag
    version = json.loads((ROOT / 'mod.json').read_text(encoding='utf-8'))['version']
    if tag and tag != f'v{version}':
        raise SystemExit(f'error: tag {tag} does not name version {version}')
    notes = re.search(rf'^## {re.escape(version)}\n(.*?)(?=^## |\Z)', (ROOT / 'CHANGELOG.md').read_text(encoding='utf-8'), re.M | re.S)
    if not notes:
        raise SystemExit(f'error: CHANGELOG.md has no section for {version}')
    sources = {name: ROOT / name for name in FILES}
    sources['MT2Radiance.dll'] = ROOT / 'build/package/doodesch.radiance/MT2Radiance.dll'
    missing = [name for name, source in sources.items() if not source.is_file()]
    if missing:
        raise SystemExit('error: missing ' + ', '.join(missing))
    output = ROOT / 'dist' / f'MT2Radiance-{version}-windows-x64.zip'
    output.parent.mkdir(exist_ok=True)
    with zipfile.ZipFile(output, 'w', zipfile.ZIP_DEFLATED) as archive:
        for name, source in sources.items():
            data = source.read_bytes()
            if name == 'README.md':
                # The picture and its caption stay in the repository.
                data = re.sub(rb'!\[[^\]]*\]\([^)]*\)\r?\n\r?\n[^\r\n]*\r?\n\r?\n', b'', data)
            archive.writestr(PREFIX + name, data)
    digest = hashlib.sha256(output.read_bytes()).hexdigest()
    (output.parent / 'SHA256SUMS.txt').write_text(f'{digest}  {output.name}\n', encoding='utf-8', newline='\n')
    (output.parent / 'notes.md').write_text(notes.group(1).strip() + '\n', encoding='utf-8', newline='\n')
    print(f'info: {output} {output.stat().st_size} bytes sha256 {digest}')


if __name__ == '__main__':
    main()
