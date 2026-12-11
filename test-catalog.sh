#!/bin/sh
set -eu
cd "$(dirname "$0")"
mkdir -p build
xcrun swiftc -module-cache-path build/module-cache -O src/FirmwareCatalog.swift tests/test_catalog.swift -o build/test-catalog
python3 tests/test_catalog_consistency.py
python3 tests/test_release_metadata.py
build/test-catalog
