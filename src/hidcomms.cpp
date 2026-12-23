#define NOMINMAX
#include "VolkHIDComms/hidcomms.hh"

#include <algorithm>
#include <array>
#include <chrono>
#include <format>
#include <string_view>
#include <utility>
#include <vector>
#include <windows.h>

#include <VolkLog/log.hh>

namespace volk::hid {

namespace {
    using namespace std::chrono_literals;
    using namespace std::string_view_literals;

    constexpr log::Logger logger{ "hid" };

    constexpr DWORD default_baud_rate = 115200;
    constexpr DWORD fast_baud_rate = 4000000;

    constexpr auto ferrum = "Ferrum"sv;
    constexpr auto makcu = "Makcu"sv;
    constexpr auto generic = "Generic B+"sv;

    std::string_view button_name(Button button, bool is_makcu) {
        switch (button) {
        case Button::Left: return "left";
        case Button::Right: return "right";
        case Button::Middle: return "middle";
        case Button::Side1: return is_makcu ? "ms1" : "side1";
        case Button::Side2: return is_makcu ? "ms2" : "side2";
        }
        std::unreachable();
    }

    std::vector<std::string> com_ports() {
        HKEY key;
        if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "HARDWARE\\DEVICEMAP\\SERIALCOMM", 0, KEY_READ, &key) != ERROR_SUCCESS) return {};

        std::vector<std::string> ports;
        for (DWORD i = 0;; ++i) {
            std::array<char, 256> value{};
            std::array<char, 256> port{};
            DWORD value_size = static_cast<DWORD>(value.size());
            DWORD port_size = static_cast<DWORD>(port.size() - 1);
            if (RegEnumValueA(key, i, value.data(), &value_size, nullptr, nullptr, reinterpret_cast<BYTE*>(port.data()), &port_size) != ERROR_SUCCESS) break;
            ports.emplace_back(port.data());
        }
        RegCloseKey(key);
        return ports;
    }

    HANDLE open_port(const std::string& name) {
        const HANDLE port = CreateFileA(("\\\\.\\" + name).c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (port != INVALID_HANDLE_VALUE) return port;

        logger.error("Failed to open {} (error {}).", name, GetLastError());
        return nullptr;
    }

    bool set_timeouts(HANDLE port) {
        COMMTIMEOUTS timeouts{ .ReadIntervalTimeout = MAXDWORD, .WriteTotalTimeoutConstant = 100 };
        if (SetCommTimeouts(port, &timeouts)) return true;

        logger.error("Failed to set the timeouts (error {}).", GetLastError());
        return false;
    }

    bool set_baud_rate(HANDLE port, DWORD baud_rate) {
        DCB state{ .DCBlength = sizeof(DCB) };
        if (GetCommState(port, &state)) {
            state.BaudRate = baud_rate;
            state.ByteSize = 8;
            state.StopBits = ONESTOPBIT;
            state.Parity = NOPARITY;
            if (SetCommState(port, &state)) return true;
        }

        logger.error("Failed to set the baud rate (error {}).", GetLastError());
        return false;
    }

    bool write(HANDLE port, std::string_view data) {
        DWORD written{};
        if (!WriteFile(port, data.data(), static_cast<DWORD>(data.size()), &written, nullptr)) {
            logger.error("Failed to write (error {}).", GetLastError());
            return false;
        }
        if (written != data.size()) {
            logger.error("The device stopped accepting data.");
            return false;
        }
        return true;
    }

    std::string read_reply(HANDLE port) {
        using Clock = std::chrono::steady_clock;
        constexpr auto timeout = 1s;
        constexpr auto quiet_after_reply = 30ms;

        std::string reply;
        std::array<char, 1024> buffer;
        const auto latest_end = Clock::now() + timeout;
        auto end = latest_end;
        while (Clock::now() < end) {
            DWORD count{};
            if (!ReadFile(port, buffer.data(), static_cast<DWORD>(buffer.size()), &count, nullptr)) {
                logger.error("Failed to read (error {}).", GetLastError());
                break;
            }
            if (count > 0) {
                reply.append(buffer.data(), count);
                end = std::min(latest_end, Clock::now() + quiet_after_reply);
            }
            else {
                std::this_thread::sleep_for(10ms);
            }
        }
        return reply;
    }

    std::string_view ask_name(HANDLE port, DWORD baud_rate) {
        if (!set_baud_rate(port, baud_rate)) return {};
        std::this_thread::sleep_for(100ms);
        PurgeComm(port, PURGE_RXCLEAR | PURGE_TXCLEAR);

        if (!write(port, "km.version()\r\n")) return {};
        const std::string reply = read_reply(port);
        if (reply.contains("Ferrum")) return ferrum;
        if (reply.contains("MAKCU")) return makcu;
        return reply.contains("km") ? generic : ""sv;
    }

    std::string_view identify(HANDLE port) {
        constexpr auto makcu_fast_mode = "\xDE\xAD\x05\x00\xA5\x00\x09\x3D\x00"sv;

        const auto name = ask_name(port, default_baud_rate);
        if (name == generic) return name;
        if (name == ferrum) return set_baud_rate(port, fast_baud_rate) ? name : ""sv;
        if (name == makcu) {
            if (!write(port, makcu_fast_mode)) return {};
            read_reply(port);
        }

        const auto fast_name = ask_name(port, fast_baud_rate);
        return fast_name == generic ? ""sv : fast_name;
    }
}

void Mouse::PortCloser::operator()(void* port) const {
    CloseHandle(port);
}

void Mouse::connect() {
    const std::scoped_lock lock{ mutex };
    if (connecting.exchange(true)) return;
    connect_thread = std::jthread([this] {
        find_device();
        connecting = false;
    });
}

void Mouse::find_device() {
    {
        const std::scoped_lock lock{ mutex };
        connected_device.clear();
        port.reset();
    }

    for (const auto& name : com_ports()) {
        Port candidate{ open_port(name) };
        if (!candidate || !set_timeouts(candidate.get())) continue;

        if (const auto device = identify(candidate.get()); !device.empty()) {
            const std::scoped_lock lock{ mutex };
            port = std::move(candidate);
            connected_device = std::format("{} on {}", device, name);
            logger.info("Connected to {}.", connected_device);
            return;
        }
    }

    logger.warn("No device found.");
}

bool Mouse::move(int x, int y) {
    const std::scoped_lock lock{ mutex };
    return send(std::format("km.move({},{})\r", x, y));
}

bool Mouse::press(Button button) {
    return set_button(button, true);
}

bool Mouse::release(Button button) {
    return set_button(button, false);
}

bool Mouse::key_down(Key key) {
    return send_key("down", key);
}

bool Mouse::key_up(Key key) {
    return send_key("up", key);
}

bool Mouse::key_press(Key key) {
    return send_key("press", key);
}

bool Mouse::send_key(std::string_view command, Key key) {
    const std::scoped_lock lock{ mutex };
    if (!port) return false;
    if (!connected_device.starts_with(ferrum) && !connected_device.starts_with(makcu)) {
        logger.warn("Keyboard input needs a Ferrum or Makcu.");
        return false;
    }
    return send(std::format("km.{}({})\r", command, std::to_underlying(key)));
}

bool Mouse::set_button(Button button, bool down) {
    const std::scoped_lock lock{ mutex };
    const auto name = button_name(button, connected_device.starts_with(makcu));
    return send(std::format("km.{}({:d})\r", name, down));
}

bool Mouse::send(std::string_view command) {
    if (!port) return false;
    if (write(port.get(), command)) return true;

    connected_device.clear();
    port.reset();
    return false;
}

std::string Mouse::device() const {
    const std::scoped_lock lock{ mutex };
    return connected_device;
}

} // namespace volk::hid
