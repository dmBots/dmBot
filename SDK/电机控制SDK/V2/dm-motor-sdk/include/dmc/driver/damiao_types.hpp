#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>

namespace dmc::driver {

/// 与达妙选型表/驱动侧枚举一致的型号顺序；下标同时是 limit 表下标。
enum class MotorType : std::uint8_t {
    DM3507 = 0,
    DM4310,
    DM4310_48V,
    DM4340,
    DM4340_48V,
    DM6006,
    DM6248P,
    DM8006,
    DM8009,
    DM10010L,
    DM10010,
    DMH3510,
    DMH6215,
    DMS3519,
    DMG6220,
    Count,
};

inline constexpr std::size_t kMotorTypeCount =
    static_cast<std::size_t>(MotorType::Count);

/// 控制模式：值直接加在 CAN ID 上作为控制帧仲裁 ID。
enum class ControlMode : std::uint16_t {
    Mit = 0x000,
    PosVel = 0x100,
    Vel = 0x200,
    PosForce = 0x300,
};

/// 写入 CTRL_MODE 寄存器（RID=10）用的模式码，1~4。
enum class ModeCode : std::uint8_t {
    Mit = 1,
    PosVel = 2,
    Vel = 3,
    PosForce = 4,
};

enum class Reg : std::uint8_t {
    UV_Value = 0,
    KT_Value = 1,
    OT_Value = 2,
    OC_Value = 3,
    ACC = 4,
    DEC = 5,
    MAX_SPD = 6,
    MST_ID = 7,
    ESC_ID = 8,
    TIMEOUT = 9,
    CTRL_MODE = 10,
    Damp = 11,
    Inertia = 12,
    hw_ver = 13,
    sw_ver = 14,
    SN = 15,
    NPP = 16,
    Rs = 17,
    LS = 18,
    Flux = 19,
    Gr = 20,
    PMAX = 21,
    VMAX = 22,
    TMAX = 23,
    I_BW = 24,
    KP_ASR = 25,
    KI_ASR = 26,
    KP_APR = 27,
    KI_APR = 28,
    OV_Value = 29,
    GREF = 30,
    Deta = 31,
    V_BW = 32,
    IQ_c1 = 33,
    VL_c1 = 34,
    can_br = 35,
    sub_ver = 36,
    u_off = 50,
    v_off = 51,
    k1 = 52,
    k2 = 53,
    m_off = 54,
    dir = 55,
    p_m = 80,
    xout = 81,
};

struct LimitParam {
    float q_max = 12.5f;    ///< 位置量程 rad
    float dq_max = 30.0f;   ///< 速度量程 rad/s
    float tau_max = 10.0f;  ///< 力矩量程 N·m
};

/// 型号默认限幅表，顺序必须与 MotorType 一致。
inline constexpr std::array<LimitParam, kMotorTypeCount> kLimitTable{{
    {12.566f, 50.0f, 5.0f},     // DM3507
    {12.5f, 30.0f, 10.0f},      // DM4310
    {12.5f, 50.0f, 10.0f},      // DM4310_48V
    {12.5f, 10.0f, 28.0f},      // DM4340
    {12.5f, 20.0f, 28.0f},      // DM4340_48V
    {12.5f, 45.0f, 12.0f},      // DM6006
    {12.566f, 20.0f, 120.0f},   // DM6248P
    {12.5f, 45.0f, 20.0f},      // DM8006
    {12.5f, 45.0f, 54.0f},      // DM8009
    {12.5f, 25.0f, 200.0f},     // DM10010L
    {12.5f, 20.0f, 200.0f},     // DM10010
    {12.5f, 280.0f, 1.0f},      // DMH3510
    {12.5f, 45.0f, 10.0f},      // DMH6215
    {12.5f, 2000.0f, 2.0f},     // DMS3519
    {12.5f, 45.0f, 10.0f},      // DMG6220
}};

inline const LimitParam& default_limits(MotorType type) noexcept {
    const auto index = static_cast<std::size_t>(type);
    if (index >= kLimitTable.size()) {
        return kLimitTable[static_cast<std::size_t>(MotorType::DM4310)];
    }
    return kLimitTable[index];
}

inline bool is_uint32_register(Reg reg) noexcept {
    const auto value = static_cast<int>(reg);
    return (value >= 7 && value <= 10) || (value >= 13 && value <= 16) ||
           (value >= 35 && value <= 36);
}

inline std::optional<ControlMode> mode_from_code(std::uint32_t code) noexcept {
    switch (code) {
    case 1: return ControlMode::Mit;
    case 2: return ControlMode::PosVel;
    case 3: return ControlMode::Vel;
    case 4: return ControlMode::PosForce;
    default: return std::nullopt;
    }
}

inline ModeCode code_from_mode(ControlMode mode) noexcept {
    switch (mode) {
    case ControlMode::Mit: return ModeCode::Mit;
    case ControlMode::PosVel: return ModeCode::PosVel;
    case ControlMode::Vel: return ModeCode::Vel;
    case ControlMode::PosForce: return ModeCode::PosForce;
    }
    return ModeCode::Mit;
}

inline const char* to_string(MotorType type) noexcept {
    switch (type) {
    case MotorType::DM3507: return "DM3507";
    case MotorType::DM4310: return "DM4310";
    case MotorType::DM4310_48V: return "DM4310_48V";
    case MotorType::DM4340: return "DM4340";
    case MotorType::DM4340_48V: return "DM4340_48V";
    case MotorType::DM6006: return "DM6006";
    case MotorType::DM6248P: return "DM6248P";
    case MotorType::DM8006: return "DM8006";
    case MotorType::DM8009: return "DM8009";
    case MotorType::DM10010L: return "DM10010L";
    case MotorType::DM10010: return "DM10010";
    case MotorType::DMH3510: return "DMH3510";
    case MotorType::DMH6215: return "DMH6215";
    case MotorType::DMS3519: return "DMS3519";
    case MotorType::DMG6220: return "DMG6220";
    case MotorType::Count: return "Count";
    }
    return "Unknown";
}

inline const char* to_string(ControlMode mode) noexcept {
    switch (mode) {
    case ControlMode::Mit: return "mit";
    case ControlMode::PosVel: return "pos_vel";
    case ControlMode::Vel: return "vel";
    case ControlMode::PosForce: return "pos_force";
    }
    return "unknown";
}

inline std::optional<MotorType> motor_type_from_string(const std::string& name) {
    for (std::size_t i = 0; i < kMotorTypeCount; ++i) {
        const auto type = static_cast<MotorType>(i);
        if (name == to_string(type)) {
            return type;
        }
    }
    return std::nullopt;
}

inline std::optional<ControlMode> control_mode_from_string(const std::string& name) {
    if (name == "mit") return ControlMode::Mit;
    if (name == "pos_vel" || name == "posvel") return ControlMode::PosVel;
    if (name == "vel" || name == "velocity") return ControlMode::Vel;
    if (name == "pos_force" || name == "posforce") return ControlMode::PosForce;
    return std::nullopt;
}

struct MitCommand {
    float kp = 0.0f;
    float kd = 0.0f;
    float position = 0.0f;
    float velocity = 0.0f;
    float torque = 0.0f;
};

struct PosVelCommand {
    float position = 0.0f;
    float velocity = 0.0f;
};

struct VelCommand {
    float velocity = 0.0f;
};

/// 力位混控（模式偏移 0x300）的控制量。
///
/// 线上格式（手册 7.5）：D[0..3] = p_des(float, rad)，
/// D[4..5] = v_des(uint16 小端, rad/s × 100，0~10000)，
/// D[6..7] = i_des(uint16 小端, 电流标幺 × 10000，0~10000)。
///
/// 注意语义：`velocity_limit` 是**限速**、`current_limit` 是**电流限幅**（标幺值，
/// 等于实际电流 ÷ 电机上电串口打印的 Imax），两者都不是目标值；
/// 超范围时由编码层截断到边界。
struct PosForceCommand {
    float position = 0.0f;        ///< p_des，rad
    float velocity_limit = 0.0f;  ///< v_des，rad/s，0~100
    float current_limit = 0.0f;   ///< i_des，电流标幺，0~1.0
};

using Command =
    std::variant<MitCommand, PosVelCommand, VelCommand, PosForceCommand>;

}  // namespace dmc::driver
