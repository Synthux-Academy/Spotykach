#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build
"${CXX:-c++}" -std=c++17 -include stddef.h -fsanitize=address,undefined -fno-sanitize-recover=all \
    -Itests/drift -Isrc tests/drift/direction.cpp src/core/vox.cpp src/core/buffer.cpp \
    src/core/hann.cpp src/core/adenv.cpp src/ui/mvalue.cpp -o build/test-drift
build/test-drift
