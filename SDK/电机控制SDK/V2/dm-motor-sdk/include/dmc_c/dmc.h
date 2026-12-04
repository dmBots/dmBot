#pragma once

/*
 * dmc C ABI —— C++ 核心库的对外稳定接口。
 *
 * 设计约定（与 libdmcan 保持一致）：
 *  - 只用 C 类型：不定长字符串一律 const char*（调用期复制，返回期由库持有，
 *    生命周期见各函数注释），结构体全是定长 POD；
 *  - 不透明句柄 dmc_system_t，内部布局不可见，加减实现不破坏 ABI；
 *  - 结构体只允许在**尾部**追加字段，已有字段的顺序与类型不得改动；
 *  - 失败通过返回值（dmc_error_code_t）+ 可选 status 输出表达，库内不抛异常
 *    到边界之外；
 *  - 线程约定和 C++ 版一致：set_command/send 由同一个控制线程调用，
 *    state 可从任意线程调用。
 *
 * Python 绑定（python/dmc）就是这份头文件的 ctypes 镜像；两边的结构体尺寸
 * 通过 dmc_abi_check() 在加载时校验，不配套直接报错。
 */

#include <stddef.h>
#include <stdint.h>

#include "dmc/version.h"

#if defined(_WIN32)
#  if defined(DMC_C_EXPORTS)
#    define DMC_API __declspec(dllexport)
#  else
#    define DMC_API __declspec(dllimport)
#  endif
#else
#  if defined(DMC_C_EXPORTS)
#    define DMC_API __attribute__((visibility("default")))
#  else
#    define DMC_API
#  endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ==========================================================================
 * 常量
 * ========================================================================== */

#define DMC_MOTOR_NAME_MAX 63
#define DMC_STATUS_MESSAGE_MAX 192

/* ==========================================================================
 * 错误码 / 状态
 * ========================================================================== */

typedef enum dmc_error_code_t {
    DMC_OK = 0,
    DMC_ERR_INVALID_ARGUMENT = 1,
    DMC_ERR_NOT_OPEN = 2,
    DMC_ERR_DEVICE_NOT_FOUND = 3,
    DMC_ERR_TIMEOUT = 4,
    DMC_ERR_WOULD_BLOCK = 5,
    DMC_ERR_BUS_OFF = 6,
    DMC_ERR_IO = 7,
    DMC_ERR_UNSUPPORTED = 8,
    DMC_ERR_PROTOCOL = 9,
    DMC_ERR_STATE = 10,
    DMC_ERR_REENTRANT = 11,
    DMC_ERR_INTERNAL = 12
} dmc_error_code_t;

/** 失败详情。message 固定 192 字节，由库写入，调用方不需要释放。 */
typedef struct dmc_status_t {
    int32_t code;
    char message[DMC_STATUS_MESSAGE_MAX];
} dmc_status_t;

/* ==========================================================================
 * 配置枚举
 * ========================================================================== */

typedef enum dmc_backend_t {
    DMC_BACKEND_SOCKETCAN = 0,
    DMC_BACKEND_DMCAN = 1
} dmc_backend_t;

/** 控制模式：数值直接加在 CAN ID 上，见 docs/protocol.md。 */
typedef enum dmc_control_mode_t {
    DMC_MODE_MIT = 0x000,
    DMC_MODE_POS_VEL = 0x100,
    DMC_MODE_VEL = 0x200,
    DMC_MODE_POS_FORCE = 0x300
} dmc_control_mode_t;

/** 型号：数值是限幅表下标，必须与 dmc/driver/damiao_types.hpp 的 MotorType 一致。 */
typedef enum dmc_motor_type_t {
    DMC_MOTOR_DM3507 = 0,
    DMC_MOTOR_DM4310 = 1,
    DMC_MOTOR_DM4310_48V = 2,
    DMC_MOTOR_DM4340 = 3,
    DMC_MOTOR_DM4340_48V = 4,
    DMC_MOTOR_DM6006 = 5,
    DMC_MOTOR_DM6248P = 6,
    DMC_MOTOR_DM8006 = 7,
    DMC_MOTOR_DM8009 = 8,
    DMC_MOTOR_DM10010L = 9,
    DMC_MOTOR_DM10010 = 10,
    DMC_MOTOR_DMH3510 = 11,
    DMC_MOTOR_DMH6215 = 12,
    DMC_MOTOR_DMS3519 = 13,
    DMC_MOTOR_DMG6220 = 14,
    DMC_MOTOR_COUNT = 15
} dmc_motor_type_t;

/** 寄存器地址，必须与 dmc/driver/damiao_types.hpp 的 Reg 一致。 */
typedef enum dmc_reg_t {
    DMC_REG_UV_VALUE = 0,
    DMC_REG_KT_VALUE = 1,
    DMC_REG_OT_VALUE = 2,
    DMC_REG_OC_VALUE = 3,
    DMC_REG_ACC = 4,
    DMC_REG_DEC = 5,
    DMC_REG_MAX_SPD = 6,
    DMC_REG_MST_ID = 7,
    DMC_REG_ESC_ID = 8,
    DMC_REG_TIMEOUT = 9,
    DMC_REG_CTRL_MODE = 10,
    DMC_REG_DAMP = 11,
    DMC_REG_INERTIA = 12,
    DMC_REG_HW_VER = 13,
    DMC_REG_SW_VER = 14,
    DMC_REG_SN = 15,
    DMC_REG_NPP = 16,
    DMC_REG_RS = 17,
    DMC_REG_LS = 18,
    DMC_REG_FLUX = 19,
    DMC_REG_GR = 20,
    DMC_REG_PMAX = 21,
    DMC_REG_VMAX = 22,
    DMC_REG_TMAX = 23,
    DMC_REG_I_BW = 24,
    DMC_REG_KP_ASR = 25,
    DMC_REG_KI_ASR = 26,
    DMC_REG_KP_APR = 27,
    DMC_REG_KI_APR = 28,
    DMC_REG_OV_VALUE = 29,
    DMC_REG_GREF = 30,
    DMC_REG_DETA = 31,
    DMC_REG_V_BW = 32,
    DMC_REG_IQ_C1 = 33,
    DMC_REG_VL_C1 = 34,
    DMC_REG_CAN_BR = 35,
    DMC_REG_SUB_VER = 36,
    DMC_REG_U_OFF = 50,
    DMC_REG_V_OFF = 51,
    DMC_REG_K1 = 52,
    DMC_REG_K2 = 53,
    DMC_REG_M_OFF = 54,
    DMC_REG_DIR = 55,
    DMC_REG_P_M = 80,
    DMC_REG_XOUT = 81
} dmc_reg_t;

/* ==========================================================================
 * 配置描述（调用 dmc_system_create 时按值传入，字符串在调用返回后不再被引用）
 * ========================================================================== */

typedef struct dmc_device_desc_t {
    int32_t backend;               /**< dmc_backend_t */

    /* socketcan */
    const char* interface;         /**< NULL 表示 "can0" */

    /* dmcan */
    const char* serial;            /**< NULL 或 "" 表示第一台在线设备 */
    uint32_t channel_mask;         /**< 0 表示按电机配置自动推导 */

    uint32_t nominal_bitrate;      /**< 0 表示默认 1 Mbps */
    uint32_t data_bitrate;         /**< 0 表示默认 5 Mbps */
    int32_t fd;                    /**< 0/1，忽略其他值 */
    int32_t brs;

    int32_t enable_termination;    /**< 软件 120Ω，会话级 */
    int32_t persist_config;        /**< 是否写入设备 flash */
    int32_t low_latency;
    uint32_t bitrate_settle_ms;
    int32_t rx_priority;
} dmc_device_desc_t;

typedef struct dmc_motor_desc_t {
    int32_t device_index;          /**< 对应 devices 数组下标 */
    int32_t channel;               /**< 该设备上的逻辑通道号 */
    const char* name;              /**< 应用层用的电机名，非空且全系统唯一 */
    int32_t type;                  /**< dmc_motor_type_t */
    int32_t mode;                  /**< dmc_control_mode_t，初始控制模式 */
    uint16_t can_id;
    uint16_t master_id;
    int32_t has_limits;            /**< 0 表示用型号默认限幅 */
    float q_max;
    float dq_max;
    float tau_max;
    uint32_t rx_timeout_ms;        /**< 0 表示默认 20 ms */
} dmc_motor_desc_t;

/* ==========================================================================
 * 命令 / 状态
 * ========================================================================== */

typedef struct dmc_command_t {
    int32_t mode;                  /**< dmc_control_mode_t，决定读哪个联合体成员 */
    union {
        struct {
            float kp, kd, position, velocity, torque;
        } mit;
        struct {
            float position, velocity;
        } pos_vel;
        struct {
            float velocity;
        } vel;
        struct {
            float position;        /**< p_des, rad（力位混控） */
            float velocity_limit;  /**< v_des, rad/s, 0~100 */
            float current_limit;   /**< i_des, 电流标幺, 0~1.0 */
        } pos_force;
    } u;
} dmc_command_t;

typedef struct dmc_motor_state_t {
    float position;
    float velocity;
    float torque;
    uint32_t rx_count;
    uint32_t age_ms;
    uint32_t error;                /**< 电机上报的错误码，0 = 正常 */
    uint64_t timestamp_ns;         /**< 最近一帧反馈的时间戳，0 = 从未收到 */
    int32_t valid;                 /**< 收到过反馈 */
    int32_t online;                /**< 在 rx_timeout_ms 内有反馈 */
} dmc_motor_state_t;

typedef struct dmc_bus_diagnostics_t {
    uint64_t rx_frames;
    uint64_t rx_feedback;
    uint64_t rx_unknown;
    uint64_t rx_bad;
    uint64_t tx_frames;
    uint64_t tx_errors;
    uint64_t param_replies;
    uint64_t param_timeouts;
} dmc_bus_diagnostics_t;

typedef struct dmc_transport_stats_t {
    uint64_t tx_frames;
    uint64_t tx_errors;
    uint64_t rx_frames;
    uint64_t rx_dropped;
    uint64_t bus_errors;
} dmc_transport_stats_t;

/** 不透明系统句柄。 */
typedef struct dmc_system dmc_system_t;

/* ==========================================================================
 * 版本与自检
 * ========================================================================== */

/**
 * 校验 Python/其它语言绑定与库的结构体布局是否一致。
 *
 * 参数全部传 `sizeof()`：不一致返回 0，并在 status 里指出第一个不匹配的项。
 * Python 包在加载库时调用，防止"结构体错位"读到垃圾数据。
 */
DMC_API int32_t dmc_abi_check(size_t status_size, size_t device_desc_size,
                              size_t motor_desc_size, size_t command_size,
                              size_t motor_state_size, size_t bus_diag_size,
                              size_t transport_stats_size,
                              dmc_status_t* status);

/* ==========================================================================
 * 日志
 * ========================================================================== */

/** 0=trace 1=debug 2=info 3=warn 4=error 5=off；默认 info。 */
DMC_API void dmc_set_log_level(int32_t level);
DMC_API int32_t dmc_log_level(void);

/* ==========================================================================
 * 生命周期
 * ========================================================================== */

/**
 * 按描述数组构建系统。成功返回句柄；失败返回 NULL 并填 status。
 *
 * 只做配置校验与对象构建，**不打开设备**——打开发生在 dmc_system_initialize()。
 * 返回的句柄必须用 dmc_system_destroy() 释放。
 */
DMC_API dmc_system_t* dmc_system_create(const dmc_device_desc_t* devices,
                                        size_t device_count,
                                        const dmc_motor_desc_t* motors,
                                        size_t motor_count,
                                        dmc_status_t* status);

/** 关闭设备（若已打开）并释放句柄。传 NULL 安全。 */
DMC_API void dmc_system_destroy(dmc_system_t* system);

/** 打开后端、注册接收。成功后通道已配置好，但电机未使能。 */
DMC_API int32_t dmc_system_initialize(dmc_system_t* system, dmc_status_t* status);

/** 逐台电机写 CTRL_MODE → 回读 → 使能。任一失败会回滚全部使能。 */
DMC_API int32_t dmc_system_enable_all(dmc_system_t* system, dmc_status_t* status);

/** 失能全部电机。可重复调用。 */
DMC_API int32_t dmc_system_disable_all(dmc_system_t* system, dmc_status_t* status);

/** 失能（未失能时）、关闭设备、清空内部状态。可重复调用。 */
DMC_API int32_t dmc_system_shutdown(dmc_system_t* system, dmc_status_t* status);

/* ==========================================================================
 * 控制
 * ========================================================================== */

/** 设置单个电机的目标值；真正上线由 dmc_system_send() 触发。 */
DMC_API int32_t dmc_system_set_command(dmc_system_t* system, const char* motor,
                                       const dmc_command_t* command,
                                       dmc_status_t* status);

/** 把所有待发命令一次性发到总线上。返回第一个错误。 */
DMC_API int32_t dmc_system_send(dmc_system_t* system, dmc_status_t* status);

/** 读取电机状态快照，固定长度，无内存分配。 */
DMC_API int32_t dmc_system_state(const dmc_system_t* system, const char* motor,
                                 dmc_motor_state_t* out, dmc_status_t* status);

/** 是否在线（rx_timeout_ms 内收到过反馈）。 */
DMC_API int32_t dmc_system_is_online(const dmc_system_t* system, const char* motor,
                                     int32_t* out, dmc_status_t* status);

/** 切换控制模式（写 CTRL_MODE 并回读确认），阻塞至多 timeout_ms。 */
DMC_API int32_t dmc_system_set_mode(dmc_system_t* system, const char* motor,
                                    int32_t mode, uint32_t timeout_ms,
                                    dmc_status_t* status);

/** 把当前位置设为零点。 */
DMC_API int32_t dmc_system_set_zero(dmc_system_t* system, const char* motor,
                                    dmc_status_t* status);

/** 请求一次状态刷新（发 0x7FF）。 */
DMC_API int32_t dmc_system_refresh(dmc_system_t* system, const char* motor,
                                   dmc_status_t* status);

/* ==========================================================================
 * 参数
 * ========================================================================== */

/** 读寄存器，阻塞至多 timeout_ms；成功时 *out 为原始位模式。 */
DMC_API int32_t dmc_system_read_param(dmc_system_t* system, const char* motor,
                                      int32_t reg, uint32_t timeout_ms,
                                      uint32_t* out, dmc_status_t* status);

/** 写寄存器（uint32 位模式，浮点寄存器需调用方自行编码）。 */
DMC_API int32_t dmc_system_write_param(dmc_system_t* system, const char* motor,
                                       int32_t reg, uint32_t bits,
                                       uint32_t timeout_ms,
                                       dmc_status_t* status);

/* ==========================================================================
 * 诊断
 * ========================================================================== */

DMC_API size_t dmc_system_motor_count(const dmc_system_t* system);

/** 按下标取电机名；返回的指针在 system 存活期间有效。 */
DMC_API int32_t dmc_system_motor_name(const dmc_system_t* system, size_t index,
                                      const char** out, dmc_status_t* status);

DMC_API size_t dmc_system_transport_count(const dmc_system_t* system);
DMC_API int32_t dmc_system_transport_stats(const dmc_system_t* system,
                                           size_t index,
                                           dmc_transport_stats_t* out,
                                           dmc_status_t* status);

DMC_API size_t dmc_system_bus_count(const dmc_system_t* system);
DMC_API int32_t dmc_system_bus_diagnostics(const dmc_system_t* system,
                                           size_t index,
                                           dmc_bus_diagnostics_t* out,
                                           dmc_status_t* status);

#ifdef __cplusplus
}  /* extern "C" */
#endif
