#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace volk::hid {

class Mouse {
public:
    void connect();
    bool move(int x, int y);

    [[nodiscard]] bool is_connecting() const noexcept { return connecting; }
    [[nodiscard]] std::string device() const;

private:
    struct PortCloser {
        void operator()(void* port) const;
    };
    using Port = std::unique_ptr<void, PortCloser>;

    void find_device();

    mutable std::mutex mutex;
    Port port;
    std::string connected_device;
    std::atomic<bool> connecting;
    std::jthread connect_thread;
};

} // namespace volk::hid
