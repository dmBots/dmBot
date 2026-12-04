#include "dmc/driver/damiao_bus.hpp"

#include <algorithm>
#include <chrono>
#include <future>
#include <set>
#include <utility>

#include "dmc/core/log.hpp"
#include "dmc/core/time.hpp"

namespace dmc::driver {
namespace {

/// 标记当前线程正处在 RX 回调里，防止在回调中调用会阻塞的参数事务。
thread_local bool t_in_rx = false;

struct RxScope {
    RxScope() { t_in_rx = true; }
    ~RxScope() { t_in_rx = false; }
};


}  // namespace

DamiaoBus::DamiaoBus(transport::ICanTransport& transport, std::uint8_t channel,
                     std::vector<MotorConfig> motors)
    : transport_(transport), channel_(channel) {
    slots_.reserve(motors.size());
    for (auto& config : motors) {
        Slot slot;
        slot.motor = std::make_unique<DamiaoMotor>(std::move(config));
        slots_.push_back(std::move(slot));
    }
}

DamiaoBus::~DamiaoBus() = default;

Status DamiaoBus::initialize() {
    if (initialized_) {
        return Status::error(ErrorCode::State, "bus already initialized");
    }
    if (slots_.empty()) {
        return Status::error(ErrorCode::InvalidArgument,
                             "bus has no motors configured");
    }
    if (channel_ > 3) {
        return Status::error(ErrorCode::InvalidArgument,
                             "channel must be 0..3");
    }

    std::set<std::uint16_t> can_ids;
    std::set<std::uint16_t> master_ids;
    for (std::size_t i = 0; i < slots_.size(); ++i) {
        const MotorConfig& config = slots_[i].motor->config();
        if (config.name.empty()) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "motor name must not be empty");
        }
        if (by_name_.find(config.name) != by_name_.end()) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "duplicate motor name: " + config.name);
        }
        if (config.can_id > (0x7FFu - 0x300u)) {
            return Status::error(
                ErrorCode::InvalidArgument,
                "can_id too large for 11-bit mode offset: " + config.name);
        }
        if (config.master_id == 0x7FF || config.master_id == 0) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "invalid master_id: " + config.name);
        }
        switch (config.mode) {
        case ControlMode::Mit:
        case ControlMode::PosVel:
        case ControlMode::Vel:
        case ControlMode::PosForce:
            break;
        default:
            return Status::error(ErrorCode::InvalidArgument,
                                 "invalid control mode: " + config.name);
        }
        if (!can_ids.insert(config.can_id).second) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "duplicate can_id: " + config.name);
        }
        if (!master_ids.insert(config.master_id).second) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "duplicate master_id: " + config.name);
        }

        by_name_.emplace(config.name, i);
        by_master_id_.emplace(config.master_id, i);
        by_can_id_.emplace(config.can_id, i);
    }

    Status status = transport_.add_rx_handler(
        channel_, [this](const transport::CanFrame& frame) { on_frame(frame); });
    if (!status) {
        return status;
    }

    initialized_ = true;
    return Status::success();
}

void DamiaoBus::on_frame(const transport::CanFrame& frame) {
    RxScope scope;
    rx_frames_.fetch_add(1, std::memory_order_relaxed);

    const auto master = by_master_id_.find(frame.id);

    // 参数应答优先解析。它有强特征：data[2] ∈ {0x33 读, 0x55 写, 0xAA 其它}，
    // 且载荷里带一个已注册的 can_id。而 decode_feedback() 几乎不会失败——
    // dlc ≥ 6 的任意帧都能解出一个"像样"的位置/速度。
    //
    // 所以顺序不能反，也不能按"帧 ID 是不是 master_id"二选一：
    // 实测 DM4310 的参数应答直接回在 master_id 上，先按反馈解析就会把它
    // 当成反馈吞掉，表现为 "parameter write timeout for RID 10"。
    if (auto reply = protocol::decode_param_reply(frame)) {
        if (reply->can_id != 0 &&
            by_can_id_.find(reply->can_id) != by_can_id_.end()) {
            if (!handle_param_reply(*reply)) {
                // 不是当前事务的应答（迟到 / 串包）：丢弃，绝不能当反馈用。
                rx_bad_.fetch_add(1, std::memory_order_relaxed);
            }
            return;
        }
    }

    if (master == by_master_id_.end()) {
        rx_unknown_.fetch_add(1, std::memory_order_relaxed);
        return;
    }

    Slot& slot = slots_[master->second];
    const auto feedback =
        protocol::decode_feedback(frame, slot.motor->limits());
    if (!feedback) {
        rx_bad_.fetch_add(1, std::memory_order_relaxed);
        return;
    }

    slot.motor->update_feedback(*feedback, now_ns());
    rx_feedback_.fetch_add(1, std::memory_order_relaxed);
}

bool DamiaoBus::handle_param_reply(const protocol::ParamReply& reply) {
    std::lock_guard<std::mutex> lock(param_mutex_);
    const auto pending = pending_params_.find(reply.can_id);
    if (pending == pending_params_.end()) {
        return false;
    }
    if (pending->second.rid != reply.rid) {
        // 迟到/串包的其它寄存器应答：丢弃，不完成当前事务。
        return true;
    }

    try {
        pending->second.promise.set_value(Result<std::uint32_t>{reply.raw});
    } catch (const std::future_error&) {
        // 已经完成或已取消，忽略。
    }
    pending_params_.erase(pending);
    param_replies_.fetch_add(1, std::memory_order_relaxed);
    return true;
}

DamiaoMotor* DamiaoBus::find_motor(const std::string& name) const {
    const auto it = by_name_.find(name);
    if (it == by_name_.end()) {
        return nullptr;
    }
    return slots_[it->second].motor.get();
}

const DamiaoBus::Slot* DamiaoBus::find_slot(const std::string& name) const {
    const auto it = by_name_.find(name);
    if (it == by_name_.end()) {
        return nullptr;
    }
    return &slots_[it->second];
}

Status DamiaoBus::ensure_mode(DamiaoMotor& motor, ControlMode mode,
                              std::chrono::milliseconds timeout) {
    const std::uint32_t code = static_cast<std::uint32_t>(code_from_mode(mode));
    Status status =
        write_param(motor.config().name, Reg::CTRL_MODE, code, timeout);
    if (!status) {
        return status;
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(2));

    const Result<std::uint32_t> read =
        read_param(motor.config().name, Reg::CTRL_MODE, timeout);
    if (!read) {
        return read.status;
    }
    if (read.value != code) {
        return Status::error(
            ErrorCode::Protocol,
            "CTRL_MODE readback mismatch for " + motor.config().name +
                ": expected " + std::to_string(code) + ", got " +
                std::to_string(read.value));
    }

    motor.set_mode(mode);
    return Status::success();
}

Status DamiaoBus::control_command(DamiaoMotor& motor, ControlMode mode,
                                  std::uint8_t command) {
    transport::CanFrame frame;
    switch (command) {
    case 0xFC: frame = protocol::encode_enable(motor.config().can_id, mode); break;
    case 0xFD: frame = protocol::encode_disable(motor.config().can_id, mode); break;
    case 0xFE: frame = protocol::encode_set_zero(motor.config().can_id, mode); break;
    default:
        return Status::error(ErrorCode::InvalidArgument,
                             "unsupported control command");
    }
    frame.channel = channel_;

    const Status status = transport_.send(frame);
    tx_frames_.fetch_add(1, std::memory_order_relaxed);
    if (!status) {
        tx_errors_.fetch_add(1, std::memory_order_relaxed);
    }
    return status;
}

Status DamiaoBus::enable_all(std::chrono::milliseconds timeout) {
    if (!initialized_) {
        return Status::error(ErrorCode::State, "bus not initialized");
    }

    for (auto& slot : slots_) {
        Status status =
            ensure_mode(*slot.motor, slot.motor->config().mode, timeout);
        if (!status) {
            return status;
        }
    }

    for (auto& slot : slots_) {
        for (int i = 0; i < 5; ++i) {
            Status status =
                control_command(*slot.motor, slot.motor->mode(), 0xFC);
            if (!status) {
                return status;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    return Status::success();
}

Status DamiaoBus::disable_all() {
    if (!initialized_) {
        return Status::error(ErrorCode::State, "bus not initialized");
    }

    Status first_error = Status::success();
    for (auto& slot : slots_) {
        for (int i = 0; i < 5; ++i) {
            const Status status =
                control_command(*slot.motor, slot.motor->mode(), 0xFD);
            if (!status && first_error.ok()) {
                first_error = status;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    return first_error;
}

Status DamiaoBus::set_mode(const std::string& name, ControlMode mode,
                           std::chrono::milliseconds timeout) {
    DamiaoMotor* motor = find_motor(name);
    if (motor == nullptr) {
        return Status::error(ErrorCode::InvalidArgument,
                             "unknown motor: " + name);
    }
    return ensure_mode(*motor, mode, timeout);
}

Status DamiaoBus::set_zero(const std::string& name) {
    DamiaoMotor* motor = find_motor(name);
    if (motor == nullptr) {
        return Status::error(ErrorCode::InvalidArgument,
                             "unknown motor: " + name);
    }
    return control_command(*motor, motor->mode(), 0xFE);
}

Status DamiaoBus::refresh(const std::string& name) {
    DamiaoMotor* motor = find_motor(name);
    if (motor == nullptr) {
        return Status::error(ErrorCode::InvalidArgument,
                             "unknown motor: " + name);
    }
    transport::CanFrame frame =
        protocol::encode_refresh(motor->config().can_id);
    frame.channel = channel_;
    return transport_.send(frame);
}

Status DamiaoBus::set_command(const std::string& name,
                              const Command& command) {
    const auto it = by_name_.find(name);
    if (it == by_name_.end()) {
        return Status::error(ErrorCode::InvalidArgument,
                             "unknown motor: " + name);
    }
    Slot& slot = slots_[it->second];
    const MotorConfig& config = slot.motor->config();
    const ControlMode mode = slot.motor->mode();

    transport::CanFrame frame;
    switch (mode) {
    case ControlMode::Mit: {
        const auto* value = std::get_if<MitCommand>(&command);
        if (value == nullptr) {
            return Status::error(ErrorCode::State,
                                 "motor " + name + " is in MIT mode");
        }
        frame = protocol::encode_mit(config.can_id, slot.motor->limits(), *value);
        break;
    }
    case ControlMode::PosVel: {
        const auto* value = std::get_if<PosVelCommand>(&command);
        if (value == nullptr) {
            return Status::error(ErrorCode::State,
                                 "motor " + name + " is in pos_vel mode");
        }
        frame = protocol::encode_pos_vel(config.can_id, *value);
        break;
    }
    case ControlMode::Vel: {
        const auto* value = std::get_if<VelCommand>(&command);
        if (value == nullptr) {
            return Status::error(ErrorCode::State,
                                 "motor " + name + " is in vel mode");
        }
        frame = protocol::encode_vel(config.can_id, *value);
        break;
    }
    case ControlMode::PosForce: {
        const auto* value = std::get_if<PosForceCommand>(&command);
        if (value == nullptr) {
            return Status::error(ErrorCode::State,
                                 "motor " + name + " is in pos_force mode");
        }
        frame = protocol::encode_pos_force(config.can_id, *value);
        break;
    }
    default:
        return Status::error(ErrorCode::State, "motor has invalid mode");
    }

    frame.channel = channel_;
    slot.pending = frame;
    slot.pending_valid = true;
    return Status::success();
}

Status DamiaoBus::send() {
    Status first_error = Status::success();
    for (auto& slot : slots_) {
        if (!slot.pending_valid) {
            continue;
        }
        const Status status = transport_.send(slot.pending);
        slot.pending_valid = false;
        tx_frames_.fetch_add(1, std::memory_order_relaxed);
        if (!status) {
            tx_errors_.fetch_add(1, std::memory_order_relaxed);
            if (first_error.ok()) {
                first_error = status;
            }
        }
    }
    return first_error;
}

MotorState DamiaoBus::state(const std::string& name) const {
    const Slot* slot = find_slot(name);
    if (slot == nullptr) {
        MotorState empty;
        return empty;
    }
    return slot->motor->state(now_ns());
}

Result<std::uint32_t> DamiaoBus::read_param(
    const std::string& name, Reg reg, std::chrono::milliseconds timeout) {
    if (t_in_rx) {
        return Status::error(ErrorCode::Reentrant,
                             "read_param() must not be called from RX callback");
    }
    DamiaoMotor* motor = find_motor(name);
    if (motor == nullptr) {
        return Status::error(ErrorCode::InvalidArgument,
                             "unknown motor: " + name);
    }

    const std::uint16_t can_id = motor->config().can_id;
    std::future<Result<std::uint32_t>> future;
    {
        std::lock_guard<std::mutex> lock(param_mutex_);
        if (pending_params_.find(can_id) != pending_params_.end()) {
            return Status::error(ErrorCode::State,
                                 "another parameter transaction is pending for " +
                                     name);
        }
        PendingParam pending;
        pending.rid = reg;
        future = pending.promise.get_future();
        pending_params_.emplace(can_id, std::move(pending));
    }

    transport::CanFrame frame = protocol::encode_read_param(can_id, reg);
    frame.channel = channel_;
    const Status status = transport_.send(frame);
    tx_frames_.fetch_add(1, std::memory_order_relaxed);
    if (!status) {
        tx_errors_.fetch_add(1, std::memory_order_relaxed);
        std::lock_guard<std::mutex> lock(param_mutex_);
        pending_params_.erase(can_id);
        return status;
    }

    if (future.wait_for(timeout) != std::future_status::ready) {
        std::lock_guard<std::mutex> lock(param_mutex_);
        pending_params_.erase(can_id);
        param_timeouts_.fetch_add(1, std::memory_order_relaxed);
        return Status::error(ErrorCode::Timeout,
                             "parameter read timeout for " + name + " RID " +
                                 std::to_string(static_cast<int>(reg)));
    }
    return future.get();
}

Status DamiaoBus::write_param(const std::string& name, Reg reg,
                              std::uint32_t bits,
                              std::chrono::milliseconds timeout) {
    if (t_in_rx) {
        return Status::error(
            ErrorCode::Reentrant,
            "write_param() must not be called from RX callback");
    }
    DamiaoMotor* motor = find_motor(name);
    if (motor == nullptr) {
        return Status::error(ErrorCode::InvalidArgument,
                             "unknown motor: " + name);
    }

    const std::uint16_t can_id = motor->config().can_id;
    std::future<Result<std::uint32_t>> future;
    {
        std::lock_guard<std::mutex> lock(param_mutex_);
        if (pending_params_.find(can_id) != pending_params_.end()) {
            return Status::error(ErrorCode::State,
                                 "another parameter transaction is pending for " +
                                     name);
        }
        PendingParam pending;
        pending.rid = reg;
        future = pending.promise.get_future();
        pending_params_.emplace(can_id, std::move(pending));
    }

    transport::CanFrame frame = protocol::encode_write_param(can_id, reg, bits);
    frame.channel = channel_;
    const Status status = transport_.send(frame);
    tx_frames_.fetch_add(1, std::memory_order_relaxed);
    if (!status) {
        tx_errors_.fetch_add(1, std::memory_order_relaxed);
        std::lock_guard<std::mutex> lock(param_mutex_);
        pending_params_.erase(can_id);
        return status;
    }

    if (future.wait_for(timeout) != std::future_status::ready) {
        std::lock_guard<std::mutex> lock(param_mutex_);
        pending_params_.erase(can_id);
        param_timeouts_.fetch_add(1, std::memory_order_relaxed);
        return Status::error(ErrorCode::Timeout,
                             "parameter write timeout for " + name + " RID " +
                                 std::to_string(static_cast<int>(reg)));
    }

    const Result<std::uint32_t> result = future.get();
    return result.status;
}

BusDiagnostics DamiaoBus::diagnostics() const {
    BusDiagnostics output;
    output.rx_frames = rx_frames_.load(std::memory_order_relaxed);
    output.rx_feedback = rx_feedback_.load(std::memory_order_relaxed);
    output.rx_unknown = rx_unknown_.load(std::memory_order_relaxed);
    output.rx_bad = rx_bad_.load(std::memory_order_relaxed);
    output.tx_frames = tx_frames_.load(std::memory_order_relaxed);
    output.tx_errors = tx_errors_.load(std::memory_order_relaxed);
    output.param_replies = param_replies_.load(std::memory_order_relaxed);
    output.param_timeouts = param_timeouts_.load(std::memory_order_relaxed);
    return output;
}

}  // namespace dmc::driver
