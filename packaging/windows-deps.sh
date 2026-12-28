#!/usr/bin/env bash
set -euo pipefail

# MSYS2 does not ship libsecp256k1. Keep this one dependency static.
curl -fsSL --retry 3 https://codeload.github.com/bitcoin-core/secp256k1/tar.gz/refs/tags/v0.6.0 -o secp.tar.gz
echo '785bb98e7d6705c51c8dfa8ac3af6aa2ccfa3774714d51c0b9e28fac1146e9f1  secp.tar.gz' | sha256sum -c -
tar xf secp.tar.gz
cmake -G Ninja -S secp256k1-0.6.0 -B secp-build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$(cygpath -m "$MINGW_PREFIX")" -DBUILD_SHARED_LIBS=OFF \
  -DSECP256K1_ENABLE_MODULE_RECOVERY=ON -DSECP256K1_BUILD_BENCHMARK=OFF -DSECP256K1_BUILD_TESTS=OFF -DSECP256K1_BUILD_EXHAUSTIVE_TESTS=OFF
cmake --build secp-build --target install
