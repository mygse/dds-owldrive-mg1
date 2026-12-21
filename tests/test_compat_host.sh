#!/bin/bash
# Host test of the installer's compatibility check (build/deploy/compat_check.py) against a simulated car.
A="$(cd "$(dirname "$0")/.." && pwd)"
python3 "$A/tests/mock/test_compat_check.py" 2>&1
