#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

#include "dmc/core/status.hpp"
#include "dmc/transport/can_frame.hpp"
#include "dmc/transport/transport_config.hpp"

namespace dmc::transport {

struct TransportInfo {
    Backend backend = Backend::SocketCan;
    std::string name;
    int channel_count = 0;
    bool supports_fd = false;
};

struct TransportError {
    ErrorCode code = ErrorCode::Io;
    std::uint8_t channel = 0;
    std::uint32_t native_code = 0;
    std::string message;
};

struct TransportStats {
    std::uint64_t tx_frames = 0;
    std::uint64_t tx_errors = 0;
    std::uint64_t rx_frames = 0;
    std::uint64_t rx_dropped = 0;
    std::uint64_t bus_errors = 0;
};

/// 一条物理访问路径（socketcan 一个接口；dmcan 一台设备）。
///
/// 线程与生命周期约定：
///  - send() 可从任意线程调用；
///  - RX 回调在传输层自有线程上同步执行，回调内不要阻塞、不要打印、不要 close；
///  - add_rx_handler() 必须在 open() 之前完成，运行期不可变；
///  - close() 返回后保证不再有回调；clear_rx_handlers() 在 close() 之后调用。
class ICanTransport {
public:
    using RxHandler = std::function<void(const CanFrame&)>;
    using ErrorHandler = std::function<void(const TransportError&)>;

    virtual ~ICanTransport() = default;

    virtual Status open() = 0;
    virtual void close() noexcept = 0;
    virtual bool is_open() const noexcept = 0;

    /// open() 之前返回 0；open() 之后返回实际可用通道数。
    virtual int channel_count() const noexcept = 0;

    virtual Status send(const CanFrame& frame) = 0;

    virtual Status send_batch(const CanFrame* frames, std::size_t count) {
        for (std::size_t i = 0; i < count; ++i) {
            Status st = send(frames[i]);
            if (!st) {
                return st;
            }
        }
        return Status::success();
    }

    virtual Status add_rx_handler(std::uint8_t channel, RxHandler handler) = 0;
    virtual void clear_rx_handlers() noexcept = 0;
    virtual void set_error_handler(ErrorHandler handler) = 0;

    virtual TransportInfo info() const = 0;
    virtual TransportStats stats() const noexcept = 0;
};

}  // namespace dmc::transport
