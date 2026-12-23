"""Install the optional local DLL, backing up files and preserving INI encoding."""
import argparse
from datetime import datetime
import hashlib
import json
from pathlib import Path
import re
import shutil


def configure(raw, quality, algorithm='cunny', diagnostics=None, direct_output=None):
    if algorithm not in ('cunny', 'linear', 'nearest') or quality not in ('fast', 'balanced'):
        raise ValueError('Unsupported scaling algorithm or quality')
    if raw.startswith((b'\xff\xfe', b'\xfe\xff')) or b'\x00' in raw:
        raise ValueError('This client requires an ANSI/UTF-8 INI, not UTF-16')
    newline = b'\r\n' if b'\r\n' in raw else b'\n'
    lines = raw.splitlines(keepends=True)
    section = re.compile(rb'^\s*\[([^\]]+)\]')
    starts = [i for i, line in enumerate(lines) if (m := section.match(line)) and m[1].strip().lower() == b'upscaling']
    if len(starts) > 1:
        raise ValueError('Multiple [upscaling] sections; resolve before deployment')
    settings = {b'enabled': b'true', b'algorithm': algorithm.encode('ascii'), b'quality': quality.encode('ascii')}
    if diagnostics is not None:
        settings[b'diagnostics'] = b'true' if diagnostics else b'false'
    if direct_output is not None:
        settings[b'direct_output'] = b'true' if direct_output else b'false'
    entries = [key+b'='+value+newline for key, value in settings.items()]
    if not starts:
        return raw + (b'' if not raw or raw.endswith(b'\n') else newline) + newline + b'[upscaling]'+newline+b''.join(entries)
    start = starts[0]
    end = next((i for i in range(start+1, len(lines)) if section.match(lines[i])), len(lines))
    changed = re.compile(rb'^\s*(' + b'|'.join(settings) + rb')\s*=', re.I)
    retained = [line for line in lines[start+1:end] if not changed.match(line)]
    header = lines[start] if lines[start].endswith(b'\n') else lines[start]+newline
    return b''.join(lines[:start]+[header]+entries+retained+lines[end:])


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--client', type=Path, required=True)
    parser.add_argument('--quality', choices=['fast', 'balanced'], default='balanced')
    parser.add_argument('--algorithm', choices=['cunny', 'linear', 'nearest'], default='cunny')
    parser.add_argument('--module-only', action='store_true', help='Keep the accepted ijl15.dll; update only the scaling DLL')
    parser.add_argument('--diagnostics', action='store_true', default=None, help='Enable continuous five-second timing reports')
    parser.add_argument('--direct-output', action='store_true', default=None)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    client = args.client.resolve(strict=True)
    config = client/'config.ini'
    if not (client/'SilverMoonMS.exe').is_file() or not config.is_file():
        raise SystemExit('Expected an existing SilverMoon client directory')
    if (client/'d3d8.dll').exists():
        raise SystemExit('An application-local d3d8.dll conflicts with this client; remove that wrapper first')
    binaries = {'SilverMoonUpscale.dll': root/'out/neural/SilverMoonUpscale.dll',
                'ijl15.dll': root/'out/window-scaling/ijl15.dll'}
    if args.module_only:
        del binaries['ijl15.dll']
    for name, source in binaries.items():
        binary = source.read_bytes()
        pe = int.from_bytes(binary[60:64], 'little')
        if binary[:2] != b'MZ' or binary[pe:pe+4] != b'PE\0\0' or binary[pe+4:pe+6] != b'\x4c\x01':
            raise SystemExit(f'Expected a built x86 PE DLL: {name}')
        if (client/name).exists():
            with (client/name).open('r+b'):  # Check locks without changing bytes.
                pass
    original = config.read_bytes()
    updated = configure(original, args.quality, args.algorithm, args.diagnostics, args.direct_output)
    backup = client/'upscaling-backups'/datetime.now().strftime('%Y%m%d-%H%M%S-%f')
    backup.mkdir(parents=True)
    shutil.copy2(config, backup/'config.ini')
    for name in binaries:
        if (client/name).exists():
            shutil.copy2(client/name, backup/name)
    manifest = {'client': str(client), 'installed_sha256': {name: sha(source) for name,source in binaries.items()},
                'config_before_sha256': sha(config), 'source_directory': str(root), 'quality': args.quality,
                'algorithm': args.algorithm, 'module_only': args.module_only, 'direct_output': args.direct_output}
    notices = client/'upscaling-licenses'
    notices.mkdir(exist_ok=True)
    for source, target in [('LICENSE','SilverMoonMS-AGPL-3.0.txt'), ('third_party/d3d8to9/LICENSE.md','d3d8to9-BSD-2-Clause.txt'),
                           ('third_party/cunny/LICENSE','CuNNy-LGPL-3.0.txt'), ('third_party/cunny/COPYING','CuNNy-GPL-3.0.txt'),
                           ('third_party/README.md','THIRD-PARTY.md')]:
        shutil.copy2(root/source, notices/target)
    shutil.copy2(root/'docs/built-in-upscaling.md', notices/'USAGE.md')
    # Do not overwrite an INI changed by a running client during the backup step.
    if config.read_bytes() != original:
        raise SystemExit('Config changed during deployment; backup saved, retry after the game exits')
    replaced = []
    try:
        for name, source in binaries.items():
            replaced.append(name)
            shutil.copy2(source, client/name)
            if sha(client/name) != manifest['installed_sha256'][name]:
                raise RuntimeError(f'Installed DLL hash mismatch: {name}')
        config.write_bytes(updated)
    except (OSError, RuntimeError):
        # A loaded DLL is normally locked. Restore any completed earlier copy.
        for name in reversed(replaced):
            if (backup/name).exists():
                shutil.copy2(backup/name, client/name)
            else:
                (client/name).unlink()
        if config.read_bytes() != original:
            config.write_bytes(original)
        raise
    manifest['config_after_sha256'] = sha(config)
    (backup/'manifest.json').write_text(json.dumps(manifest, indent=2), encoding='utf-8')
    for name in binaries:
        print('Installed:', client/name, 'SHA256:', sha(client/name))
    print('Backup:', backup)
    print('Source:', root)
    print('Restart the client to load. To disable: [upscaling] enabled=false, then restart.')


if __name__ == '__main__':
    main()
