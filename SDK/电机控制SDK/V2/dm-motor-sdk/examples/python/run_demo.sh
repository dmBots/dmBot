#!/usr/bin/env bash
# 一键运行 Python demo。打包后会自动找同目录的 libdmc.so / share/python；
# 在源码树里可以用 DMC_LIBRARY_PATH 指向已构建或已安装的 libdmc.so。
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# 打包后：<pkg>/share/examples/python；源码树：<repo>/examples/python
PACKAGE_ROOT="$(cd "${HERE}/../../.." 2>/dev/null && pwd || true)"
SOURCE_ROOT="$(cd "${HERE}/../.." 2>/dev/null && pwd || true)"

if [[ -z "${DMC_LIBRARY_PATH:-}" ]]; then
    if [[ -n "${PACKAGE_ROOT}" && -f "${PACKAGE_ROOT}/lib/libdmc.so" ]]; then
        export DMC_LIBRARY_PATH="${PACKAGE_ROOT}/lib/libdmc.so"
    elif [[ -n "${SOURCE_ROOT}" && -f "${SOURCE_ROOT}/build-release/libdmc.so" ]]; then
        export DMC_LIBRARY_PATH="${SOURCE_ROOT}/build-release/libdmc.so"
    elif [[ -n "${SOURCE_ROOT}" && -f "${SOURCE_ROOT}/build/libdmc.so" ]]; then
        export DMC_LIBRARY_PATH="${SOURCE_ROOT}/build/libdmc.so"
    fi
fi

# 始终把包内/源码树里的 dmc 放在最前面，同时保留用户已有的 PYTHONPATH（例如 ROS）。
if [[ -n "${PACKAGE_ROOT}" && -d "${PACKAGE_ROOT}/share/python/dmc" ]]; then
    export PYTHONPATH="${PACKAGE_ROOT}/share/python${PYTHONPATH:+:${PYTHONPATH}}"
elif [[ -n "${SOURCE_ROOT}" && -d "${SOURCE_ROOT}/python/dmc" ]]; then
    export PYTHONPATH="${SOURCE_ROOT}/python${PYTHONPATH:+:${PYTHONPATH}}"
fi

DEMO="velocity"
ARGS=()
while [[ $# -gt 0 ]]; do
    case "$1" in
        --demo)
            if [[ $# -lt 2 ]]; then
                echo "--demo needs a value: velocity|mit" >&2
                exit 2
            fi
            DEMO="$2"
            shift 2
            ;;
        *)
            ARGS+=("$1")
            shift
            ;;
    esac
done

case "${DEMO}" in
    velocity) SCRIPT="velocity_tracking.py" ;;
    mit) SCRIPT="mit_sine_tracking.py" ;;
    *)
        echo "unknown demo: ${DEMO} (expected velocity|mit)" >&2
        exit 2
        ;;
esac

if [[ -z "${DMC_LIBRARY_PATH:-}" ]]; then
    echo "hint: set DMC_LIBRARY_PATH=/path/to/libdmc.so" >&2
fi

exec python3 "${HERE}/${SCRIPT}" "${ARGS[@]}"
