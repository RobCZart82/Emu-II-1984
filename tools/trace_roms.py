#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Run a bounded offline Z80 trace with a verified local main/scanner pair."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from inspect_inputs import load_rom_pair


def run_repeatable(command, pair, output):
    """Publish one CSV only after two successful, byte-identical runs."""
    with tempfile.TemporaryFile() as first, tempfile.TemporaryFile() as second:
        for target in (first, second):
            result = subprocess.run(command, input=pair, stdout=target, timeout=10)
            if result.returncode:
                return result.returncode
            target.seek(0)
        if not first.read(1):
            raise ValueError('empty ROM trace')
        first.seek(0)
        while True:
            chunk = first.read(65536)
            if chunk != second.read(65536):
                raise ValueError('ROM traces differ')
            if not chunk:
                break
        first.seek(0)
        shutil.copyfileobj(first, output)
        return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--runner', required=True, type=Path, help='built z80_rom_trace executable')
    parser.add_argument('--main-rom', required=True, type=Path)
    parser.add_argument('--scanner-rom', required=True, type=Path)
    parser.add_argument('--max-steps', type=int, default=256,
                        help='step limit per CPU (1–1000000, default: 256)')
    parser.add_argument('--verify-repeat', action='store_true',
                        help='compare two runs byte for byte before emitting CSV')
    args = parser.parse_args()
    if not 1 <= args.max_steps <= 1000000:
        parser.error('--max-steps must be between 1 and 1000000')
    try:
        (main_rom, _), (scanner_rom, _) = load_rom_pair(args.main_rom, args.scanner_rom)
        command = [str(args.runner.resolve()), '--max-steps', str(args.max_steps)]
        pair = main_rom + scanner_rom
        if args.verify_repeat:
            return run_repeatable(command, pair, sys.stdout.buffer)
        return subprocess.run(command, input=pair, timeout=10).returncode
    except (OSError, ValueError, subprocess.TimeoutExpired) as error:
        print(str(error), file=sys.stderr)
        return 1


if __name__ == '__main__':
    sys.exit(main())
