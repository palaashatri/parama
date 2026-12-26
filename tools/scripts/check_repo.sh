#!/usr/bin/env bash
# Checks on the repository itself: the documentation. Kept apart from check.sh so that
# a documentation error or a missing parser never stands between a kernel and its checks.
set -euo pipefail
cd "$(dirname "$0")/../.."
python3 tools/tests/test_check_docs.py
python3 tools/tests/check_docs.py
