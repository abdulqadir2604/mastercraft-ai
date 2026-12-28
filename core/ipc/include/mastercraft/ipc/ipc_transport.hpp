#pragma once

#include "mastercraft/common/result.hpp"

#include <atomic>
#include <functional>
#include <string>
#include <thread>

namespace mastercraft::ipc {

class IIpcTransport {
public:
    virtual ~IIpcTransport() = default;
    [[nodiscard]] virtual mastercraft::common::Result<bool> send_message(
        const std::string& payload) = 0;
};

class LocalIpcTransport final : public IIpcTransport {
public:
    explicit LocalIpcTransport(std::string endpoint_name = "mastercraft_studio_ipc");
    ~LocalIpcTransport() override;

    [[nodiscard]] mastercraft::common::Result<bool> send_message(
        const std::string& payload) override;

    mastercraft::common::Result<bool> start_server(
        std::function<void(const std::string&)> on_message);
    void stop_server();

    [[nodiscard]] bool is_server_running() const noexcept { return running_.load(); }

private:
    std::string endpoint_name_;
    std::atomic<bool> running_{false};
    std::thread server_thread_;
};

}  // namespace mastercraft::ipc
