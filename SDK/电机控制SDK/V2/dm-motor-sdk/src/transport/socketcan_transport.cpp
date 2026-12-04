#include "dmc/transport/transport.hpp"

#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <exception>
#include <memory>
#include <thread>

#include "dmc/core/log.hpp"
#include "dmc/transport/transport_config.hpp"

#if defined(__linux__)
#include <linux/can.h>
#include <linux/can/error.h>
#include <linux/can/raw.h>
#include <net/if.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace dmc::transport::detail {
std::unique_ptr<ICanTransport> make_socketcan_transport(
    const TransportConfig& config, Status* status);
}

#if defined(__linux__)
namespace dmc::transport {
namespace {

class SocketCanTransport final : public ICanTransport {
public:
    explicit SocketCanTransport(TransportConfig config)
        : config_(std::move(config)) {}

    ~SocketCanTransport() override { close(); }

    Status open() override {
        if (is_open()) {
            return Status::error(ErrorCode::State, "socketcan already open");
        }
        if (config_.interface.empty()) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "socketcan interface is empty");
        }

        // RX 线程在 poll() 之后用 read() 排空队列。socket 必须是非阻塞的：
        // 否则队列读空的那一次 read() 会永久阻塞，close() 写 eventfd 也叫不醒
        // RX 线程，join() 随之死锁（表现为 shutdown 卡住）。
        fd_ = ::socket(PF_CAN, SOCK_RAW | SOCK_CLOEXEC | SOCK_NONBLOCK, CAN_RAW);
        if (fd_ < 0) {
            return io_error("socket(PF_CAN) failed");
        }

        int enable_fd = 1;
        if (::setsockopt(fd_, SOL_CAN_RAW, CAN_RAW_FD_FRAMES, &enable_fd,
                         sizeof(enable_fd)) != 0) {
            if (config_.fd) {
                cleanup_fd();
                return Status::error(
                    ErrorCode::Unsupported,
                    "CAN_RAW_FD_FRAMES is not supported by this kernel");
            }
        }

        can_err_mask_t err_mask = CAN_ERR_MASK;
        (void)::setsockopt(fd_, SOL_CAN_RAW, CAN_RAW_ERR_FILTER, &err_mask,
                           sizeof(err_mask));

        ifreq ifr{};
        std::strncpy(ifr.ifr_name, config_.interface.c_str(), IFNAMSIZ - 1);
        if (::ioctl(fd_, SIOCGIFINDEX, &ifr) != 0) {
            const Status status = io_error(
                "interface not found: " + config_.interface +
                " (create/up it with: ip link set " + config_.interface +
                " up type can bitrate 1000000 dbitrate 5000000 fd on)");
            cleanup_fd();
            return status;
        }

        sockaddr_can address{};
        address.can_family = AF_CAN;
        address.can_ifindex = ifr.ifr_ifindex;
        if (::bind(fd_, reinterpret_cast<sockaddr*>(&address),
                   sizeof(address)) != 0) {
            const Status status = io_error("bind(" + config_.interface + ") failed");
            cleanup_fd();
            return status;
        }

        wake_fd_ = ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
        if (wake_fd_ < 0) {
            const Status status = io_error("eventfd() failed");
            cleanup_fd();
            return status;
        }

        running_.store(true, std::memory_order_relaxed);
        try {
            rx_thread_ = std::thread(&SocketCanTransport::rx_loop, this);
        } catch (const std::exception& error) {
            running_.store(false, std::memory_order_relaxed);
            cleanup_fd();
            return Status::error(ErrorCode::Internal,
                                 std::string("cannot start RX thread: ") +
                                     error.what());
        }

        open_ = true;
        return Status::success();
    }

    void close() noexcept override {
        running_.store(false, std::memory_order_relaxed);
        if (wake_fd_ >= 0) {
            const std::uint64_t one = 1;
            (void)::write(wake_fd_, &one, sizeof(one));
        }
        if (rx_thread_.joinable()) {
            try {
                rx_thread_.join();
            } catch (...) {
            }
        }
        cleanup_fd();
        open_ = false;
    }

    bool is_open() const noexcept override { return open_; }

    int channel_count() const noexcept override { return 1; }

    Status send(const CanFrame& frame) override {
        if (!open_) {
            return Status::error(ErrorCode::NotOpen, "socketcan not open");
        }
        if (frame.dlc > CanFrame::kMaxData) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "dlc exceeds 64 bytes");
        }

        if (config_.fd) {
            canfd_frame raw{};
            raw.can_id = frame.id;
            if (frame.extended) raw.can_id |= CAN_EFF_FLAG;
            if (frame.rtr) raw.can_id |= CAN_RTR_FLAG;
            raw.len = frame.dlc;
            raw.flags = config_.brs ? CANFD_BRS : 0;
            std::memcpy(raw.data, frame.data.data(), frame.dlc);
            return write_frame(&raw, CANFD_MTU);
        }

        if (frame.dlc > 8) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "classic CAN payload exceeds 8 bytes");
        }
        can_frame raw{};
        raw.can_id = frame.id;
        if (frame.extended) raw.can_id |= CAN_EFF_FLAG;
        if (frame.rtr) raw.can_id |= CAN_RTR_FLAG;
        raw.can_dlc = frame.dlc;
        std::memcpy(raw.data, frame.data.data(), frame.dlc);
        return write_frame(&raw, CAN_MTU);
    }

    Status add_rx_handler(std::uint8_t channel, RxHandler handler) override {
        if (open_) {
            return Status::error(ErrorCode::State,
                                 "add_rx_handler must be called before open()");
        }
        if (channel != 0) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "socketcan supports channel 0 only");
        }
        handler_ = std::move(handler);
        return Status::success();
    }

    void clear_rx_handlers() noexcept override { handler_ = nullptr; }

    void set_error_handler(ErrorHandler handler) override {
        error_handler_ = std::move(handler);
    }

    TransportInfo info() const override {
        TransportInfo output;
        output.backend = Backend::SocketCan;
        output.name = "socketcan:" + config_.interface;
        output.channel_count = 1;
        output.supports_fd = true;
        return output;
    }

    TransportStats stats() const noexcept override {
        TransportStats output;
        output.tx_frames = tx_frames_.load(std::memory_order_relaxed);
        output.tx_errors = tx_errors_.load(std::memory_order_relaxed);
        output.rx_frames = rx_frames_.load(std::memory_order_relaxed);
        output.rx_dropped = rx_dropped_.load(std::memory_order_relaxed);
        output.bus_errors = bus_errors_.load(std::memory_order_relaxed);
        return output;
    }

private:
    Status io_error(const std::string& what) const {
        return Status::error(ErrorCode::Io,
                             what + ": " + std::string(std::strerror(errno)));
    }

    void cleanup_fd() noexcept {
        if (fd_ >= 0) {
            ::close(fd_);
            fd_ = -1;
        }
        if (wake_fd_ >= 0) {
            ::close(wake_fd_);
            wake_fd_ = -1;
        }
    }

    Status write_frame(const void* data, std::size_t length) {
        for (int attempt = 0; attempt < 2; ++attempt) {
            const ssize_t written = ::write(fd_, data, length);
            if (written == static_cast<ssize_t>(length)) {
                tx_frames_.fetch_add(1, std::memory_order_relaxed);
                return Status::success();
            }
            if (written < 0 && errno == EINTR) {
                --attempt;
                continue;
            }
            if (written < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                pollfd pfd{};
                pfd.fd = fd_;
                pfd.events = POLLOUT;
                (void)::poll(&pfd, 1, 2);
                continue;
            }
            tx_errors_.fetch_add(1, std::memory_order_relaxed);
            return io_error("socketcan write failed");
        }
        tx_errors_.fetch_add(1, std::memory_order_relaxed);
        return Status::error(ErrorCode::WouldBlock,
                             "socketcan TX buffer is full");
    }

    void rx_loop() noexcept {
        if (config_.rx_priority > 0) {
            sched_param param{};
            param.sched_priority = config_.rx_priority;
            if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &param) != 0) {
                log::warn("socketcan RX SCHED_FIFO request failed");
            }
        }

        std::array<std::uint8_t, CANFD_MTU> buffer{};
        while (running_.load(std::memory_order_relaxed)) {
            pollfd fds[2]{};
            fds[0].fd = fd_;
            fds[0].events = POLLIN;
            fds[1].fd = wake_fd_;
            fds[1].events = POLLIN;

            const int ready = ::poll(fds, 2, 100);
            if (ready < 0) {
                if (errno == EINTR) continue;
                report_error(ErrorCode::Io, errno, "socketcan poll failed");
                break;
            }
            if (ready == 0) continue;
            if ((fds[1].revents & POLLIN) != 0) {
                std::uint64_t value = 0;
                (void)::read(wake_fd_, &value, sizeof(value));
                break;
            }
            if ((fds[0].revents & POLLIN) == 0) {
                continue;
            }

            for (;;) {
                const ssize_t length = ::read(fd_, buffer.data(), buffer.size());
                if (length < 0) {
                    if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                    if (errno == EINTR) continue;
                    report_error(ErrorCode::Io, errno,
                                 "socketcan read failed");
                    break;
                }
                if (length == CAN_MTU) {
                    handle_classic(buffer.data());
                } else if (length == CANFD_MTU) {
                    handle_fd(buffer.data());
                } else {
                    rx_dropped_.fetch_add(1, std::memory_order_relaxed);
                }
            }
        }
    }

    void handle_classic(const std::uint8_t* bytes) {
        can_frame raw{};
        std::memcpy(&raw, bytes, sizeof(raw));
        if ((raw.can_id & CAN_ERR_FLAG) != 0) {
            handle_error_frame(raw);
            return;
        }

        CanFrame frame;
        frame.id = raw.can_id & (raw.can_id & CAN_EFF_FLAG ? CAN_EFF_MASK
                                                           : CAN_SFF_MASK);
        frame.timestamp_ns = 0;
        frame.channel = 0;
        frame.dlc = raw.can_dlc > 8 ? 8 : raw.can_dlc;
        frame.extended = (raw.can_id & CAN_EFF_FLAG) != 0;
        frame.rtr = (raw.can_id & CAN_RTR_FLAG) != 0;
        frame.fd = false;
        frame.brs = false;
        std::memcpy(frame.data.data(), raw.data, frame.dlc);
        dispatch(frame);
    }

    void handle_fd(const std::uint8_t* bytes) {
        canfd_frame raw{};
        std::memcpy(&raw, bytes, sizeof(raw));
        if ((raw.can_id & CAN_ERR_FLAG) != 0) {
            return;
        }

        CanFrame frame;
        frame.id = raw.can_id & (raw.can_id & CAN_EFF_FLAG ? CAN_EFF_MASK
                                                           : CAN_SFF_MASK);
        frame.timestamp_ns = 0;
        frame.channel = 0;
        frame.dlc = raw.len > CanFrame::kMaxData ? CanFrame::kMaxData : raw.len;
        frame.extended = (raw.can_id & CAN_EFF_FLAG) != 0;
        frame.rtr = (raw.can_id & CAN_RTR_FLAG) != 0;
        frame.fd = true;
        frame.brs = (raw.flags & CANFD_BRS) != 0;
        std::memcpy(frame.data.data(), raw.data, frame.dlc);
        dispatch(frame);
    }

    void handle_error_frame(const can_frame& raw) {
        ErrorCode code = ErrorCode::Io;
        if ((raw.data[0] & CAN_ERR_BUSOFF) != 0) {
            code = ErrorCode::BusOff;
        }
        report_error(code, raw.data[0], "socketcan bus error frame");
    }

    void dispatch(const CanFrame& frame) {
        rx_frames_.fetch_add(1, std::memory_order_relaxed);
        if (handler_) {
            try {
                handler_(frame);
            } catch (...) {
                rx_dropped_.fetch_add(1, std::memory_order_relaxed);
            }
        } else {
            rx_dropped_.fetch_add(1, std::memory_order_relaxed);
        }
    }

    void report_error(ErrorCode code, std::uint32_t native,
                      const std::string& message) {
        bus_errors_.fetch_add(1, std::memory_order_relaxed);
        if (!error_handler_) {
            return;
        }
        TransportError error;
        error.code = code;
        error.channel = 0;
        error.native_code = native;
        error.message = message;
        try {
            error_handler_(error);
        } catch (...) {
        }
    }

    TransportConfig config_;
    int fd_ = -1;
    int wake_fd_ = -1;
    bool open_ = false;
    std::atomic<bool> running_{false};
    std::thread rx_thread_;
    RxHandler handler_;
    ErrorHandler error_handler_;

    std::atomic<std::uint64_t> tx_frames_{0};
    std::atomic<std::uint64_t> tx_errors_{0};
    std::atomic<std::uint64_t> rx_frames_{0};
    std::atomic<std::uint64_t> rx_dropped_{0};
    std::atomic<std::uint64_t> bus_errors_{0};
};

}  // namespace

namespace detail {
std::unique_ptr<ICanTransport> make_socketcan_transport(
    const TransportConfig& config, Status* status) {
    if (status != nullptr) {
        *status = Status::success();
    }
    return std::make_unique<SocketCanTransport>(config);
}
}  // namespace detail
}  // namespace dmc::transport
#else
namespace dmc::transport::detail {
std::unique_ptr<ICanTransport> make_socketcan_transport(
    const TransportConfig&, Status* status) {
    if (status != nullptr) {
        *status = Status::error(ErrorCode::Unsupported,
                                "socketcan backend is Linux-only");
    }
    return nullptr;
}
}  // namespace dmc::transport::detail
#endif
