#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

namespace volk::hid {

enum class Button { Left, Right, Middle, Side1, Side2 };

class Mouse {
public:
    void connect();
    bool move(int x, int y);
    bool press(Button button);
    bool release(Button button);

    [[nodiscard]] bool is_connecting() const noexcept { return connecting; }
    [[nodiscard]] std::string device() const;

private:
    struct PortCloser {
        void operator()(void* port) const;
    };
    using Port = std::unique_ptr<void, PortCloser>;

    void find_device();
    bool set_button(Button button, bool down);
    bool send(std::string_view command);

    mutable std::mutex mutex;
    Port port;
    std::string connected_device;
    std::atomic<bool> connecting;
    std::jthread connect_thread;
};

} // namespace volk::hid
