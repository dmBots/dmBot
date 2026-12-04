#pragma once

/*
 * dmc 版本号：全仓唯一真源。
 *
 * 规则（与 libdmcan 的做法一致）：
 *  - 库、头文件、C ABI、Python 包都从这里取版本，不要另写一份；
 *  - CMake 在 configure 阶段解析本文件得到 project(VERSION)；
 *  - 头文件版本与运行时库版本在校验点比对，不配套要明确报错，不能静默错位。
 */

#include <stdint.h>

#define DMC_VERSION_MAJOR 2
#define DMC_VERSION_MINOR 0
#define DMC_VERSION_PATCH 0

#define DMC_VERSION_INT                                  \
    ((uint32_t)(((uint32_t)DMC_VERSION_MAJOR << 16) |    \
                ((uint32_t)DMC_VERSION_MINOR << 8) |     \
                ((uint32_t)DMC_VERSION_PATCH)))
#define DMC_VERSION_STRING "2.0.0"

#ifdef __cplusplus
extern "C" {
#endif

/** 运行时库版本字符串，形如 "0.1.0"。 */
const char* dmc_version_string(void);

/**
 * 校验"编译用的头"与"运行时的库"是否配套。
 *
 * 用法：`dmc_check_version(DMC_VERSION_INT)`。
 * 主版本必须相同，次版本不得低于头文件版本；不配套返回 0，并可通过
 * `dmc_version_string()` 打印实际库版本。
 */
int dmc_check_version(uint32_t header_version);

#ifdef __cplusplus
}
#endif
