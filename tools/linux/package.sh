#!/bin/sh
# Builds the Linux packages (.deb and .rpm) in a Docker container on an old distribution, so they
# install on it and on everything newer (the program needs the glibc it was built with, or newer).
#   tools/linux/package.sh [image]       (default ubuntu:22.04: Debian 12+, Ubuntu 22.04+, Mint 21+)
# Output: build/pkg/cgcalc_<version>_<arch>.deb and cgcalc-<version>-1.<arch>.rpm
set -e
IMAGE=${1:-ubuntu:22.04}
TAG=cgcalc-build:$(echo "$IMAGE" | tr ':/' '--')
ROOT=$(cd "$(dirname "$0")/../.." && pwd)

# The build image (made once): compiler, cmake, the -dev packages, dpkg-dev and rpm
if ! docker image inspect "$TAG" >/dev/null 2>&1; then
  printf 'FROM %s\nRUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \\\n  g++ make cmake pkg-config dpkg-dev file rpm libcairo2-dev libpango1.0-dev libx11-dev && rm -rf /var/lib/apt/lists/*\n' "$IMAGE" |
    docker build -t "$TAG" -
fi

docker run --rm -u "$(id -u):$(id -g)" -v "$ROOT:/src" -w /src "$TAG" sh -c '
  set -e
  rm -rf build/pkg
  cmake -S . -B build/pkg -DCMAKE_BUILD_TYPE=Release >/dev/null
  cmake --build build/pkg -j "$(nproc)"
  cd build/pkg && HOME=/tmp cpack --config CPackConfig.cmake
  ls -l *.deb *.rpm 2>/dev/null'
