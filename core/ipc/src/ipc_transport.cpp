#include "mastercraft/ipc/ipc_transport.hpp"

#if defined(_WIN32)
#include <windows.h>
#else
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <poll.h>
#endif

#include <cstring>
#include <filesystem>

namespace mastercraft::ipc {

namespace {

#if !defined(_WIN32)
std::string socket_path_for(const std::string& endpoint) {
    return (std::filesystem::temp_directory_path() / (endpoint + ".sock")).string();
}
#else
std::string pipe_name_for(const std::string& endpoint) {
    return "\\\\.\\pipe\\" + endpoint;
}
#endif

}  // namespace

LocalIpcTransport::LocalIpcTransport(std::string endpoint_name)
    : endpoint_name_(std::move(endpoint_name)) {}

LocalIpcTransport::~LocalIpcTransport() {
    stop_server();
}

mastercraft::common::Result<bool> LocalIpcTransport::send_message(const std::string& payload) {
#if defined(_WIN32)
    const std::string pipe_name = pipe_name_for(endpoint_name_);
    HANDLE pipe = CreateFileA(pipe_name.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) {
        return mastercraft::common::Result<bool>::err("IPC_CONNECT_FAILED", "MASTERCRAFT Studio IPC pipe not available.");
    }
    DWORD written = 0;
    const BOOL ok = WriteFile(pipe, payload.data(), static_cast<DWORD>(payload.size()), &written, nullptr);
    CloseHandle(pipe);
    if (!ok || written != payload.size()) {
        return mastercraft::common::Result<bool>::err("IPC_WRITE_FAILED", "Failed to write IPC payload.");
    }
    return mastercraft::common::Result<bool>::ok(true);
#else
    const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        return mastercraft::common::Result<bool>::err("IPC_SOCKET_ERROR", "Failed to create Unix socket.");
    }

    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    const std::string path = socket_path_for(endpoint_name_);
    if (path.size() >= sizeof(addr.sun_path)) {
        ::close(fd);
        return mastercraft::common::Result<bool>::err("IPC_PATH_TOO_LONG", "Socket path exceeds sun_path limit.");
    }
    std::strncpy(addr.sun_path, path.c_str(), sizeof(addr.sun_path) - 1);

    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        ::close(fd);
        return mastercraft::common::Result<bool>::err(
            "IPC_CONNECT_FAILED", "MASTERCRAFT Studio IPC server not reachable.");
    }

    size_t sent = 0;
    while (sent < payload.size()) {
        const ssize_t n = ::send(fd, payload.data() + sent, payload.size() - sent, 0);
        if (n <= 0) {
            ::close(fd);
            return mastercraft::common::Result<bool>::err("IPC_SEND_FAILED", "Failed sending IPC payload.");
        }
        sent += static_cast<size_t>(n);
    }
    ::close(fd);
    return mastercraft::common::Result<bool>::ok(true);
#endif
}

mastercraft::common::Result<bool> LocalIpcTransport::start_server(
    std::function<void(const std::string&)> on_message) {
    if (running_.exchange(true)) {
        return mastercraft::common::Result<bool>::ok(true);
    }

#if defined(_WIN32)
    server_thread_ = std::thread([this, cb = std::move(on_message)]() {
        const std::string pipe_name = pipe_name_for(endpoint_name_);
        while (running_.load()) {
            HANDLE pipe = CreateNamedPipeA(
                pipe_name.c_str(), PIPE_ACCESS_INBOUND,
                PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
                1, 4096, 4096, 100, nullptr);
            if (pipe == INVALID_HANDLE_VALUE) {
                Sleep(50);
                continue;
            }
            if (ConnectNamedPipe(pipe, nullptr) || GetLastError() == ERROR_PIPE_CONNECTED) {
                std::string msg;
                char buf[1024];
                DWORD read_bytes = 0;
                while (ReadFile(pipe, buf, sizeof(buf), &read_bytes, nullptr) && read_bytes > 0) {
                    msg.append(buf, read_bytes);
                }
                if (!msg.empty() && cb) cb(msg);
            }
            DisconnectNamedPipe(pipe);
            CloseHandle(pipe);
        }
    });
#else
    const int server_fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd < 0) {
        running_.store(false);
        return mastercraft::common::Result<bool>::err("IPC_SOCKET_ERROR", "Failed to create IPC server socket.");
    }

    const std::string path = socket_path_for(endpoint_name_);
    ::unlink(path.c_str());

    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, path.c_str(), sizeof(addr.sun_path) - 1);
    if (::bind(server_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 ||
        ::listen(server_fd, 4) != 0) {
        ::close(server_fd);
        running_.store(false);
        return mastercraft::common::Result<bool>::err("IPC_BIND_ERROR", "Failed to bind/listen on IPC socket.");
    }

    server_thread_ = std::thread([this, server_fd, path, cb = std::move(on_message)]() {
        while (running_.load()) {
            pollfd pfd{server_fd, POLLIN, 0};
            const int pr = ::poll(&pfd, 1, 50);
            if (pr <= 0) continue;

            const int client_fd = ::accept(server_fd, nullptr, nullptr);
            if (client_fd < 0) continue;

            std::string msg;
            char buf[1024];
            ssize_t n = 0;
            while ((n = ::recv(client_fd, buf, sizeof(buf), 0)) > 0) {
                msg.append(buf, static_cast<size_t>(n));
            }
            ::close(client_fd);
            if (!msg.empty() && cb) {
                cb(msg);
            }
        }
        ::close(server_fd);
        ::unlink(path.c_str());
    });
#endif

    return mastercraft::common::Result<bool>::ok(true);
}

void LocalIpcTransport::stop_server() {
    if (running_.exchange(false)) {
#if defined(_WIN32)
        const std::string pipe_name = pipe_name_for(endpoint_name_);
        HANDLE wake = CreateFileA(pipe_name.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (wake != INVALID_HANDLE_VALUE) {
            CloseHandle(wake);
        }
#endif
        if (server_thread_.joinable()) {
            server_thread_.join();
        }
    }
}

}  // namespace mastercraft::ipc
