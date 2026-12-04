#pragma once

#include <cstdint>
#include <cstring>
#include <functional>
#include <unordered_map>
#include <utility>
#include <vector>

#include "dmc/transport/transport.hpp"

namespace dmc::test {

class MockTransport final : public transport::ICanTransport {
public:
    bool auto_ack = true;
    bool opened = false;
    int channels = 1;
    /// 参数应答的 CAN ID。0x7FF = 标准固件；实测 DM4310 回在 master_id 上，
    /// 用这个字段模拟两者的差异。
    std::uint32_t param_reply_id = 0x7FF;
    std::vector<transport::CanFrame> sent;
    std::unordered_map<std::uint8_t, std::uint32_t> params;

    Status open() override {
        opened = true;
        return Status::success();
    }

    void close() noexcept override { opened = false; }
    bool is_open() const noexcept override { return opened; }
    int channel_count() const noexcept override { return channels; }

    Status send(const transport::CanFrame& frame) override {
        sent.push_back(frame);
        ++tx_frames;
        if (auto_ack && frame.id == 0x7FF && frame.dlc >= 8) {
            auto_acknowledge(frame);
        }
        return Status::success();
    }

    Status add_rx_handler(std::uint8_t channel,
                                     RxHandler handler) override {
        if (channel >= handlers.size()) {
            handlers.resize(channel + 1);
        }
        handlers[channel] = std::move(handler);
        return Status::success();
    }

    void clear_rx_handlers() noexcept override {
        for (auto& handler : handlers) {
            handler = nullptr;
        }
    }

    void set_error_handler(ErrorHandler handler) override {
        error_handler = std::move(handler);
    }

    transport::TransportInfo info() const override {
        transport::TransportInfo output;
        output.backend = transport::Backend::SocketCan;
        output.name = "mock";
        output.channel_count = channels;
        output.supports_fd = true;
        return output;
    }

    transport::TransportStats stats() const noexcept override {
        transport::TransportStats output;
        output.tx_frames = tx_frames;
        return output;
    }

    void inject(const transport::CanFrame& frame) {
        if (frame.channel < handlers.size() && handlers[frame.channel]) {
            handlers[frame.channel](frame);
        }
    }

private:
    void auto_acknowledge(const transport::CanFrame& frame) {
        const std::uint8_t command = frame.data[2];
        if (command != 0x33 && command != 0x55 && command != 0xAA) {
            return;
        }

        const std::uint16_t can_id = static_cast<std::uint16_t>(
            frame.data[0] | (static_cast<std::uint16_t>(frame.data[1]) << 8));
        const std::uint8_t rid = frame.data[3];
        std::uint32_t value = 0x12345678u;

        if (command == 0x55) {
            value = static_cast<std::uint32_t>(frame.data[4]) |
                    (static_cast<std::uint32_t>(frame.data[5]) << 8) |
                    (static_cast<std::uint32_t>(frame.data[6]) << 16) |
                    (static_cast<std::uint32_t>(frame.data[7]) << 24);
            params[rid] = value;
        } else if (command == 0x33) {
            const auto found = params.find(rid);
            value = found != params.end() ? found->second : 0x12345678u;
        }

        transport::CanFrame reply;
        reply.id = param_reply_id;
        reply.dlc = 8;
        reply.data[0] = static_cast<std::uint8_t>(can_id & 0xFF);
        reply.data[1] = static_cast<std::uint8_t>((can_id >> 8) & 0xFF);
        reply.data[2] = command;
        reply.data[3] = rid;
        reply.data[4] = static_cast<std::uint8_t>(value & 0xFF);
        reply.data[5] = static_cast<std::uint8_t>((value >> 8) & 0xFF);
        reply.data[6] = static_cast<std::uint8_t>((value >> 16) & 0xFF);
        reply.data[7] = static_cast<std::uint8_t>((value >> 24) & 0xFF);
        inject(reply);
    }

    std::vector<RxHandler> handlers{1};
    ErrorHandler error_handler;
    std::uint64_t tx_frames = 0;
};

}  // namespace dmc::test
