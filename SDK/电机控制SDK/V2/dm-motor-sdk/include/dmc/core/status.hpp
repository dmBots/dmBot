#pragma once

#include <cstdint>
#include <string>
#include <utility>

namespace dmc {

/// 统一错误码。库内所有可预期失败都用 Status 返回，不 exit、不抛异常。
enum class ErrorCode : std::uint8_t {
    Ok = 0,
    InvalidArgument,
    NotOpen,
    DeviceNotFound,
    Timeout,
    WouldBlock,
    BusOff,
    Io,
    Unsupported,
    Protocol,
    State,
    Reentrant,
    Internal,
};

inline const char* to_string(ErrorCode code) noexcept {
    switch (code) {
    case ErrorCode::Ok: return "Ok";
    case ErrorCode::InvalidArgument: return "InvalidArgument";
    case ErrorCode::NotOpen: return "NotOpen";
    case ErrorCode::DeviceNotFound: return "DeviceNotFound";
    case ErrorCode::Timeout: return "Timeout";
    case ErrorCode::WouldBlock: return "WouldBlock";
    case ErrorCode::BusOff: return "BusOff";
    case ErrorCode::Io: return "Io";
    case ErrorCode::Unsupported: return "Unsupported";
    case ErrorCode::Protocol: return "Protocol";
    case ErrorCode::State: return "State";
    case ErrorCode::Reentrant: return "Reentrant";
    case ErrorCode::Internal: return "Internal";
    }
    return "Unknown";
}

struct Status {
    ErrorCode code = ErrorCode::Ok;
    std::string message;

    Status() = default;
    Status(ErrorCode c, std::string msg) : code(c), message(std::move(msg)) {}

    bool ok() const noexcept { return code == ErrorCode::Ok; }
    explicit operator bool() const noexcept { return ok(); }

    static Status success() { return {}; }
    static Status error(ErrorCode c, std::string msg) {
        return Status(c, std::move(msg));
    }
};

/// 成功时携带一个值；失败时只带 Status。
template <typename T>
struct Result {
    Status status;
    T value{};

    Result() = default;
    Result(T v) : value(std::move(v)) {}          // NOLINT: 允许隐式成功构造
    Result(Status s) : status(std::move(s)) {}    // NOLINT: 允许隐式失败构造

    bool ok() const noexcept { return status.ok(); }
    explicit operator bool() const noexcept { return ok(); }
};

}  // namespace dmc
