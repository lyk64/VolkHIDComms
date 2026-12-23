#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

namespace volk::hid {

enum class Button { Left, Right, Middle, Side1, Side2 };

enum class Key : uint8_t {
    A = 4,
    B,
    C,
    D,
    E,
    F,
    G,
    H,
    I,
    J,
    K,
    L,
    M,
    N,
    O,
    P,
    Q,
    R,
    S,
    T,
    U,
    V,
    W,
    X,
    Y,
    Z,
    One,
    Two,
    Three,
    Four,
    Five,
    Six,
    Seven,
    Eight,
    Nine,
    Zero,
    Enter,
    Escape,
    Backspace,
    Tab,
    Space,
    Minus,
    Equal,
    LeftBracket,
    RightBracket,
    Backslash,
    NonUsHash,
    Semicolon,
    Apostrophe,
    Grave,
    Comma,
    Period,
    Slash,
    CapsLock,
    F1,
    F2,
    F3,
    F4,
    F5,
    F6,
    F7,
    F8,
    F9,
    F10,
    F11,
    F12,
    PrintScreen,
    ScrollLock,
    Pause,
    Insert,
    Home,
    PageUp,
    Delete,
    End,
    PageDown,
    Right,
    Left,
    Down,
    Up,
    LeftControl = 224,
    LeftShift,
    LeftAlt,
    LeftGui,
    RightControl,
    RightShift,
    RightAlt,
    RightGui,
};

class Mouse {
public:
    void connect();
    bool move(int x, int y);
    bool press(Button button);
    bool release(Button button);
    bool key_down(Key key);
    bool key_up(Key key);
    bool key_press(Key key);

    [[nodiscard]] bool is_connecting() const noexcept { return connecting; }
    [[nodiscard]] std::string device() const;

private:
    struct PortCloser {
        void operator()(void* port) const;
    };
    using Port = std::unique_ptr<void, PortCloser>;

    void find_device();
    bool set_button(Button button, bool down);
    bool send_key(std::string_view command, Key key);
    bool send(std::string_view command);

    mutable std::mutex mutex;
    Port port;
    std::string connected_device;
    std::atomic<bool> connecting;
    std::jthread connect_thread;
};

} // namespace volk::hid
