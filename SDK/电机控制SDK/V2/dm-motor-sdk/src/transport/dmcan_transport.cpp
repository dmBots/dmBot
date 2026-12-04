#include "dmc/transport/transport.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "dmc/core/log.hpp"
#include "dmc/transport/transport_config.hpp"
#include "dmcan/dmcan.h"

namespace dmc::transport::detail {
std::unique_ptr<ICanTransport> make_dmcan_transport(
    const TransportConfig& config, Status* status);
}

namespace dmc::transport {
namespace {

constexpr std::size_t kMaxChannels = 4;

int channels_for_type(dmcan_device_type_t type) noexcept {
    switch (type) {
    case USB2CANFD_S: return 1;
    case USB2CANFD_D: return 2;
    case LINKX4C: return 4;
    case UNKNOWN: return 0;
    }
    return 0;
}


ErrorCode map_status(dmcan_status_t status) noexcept {
    switch (status) {
    case DMCAN_OK: return ErrorCode::Ok;
    case DMCAN_ERR_INVALID_ARG: return ErrorCode::InvalidArgument;
    case DMCAN_ERR_NOT_OPEN: return ErrorCode::NotOpen;
    case DMCAN_ERR_DEVICE_NOT_FOUND: return ErrorCode::DeviceNotFound;
    case DMCAN_ERR_NO_MEMORY: return ErrorCode::Internal;
    case DMCAN_ERR_IO: return ErrorCode::Io;
    case DMCAN_ERR_UNSUPPORTED: return ErrorCode::Unsupported;
    case DMCAN_ERR_INTERNAL: return ErrorCode::Internal;
    case DMCAN_ERR_REENTRANT: return ErrorCode::Reentrant;
    }
    return ErrorCode::Internal;
}

class DmcanTransport final : public ICanTransport {
public:
    explicit DmcanTransport(TransportConfig config)
        : config_(std::move(config)) {}

    ~DmcanTransport() override { close(); }

    Status open() override {
        if (open_) {
            return Status::error(ErrorCode::State, "dmcan already open");
        }

        if (!dmcan_check_version(DMCAN_VERSION_INT)) {
            return Status::error(
                ErrorCode::Unsupported,
                "libdmcan version does not match dmcan headers; check third_party/dmcan");
        }

        dmcan_context_create(&ctx_);
        if (ctx_ == nullptr) {
            return Status::error(ErrorCode::Internal,
                                 "dmcan_context_create failed");
        }

        const int count = dmcan_find_devices(ctx_);
        if (count <= 0) {
            close();
            return Status::error(ErrorCode::DeviceNotFound,
                                 "no dmcan device found");
        }

        dmcan_device_handle* chosen = nullptr;
        dmcan_device_type_t chosen_type = UNKNOWN;
        std::string chosen_serial;

        for (int i = 0; i < count; ++i) {
            dmcan_device_handle* device = nullptr;
            if (!dmcan_device_get(ctx_, &device, i) || device == nullptr) {
                continue;
            }
            bool present = false;
            if (!dmcan_device_is_present(device, &present) || !present) {
                continue;
            }

            dmcan_device_type_t type = UNKNOWN;
            int pid = 0;
            int vid = 0;
            unsigned char* serial = nullptr;
            dmcan_device_get_info(device, &type, &pid, &vid, &serial);
            const int channels = channels_for_type(type);
            if (channels == 0) {
                continue;
            }

            const std::string serial_string =
                serial != nullptr ? reinterpret_cast<char*>(serial) : "";
            if (config_.serial.empty() || config_.serial == serial_string) {
                chosen = device;
                chosen_type = type;
                chosen_serial = serial_string;
                break;
            }
        }

        if (chosen == nullptr) {
            close();
            return Status::error(
                ErrorCode::DeviceNotFound,
                config_.serial.empty()
                    ? "no present dmcan device found"
                    : "dmcan device with serial not found: " + config_.serial);
        }

        dev_ = chosen;
        serial_ = chosen_serial;
        channel_count_ = channels_for_type(chosen_type);
        std::uint32_t mask = config_.channel_mask;
        if (mask == 0) {
            close();
            return Status::error(ErrorCode::InvalidArgument,
                                 "channel_mask selects no channel");
        }
        mask &= (1u << channel_count_) - 1u;
        if (mask == 0) {
            close();
            return Status::error(ErrorCode::InvalidArgument,
                                 "channel_mask selects no channel");
        }
        enabled_mask_ = mask;

        // 没有注册 RX handler 的通道也允许打开；帧会被计为 dropped。
        // 只拒绝"给不存在的通道注册了 handler"的配置错误。
        for (std::size_t i = static_cast<std::size_t>(channel_count_);
             i < kMaxChannels; ++i) {
            if (handlers_[i]) {
                close();
                return Status::error(
                    ErrorCode::InvalidArgument,
                    "RX handler registered for unavailable channel " +
                        std::to_string(i));
            }
        }

        dmcan_subscribe_config_t subscribe{};
        subscribe.events = static_cast<dmcan_event_flag_t>(
            DMCAN_EVENT_RX_FRAME | DMCAN_EVENT_CHANNEL_ERROR);
        subscribe.channel_mask = mask;
        subscribe.callback = &DmcanTransport::event_callback;
        subscribe.user_data = this;
        if (!dmcan_device_subscribe(dev_, &subscribe, &subscription_)) {
            const Status status = dmcan_error("dmcan_device_subscribe failed");
            close();
            return status;
        }

        if (!dmcan_device_set_uart_auto_open(dev_, false)) {
            log::warn("dmcan: set_uart_auto_open(false) failed, err=" +
                      std::to_string(static_cast<int>(dmcan_get_last_error())));
        }

        running_.store(true, std::memory_order_relaxed);
        if (!dmcan_device_open(dev_)) {
            const Status status = dmcan_error("dmcan_device_open failed");
            close();
            return status;
        }
        device_opened_ = true;

        dmcan_firmware_info_t firmware{};
        if (dmcan_device_get_firmware_info(dev_, &firmware)) {
            char buffer[160]{};
            (void)dmcan_firmware_info_to_string(
                &firmware, buffer, static_cast<std::uint32_t>(sizeof(buffer)));
            log::info("dmcan " + serial_ + " " + buffer);
        }

        for (int channel = 0; channel < channel_count_; ++channel) {
            if ((mask & (1u << channel)) == 0) {
                continue;
            }
            dmcan_channel_can_info_t info{};
            info.canfd = config_.fd;
            info.non_iso = false;
            info.retrans = true;
            info.can_baudrate = config_.nominal_bitrate;
            info.canfd_baudrate =
                config_.fd ? config_.data_bitrate : config_.nominal_bitrate;
            info.can_sp = 0.75f;
            info.canfd_sp = 0.75f;
            if (!dmcan_device_set_channel_baudrate(dev_,
                                                   static_cast<std::uint8_t>(channel),
                                                   &info)) {
                const Status status =
                    dmcan_error("set_channel_baudrate failed on channel " +
                                std::to_string(channel));
                close();
                return status;
            }
        }

        if (config_.bitrate_settle_ms > 0) {
            std::this_thread::sleep_for(
                std::chrono::milliseconds(config_.bitrate_settle_ms));
        }

        for (int channel = 0; channel < channel_count_; ++channel) {
            if ((mask & (1u << channel)) == 0) {
                continue;
            }
            if (!dmcan_device_enable_channel(
                    dev_, static_cast<std::uint8_t>(channel))) {
                const Status status = dmcan_error(
                    "enable_channel failed on channel " + std::to_string(channel));
                close();
                return status;
            }
            enabled_channels_.push_back(static_cast<std::uint8_t>(channel));
        }

        if (config_.enable_termination) {
            std::uint16_t features = 0;
            if (dmcan_device_get_module_features(dev_, &features) &&
                (features & DMCAN_MODULE_FEATURE_CAN_RES_SW) != 0) {
                for (std::uint8_t channel : enabled_channels_) {
                    if (!dmcan_device_enable_can_res(dev_, channel, true)) {
                        log::warn("dmcan: enable 120ohm failed on channel " +
                                  std::to_string(channel));
                    }
                }
            } else {
                log::info(
                    "dmcan: software 120ohm not supported; use board switch");
            }
        }

        if (config_.low_latency) {
            (void)dmcan_device_set_send_profile(
                dev_, DMCAN_SEND_PROFILE_LOW_LATENCY);
        }
        if (config_.persist_config) {
            if (!dmcan_device_save_param(dev_)) {
                log::warn("dmcan: save_param failed");
            }
        }

        open_ = true;
        return Status::success();
    }

    void close() noexcept override {
        running_.store(false, std::memory_order_relaxed);

        if (dev_ != nullptr && subscription_ != nullptr) {
            (void)dmcan_device_unsubscribe(dev_, subscription_);
            subscription_ = nullptr;
        }
        if (dev_ != nullptr) {
            for (std::uint8_t channel : enabled_channels_) {
                (void)dmcan_device_disable_channel(dev_, channel);
            }
            if (device_opened_) {
                dmcan_device_close(dev_);
                device_opened_ = false;
            }
            dev_ = nullptr;
        }
        if (ctx_ != nullptr) {
            dmcan_context_destroy(ctx_);
            ctx_ = nullptr;
        }

        enabled_channels_.clear();
        channel_count_ = 0;
        enabled_mask_ = 0;
        open_ = false;
    }

    bool is_open() const noexcept override { return open_; }

    int channel_count() const noexcept override { return channel_count_; }

    Status send(const CanFrame& frame) override {
        if (!open_) {
            return Status::error(ErrorCode::NotOpen, "dmcan not open");
        }
        if (frame.channel >= channel_count_ ||
            (enabled_mask_ & (1u << frame.channel)) == 0) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "dmcan channel out of range or disabled");
        }
        if (!config_.fd && frame.dlc > 8) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "classic CAN payload exceeds 8 bytes");
        }
        if (frame.dlc > CanFrame::kMaxData) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "dlc exceeds 64 bytes");
        }

        std::uint8_t* payload =
            const_cast<std::uint8_t*>(frame.data.data());
        const bool ok = dmcan_device_send_can(
            dev_, frame.channel, frame.id, config_.fd, frame.extended,
            frame.rtr, config_.brs, frame.dlc, payload);
        if (!ok) {
            tx_errors_.fetch_add(1, std::memory_order_relaxed);
            return dmcan_error("dmcan_device_send_can failed");
        }
        tx_frames_.fetch_add(1, std::memory_order_relaxed);
        return Status::success();
    }

    Status add_rx_handler(std::uint8_t channel, RxHandler handler) override {
        if (open_) {
            return Status::error(ErrorCode::State,
                                 "add_rx_handler must be called before open()");
        }
        if (channel >= kMaxChannels) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "dmcan channel must be 0..3");
        }
        handlers_[channel] = std::move(handler);
        return Status::success();
    }

    void clear_rx_handlers() noexcept override {
        for (auto& handler : handlers_) {
            handler = nullptr;
        }
    }

    void set_error_handler(ErrorHandler handler) override {
        error_handler_ = std::move(handler);
    }

    TransportInfo info() const override {
        TransportInfo output;
        output.backend = Backend::Dmcan;
        output.name = "dmcan:" + serial_;
        output.channel_count = channel_count_;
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
    Status dmcan_error(const std::string& what) const {
        const dmcan_status_t status = dmcan_get_last_error();
        return Status::error(
            map_status(status),
            what + " (dmcan=" + std::to_string(static_cast<int>(status)) + ")");
    }

    static void event_callback(dmcan_device_handle*, const dmcan_event_t* event,
                               void* user_data) {
        auto* self = static_cast<DmcanTransport*>(user_data);
        if (self == nullptr || event == nullptr) {
            return;
        }
        self->handle_event(*event);
    }

    void handle_event(const dmcan_event_t& event) noexcept {
        if (!running_.load(std::memory_order_relaxed)) {
            return;
        }

        if (event.type == DMCAN_EVENT_RX_FRAME && event.frame != nullptr) {
            const dmcan_rx_frame_t& raw = *event.frame;
            CanFrame frame;
            frame.id = raw.can_id &
                       (raw.ext ? 0x1FFFFFFFu : 0x7FFu);
            frame.channel = raw.channel;
            frame.dlc = raw.dlen > CanFrame::kMaxData ? CanFrame::kMaxData
                                                      : raw.dlen;
            frame.extended = raw.ext != 0;
            frame.fd = raw.canfd != 0;
            frame.brs = raw.brs != 0;
            frame.rtr = raw.rtr != 0;
            // dmcan 的时间戳是设备自己的 µs 时基，与主机 steady_clock 不可比。
            frame.timestamp_ns = 0;
            std::memcpy(frame.data.data(), raw.payload, frame.dlc);

            rx_frames_.fetch_add(1, std::memory_order_relaxed);
            if (frame.channel < handlers_.size() &&
                handlers_[frame.channel]) {
                try {
                    handlers_[frame.channel](frame);
                } catch (...) {
                    rx_dropped_.fetch_add(1, std::memory_order_relaxed);
                }
            } else {
                rx_dropped_.fetch_add(1, std::memory_order_relaxed);
            }
            return;
        }

        if (event.type == DMCAN_EVENT_CHANNEL_ERROR && event.error != nullptr) {
            const dmcan_channel_error_t& raw = *event.error;
            bus_errors_.fetch_add(1, std::memory_order_relaxed);
            if (!error_handler_) {
                return;
            }
            TransportError error;
            error.code = raw.bus_state == 3 ? ErrorCode::BusOff : ErrorCode::Io;
            error.channel = event.channel;
            error.native_code = raw.error_code;
            error.message = "dmcan channel error bus_state=" +
                            std::to_string(raw.bus_state) +
                            " tec=" + std::to_string(raw.tec) +
                            " rec=" + std::to_string(raw.rec);
            try {
                error_handler_(error);
            } catch (...) {
            }
        }
    }

    TransportConfig config_;
    dmcan_context* ctx_ = nullptr;
    dmcan_device_handle* dev_ = nullptr;
    dmcan_subscription_t* subscription_ = nullptr;
    std::string serial_;
    int channel_count_ = 0;
    std::uint32_t enabled_mask_ = 0;
    std::vector<std::uint8_t> enabled_channels_;
    bool open_ = false;
    bool device_opened_ = false;
    std::atomic<bool> running_{false};
    std::array<RxHandler, kMaxChannels> handlers_{};
    ErrorHandler error_handler_;

    std::atomic<std::uint64_t> tx_frames_{0};
    std::atomic<std::uint64_t> tx_errors_{0};
    std::atomic<std::uint64_t> rx_frames_{0};
    std::atomic<std::uint64_t> rx_dropped_{0};
    std::atomic<std::uint64_t> bus_errors_{0};
};

}  // namespace

namespace detail {
std::unique_ptr<ICanTransport> make_dmcan_transport(
    const TransportConfig& config, Status* status) {
    if (status != nullptr) {
        *status = Status::success();
    }
    return std::make_unique<DmcanTransport>(config);
}
}  // namespace detail
}  // namespace dmc::transport
