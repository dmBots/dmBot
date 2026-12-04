#include "dmc/transport/factory.hpp"

#include <utility>

namespace dmc::transport::detail {
std::unique_ptr<ICanTransport> make_socketcan_transport(
    const TransportConfig& config, Status* status);
std::unique_ptr<ICanTransport> make_dmcan_transport(
    const TransportConfig& config, Status* status);
}  // namespace dmc::transport::detail

namespace dmc::transport {

Result<std::unique_ptr<ICanTransport>> create_transport(
    const TransportConfig& config) {
    switch (config.backend) {
    case Backend::SocketCan: {
#if defined(DMC_WITH_SOCKETCAN)
        Status status;
        auto transport = detail::make_socketcan_transport(config, &status);
        if (!transport) {
            return status;
        }
        return Result<std::unique_ptr<ICanTransport>>(std::move(transport));
#else
        return Status::error(ErrorCode::Unsupported,
                             "socketcan backend is not built");
#endif
    }
    case Backend::Dmcan: {
#if defined(DMC_WITH_DMCAN)
        Status status;
        auto transport = detail::make_dmcan_transport(config, &status);
        if (!transport) {
            return status;
        }
        return Result<std::unique_ptr<ICanTransport>>(std::move(transport));
#else
        return Status::error(ErrorCode::Unsupported,
                             "dmcan backend is not built");
#endif
    }
    }
    return Status::error(ErrorCode::InvalidArgument, "unknown backend");
}

}  // namespace dmc::transport
