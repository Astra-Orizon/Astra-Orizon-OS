#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
make -C upstream/bearssl tools
# Run explicitly after reviewing a replacement config/ca-bundle.pem.
upstream/bearssl/build/brssl ta config/ca-bundle.pem > src/security/bearssl_roots.h.tmp
mv src/security/bearssl_roots.h.tmp src/security/bearssl_roots.h
