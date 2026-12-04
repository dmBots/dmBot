#!/usr/bin/env bash
# 生成 dm-motor-public 交付包：
#   - 以已安装的 dm-motor-sdk 前缀为底座
#   - 叠加 C++/Python demo 二进制 + 源码 + Python wheel
#   - 输出 tar.gz + SHA256SUMS
#
# 用法：
#   DMC_PREFIX=/opt/dmc ./scripts/package_examples.sh
#   DMC_PREFIX=release/stage/dm-motor-sdk-<ver>-linux-x86_64 \
#       ./scripts/package_examples.sh
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${ROOT}"

VERSION="$(sed -n 's/^project(dm_motor_public VERSION \([0-9.]*\).*/\1/p' examples/CMakeLists.txt | head -1)"
if [[ -z "${VERSION}" ]]; then
    echo "cannot parse project version from CMakeLists.txt" >&2
    exit 1
fi
ARCH="${DMC_TARGET_ARCH:-$(uname -m)}"
PKG="dm-motor-public-${VERSION}-linux-${ARCH}"
SRC="dm-motor-public-${VERSION}-src"

if [[ "${ARCH}" == "aarch64" && -n "${AARCH64_CROSS_ROOT:-}" ]]; then
    export LD_LIBRARY_PATH="${AARCH64_CROSS_ROOT}/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
fi

SDK_PREFIX="${DMC_PREFIX:-}"
if [[ -z "${SDK_PREFIX}" ]]; then
    for candidate in "${ROOT}"/release/stage/dm-motor-sdk-*-linux-*; do
        if [[ -f "${candidate}/lib/libdmc.so" ]]; then
            SDK_PREFIX="${candidate}"
            break
        fi
    done
fi
if [[ -z "${SDK_PREFIX}" || ! -f "${SDK_PREFIX}/lib/libdmc.so" ]]; then
    echo "DMC_PREFIX must point to an installed dm-motor-sdk prefix (lib/libdmc.so)" >&2
    echo "example: DMC_PREFIX=/opt/dmc $0" >&2
    exit 1
fi
SDK_PREFIX="$(cd "${SDK_PREFIX}" && pwd)"

echo "== package: ${PKG} =="
echo "== sdk prefix: ${SDK_PREFIX} =="

BUILD_DIR="${BUILD_DIR:-${ROOT}/build-examples-${ARCH}}"
CMAKE_ARGS=(
    -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_PREFIX_PATH="${SDK_PREFIX}"
)
if [[ -n "${DMC_TOOLCHAIN_FILE:-}" ]]; then
    CMAKE_ARGS+=("-DCMAKE_TOOLCHAIN_FILE=${DMC_TOOLCHAIN_FILE}")
fi
if [[ -n "${DMC_CMAKE_ARGS:-}" ]]; then
    read -r -a _extra <<< "${DMC_CMAKE_ARGS}"
    CMAKE_ARGS+=("${_extra[@]}")
fi
rm -rf "${BUILD_DIR}"
cmake -S "${ROOT}/examples" -B "${BUILD_DIR}" "${CMAKE_ARGS[@]}"
cmake --build "${BUILD_DIR}" -j"$(nproc)"

mkdir -p "${ROOT}/release"
STAGE_ROOT="${ROOT}/release/stage"
STAGE="${STAGE_ROOT}/${PKG}"
rm -rf "${STAGE}" "${ROOT}/release/${PKG}.tar.gz"
mkdir -p "${STAGE}"

# 1) SDK 的公开头文件/库/CMake config/工具/文档
cp -a "${SDK_PREFIX}/." "${STAGE}/"

# 2) demo 二进制 + 源码 + Python 脚本
cmake --install "${BUILD_DIR}" --prefix "${STAGE}" >/dev/null

# 3) Python wheel：优先用环境变量指定的；否则复用包内/兄弟 SDK 的；再否则现场构建
mkdir -p "${STAGE}/share/python"
if [[ -n "${DMC_WHEEL:-}" ]]; then
    cp "${DMC_WHEEL}" "${STAGE}/share/python/"
elif ! compgen -G "${STAGE}/share/python/*.whl" >/dev/null; then
    if compgen -G "${ROOT}/release/*.whl" >/dev/null; then
        cp "${ROOT}"/release/*.whl "${STAGE}/share/python/"
    elif [[ -d "${ROOT}/python" ]]; then
        python3 -m pip wheel --no-build-isolation --no-deps \
            -w "${STAGE}/share/python" "${ROOT}/python" >/dev/null
    else
        echo "warning: no dmc_sdk wheel found; Python demo needs PYTHONPATH to dmc package" >&2
    fi
fi

# 4) 包根目录的 Python 一键运行入口
cat > "${STAGE}/run_python_demo.sh" <<'EOF'
#!/usr/bin/env bash
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
exec "${HERE}/share/examples/python/run_demo.sh" "$@"
EOF
chmod +x "${STAGE}/run_python_demo.sh"

# 5) 包说明
cat > "${STAGE}/README.txt" <<EOF
dm-motor-public ${VERSION} (${ARCH})
====================================

C++ demo:
  ./bin/velocity_tracking --check
  ./bin/mit_sine_tracking --check

Python demo:
  ./run_python_demo.sh --check
  ./run_python_demo.sh --demo velocity --backend dmcan --sn <SN> --target 0
  ./run_python_demo.sh --demo mit --backend dmcan --sn <SN> --amplitude 0.3

源码:
  share/examples/cpp/
  share/examples/python/

SDK 文档:
  share/doc/dm-motor-sdk/
  share/doc/dm-motor-public/

License:
  LICENSE
  THIRD_PARTY_NOTICES.md
EOF

# 6) 打包
mkdir -p "${ROOT}/release"
tar -C "${STAGE_ROOT}" -czf "${ROOT}/release/${PKG}.tar.gz" "${PKG}"
tar --exclude='./build*' \
    --exclude='./release' \
    --exclude='*/__pycache__' \
    --exclude='*.pyc' \
    --transform "s,^\\./,${SRC}/," \
    -C "${ROOT}/examples" -czf "${ROOT}/release/${SRC}.tar.gz" .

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
