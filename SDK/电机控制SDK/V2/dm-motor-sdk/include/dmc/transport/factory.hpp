#pragma once

#include <memory>

#include "dmc/core/status.hpp"
#include "dmc/transport/transport.hpp"
#include "dmc/transport/transport_config.hpp"

namespace dmc::transport {

/// 按配置创建后端。未编译进来的后端返回 Unsupported。
Result<std::unique_ptr<ICanTransport>> create_transport(const TransportConfig& config);

}  // namespace dmc::transport
