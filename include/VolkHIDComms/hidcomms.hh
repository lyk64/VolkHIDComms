#pragma once
#include <windows.h>
#include <memory>
#include <vector>
#include <string>
#include <string_view>

namespace volk::hid {

class Connection {
public:
    struct ComPort {
        std::string name;
        std::string device_path;
    };

    Connection();

    void auto_connect();
    void disconnect();

    bool write(const BYTE* data, DWORD length);
    bool write(std::string_view data);
    bool move(long x, long y);

    std::string read_response(DWORD timeout_ms = 500);

    bool is_connected() const { return com_port != nullptr; }
    const std::vector<ComPort>& get_com_ports() const { return com_ports; }
    const std::string& get_connected_to() const { return connected_to; }
    const std::string& get_device() const { return device; }

private:
    struct PortCloser {
        void operator()(HANDLE port) const { CloseHandle(port); }
    };

    bool find_com_ports();
    HANDLE open_com_port(const char* port_name);
    bool configure_com_port(HANDLE h_serial, DWORD baud_rate);

    std::vector<ComPort> com_ports;
    std::unique_ptr<void, PortCloser> com_port;
    std::string connected_to;
    std::string device;
};

} // namespace volk::hid
