#!/usr/bin/env python3
"""Run the real CEF browser against the loopback fixtures and return its result."""

import argparse
from pathlib import Path
import subprocess
import sys

from server import start_fixtures


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path, help="Path to secure_browser_demo")
    args = parser.parse_args()
    command = [str(args.binary.resolve()), "--smoke-test"]
    try:
        with start_fixtures():
            result = subprocess.run(command, timeout=60, check=False)
            if result.returncode < 0:
                print(f"Browser terminated by signal {-result.returncode}.", file=sys.stderr)
                return 1
            return result.returncode
    except (OSError, subprocess.TimeoutExpired) as error:
        print(error, file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
