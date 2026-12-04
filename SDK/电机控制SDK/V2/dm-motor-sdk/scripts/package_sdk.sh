#!/usr/bin/env bash
# 生成 dm-motor-sdk 二进制包（host 或 aarch64 交叉编译）。
#
# Host:
#   ./scripts/package_sdk.sh
#
# aarch64:
#   AARCH64_CROSS_ROOT=/opt/aarch64-cross \
#   DMC_TARGET_ARCH=aarch64 ./scripts/package_sdk.sh
#
# 可选：
#   BUILD_DIR=build-release-aarch64
#   DMC_BUILD_TESTS=OFF
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${ROOT}"

VERSION="$(sed -n 's/^project(dm_motor_sdk VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt | head -1)"
if [[ -z "${VERSION}" ]]; then
    # CMake parses version from include/dmc/version.h; fall back to the header.
    VERSION="$(sed -n 's/.*DMC_VERSION_STRING "\([0-9.]*\)".*/\1/p' \
        include/dmc/version.h | head -1)"
fi
ARCH="${DMC_TARGET_ARCH:-$(uname -m)}"
BUILD_DIR="${BUILD_DIR:-build-release-${ARCH}}"
PKG="dm-motor-sdk-${VERSION}-linux-${ARCH}"
SRC="dm-motor-sdk-${VERSION}-src"

CMAKE_ARGS=(
    -DCMAKE_BUILD_TYPE=Release
    -DDMC_WITH_SOCKETCAN=ON
    -DDMC_WITH_DMCAN=ON
)

if [[ "${ARCH}" == "aarch64" ]]; then
    : "${AARCH64_CROSS_ROOT:?set AARCH64_CROSS_ROOT to the extracted aarch64 toolchain root}"
    export LD_LIBRARY_PATH="${AARCH64_CROSS_ROOT}/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
    CMAKE_ARGS+=(
        -DCMAKE_TOOLCHAIN_FILE="${ROOT}/cmake/toolchain-aarch64-linux-gnu.cmake"
        -DDMC_BUILD_TESTS="${DMC_BUILD_TESTS:-OFF}"
    )
else
    CMAKE_ARGS+=(-DDMC_BUILD_TESTS="${DMC_BUILD_TESTS:-ON}")
fi

echo "== package: ${PKG} =="
cmake -S "${ROOT}" -B "${ROOT}/${BUILD_DIR}" "${CMAKE_ARGS[@]}"
cmake --build "${ROOT}/${BUILD_DIR}" -j"$(nproc)"

if [[ "${DMC_BUILD_TESTS:-ON}" == "ON" && "${ARCH}" != "aarch64" ]]; then
    ctest --test-dir "${ROOT}/${BUILD_DIR}" --output-on-failure
fi

STAGE_ROOT="${ROOT}/release/stage"
STAGE="${STAGE_ROOT}/${PKG}"
rm -rf "${STAGE}"
mkdir -p "${STAGE}"
cmake --install "${ROOT}/${BUILD_DIR}" --prefix "${STAGE}" >/dev/null

# Python wheel is pure Python; build it on the host for every architecture.
mkdir -p "${STAGE}/share/python"
python3 -m pip wheel --no-build-isolation --no-deps \
    -w "${STAGE}/share/python" "${ROOT}/python" >/dev/null

mkdir -p "${ROOT}/release"
cp "${STAGE}"/share/python/*.whl "${ROOT}/release/" 2>/dev/null || true
tar -C "${STAGE_ROOT}" -czf "${ROOT}/release/${PKG}.tar.gz" "${PKG}"

tar --exclude='./.git' \
    --exclude='./build*' \
    --exclude='./release' \
    --exclude='./SDK_V2.0' \
    --exclude='./dm-device-sdk' \
    --exclude='./motor-sdk' \
    --exclude='./motor-control-routine' \
    --exclude='./.vscode' \
    --exclude='./python/build' \
    --exclude='./python/dist' \
    --exclude='*/*.egg-info' \
    --exclude='*/__pycache__' \
    --exclude='*.pyc' \
    --transform "s,^\\./,${SRC}/," \
    -C "${ROOT}" -czf "${ROOT}/release/${SRC}.tar.gz" .

(
    cd "${ROOT}/release"
    shopt -s nullglob
    files=(*.tar.gz *.whl)
    sha256sum "${files[@]}" > SHA256SUMS
)

echo
echo "== release =="
ls -lh "${ROOT}/release"
echo
echo "== sha256 =="
cat "${ROOT}/release/SHA256SUMS"
