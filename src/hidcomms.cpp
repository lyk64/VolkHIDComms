#include "VolkHIDComms/hidcomms.hh"
#include <VolkLog/log.hh>

namespace volk::hid {

static constexpr volk::log::Logger logger{ "hid" };

Connection::Connection() {
    find_com_ports();
}

bool Connection::find_com_ports() {
    com_ports.clear();

    HKEY h_key;
    if (RegOpenKeyEx(HKEY_LOCAL_MACHINE, TEXT("HARDWARE\\DEVICEMAP\\SERIALCOMM"), 0, KEY_READ, &h_key) != ERROR_SUCCESS) {
        logger.warn("No aim device connected (the SERIALCOMM registry key is missing).");
        return false;
    }

    DWORD value_count, max_value_name_length;
    if (RegQueryInfoKey(h_key, NULL, NULL, NULL, NULL, NULL, NULL, &value_count, &max_value_name_length, NULL, NULL, NULL) != ERROR_SUCCESS) {
        RegCloseKey(h_key);
        return false;
    }

    std::vector<char> value_name(max_value_name_length + 1);
    std::vector<BYTE> value_data(256);
    DWORD value_name_length, value_data_length, type;

    for (DWORD i = 0; i < value_count; i++) {
        value_name_length = max_value_name_length + 1;
        value_data_length = 256;

        if (RegEnumValueA(h_key, i, value_name.data(), &value_name_length, NULL, &type, value_data.data(), &value_data_length) == ERROR_SUCCESS) {
            if (type == REG_SZ) {
                ComPort port;
                port.name = std::string(reinterpret_cast<char*>(value_data.data()));
                port.device_path = std::string(value_name.data());
                com_ports.push_back(port);
            }
        }
    }

    RegCloseKey(h_key);

    return true;
}

HANDLE Connection::open_com_port(const char* port_name) {
    HANDLE h_serial = CreateFileA(("\\\\.\\" + std::string(port_name)).c_str(),
        GENERIC_READ | GENERIC_WRITE, 0, NULL,
        OPEN_EXISTING, 0, NULL);

    if (h_serial == INVALID_HANDLE_VALUE) {
        logger.error("Failed to open port {} (error {}).", port_name, GetLastError());
        return INVALID_HANDLE_VALUE;
    }

    constexpr DWORD write_timeout_ms = 100;

    COMMTIMEOUTS timeouts = { 0 };
    timeouts.ReadIntervalTimeout = MAXDWORD;
    timeouts.ReadTotalTimeoutConstant = 0;
    timeouts.ReadTotalTimeoutMultiplier = 0;
    timeouts.WriteTotalTimeoutConstant = write_timeout_ms;
    timeouts.WriteTotalTimeoutMultiplier = 0;

    if (!SetCommTimeouts(h_serial, &timeouts)) {
        logger.error("Failed to set timeouts (error {}).", GetLastError());
        CloseHandle(h_serial);
        return INVALID_HANDLE_VALUE;
    }

    connected_to = port_name;
    return h_serial;
}

bool Connection::configure_com_port(HANDLE h, DWORD baud_rate) {
    DCB dcb = { 0 };
    dcb.DCBlength = sizeof(dcb);

    if (!GetCommState(h, &dcb)) {
        logger.error("Failed to get the COM state (error {}).", GetLastError());
        return false;
    }

    dcb.BaudRate = baud_rate;
    dcb.ByteSize = 8;
    dcb.StopBits = ONESTOPBIT;
    dcb.Parity = NOPARITY;

    if (!SetCommState(h, &dcb)) {
        logger.error("Failed to set the COM state (error {}).", GetLastError());
        return false;
    }

    return true;
}

void Connection::disconnect() {
    com_port.reset();
    connected_to.clear();
    device.clear();
}

bool Connection::write(const BYTE* data, DWORD length) {
    if (!is_connected()) return false;

    DWORD bytes_written;
    if (!WriteFile(com_port.get(), data, length, &bytes_written, NULL) || bytes_written != length) {
        logger.error("Failed to write (error {}).", GetLastError());
        disconnect();
        return false;
    }
    return true;
}

bool Connection::write(std::string_view data) {
    return write(reinterpret_cast<const BYTE*>(data.data()), static_cast<DWORD>(data.size()));
}

bool Connection::move(long x, long y) {
    return write("km.move(" + std::to_string(x) + "," + std::to_string(y) + ")\r");
}

std::string Connection::read_response(DWORD timeout_ms) {
    if (!is_connected()) return "";

    constexpr ULONGLONG quiet_after_reply_ms = 30;

    std::string result;
    BYTE buffer[1024];
    ULONGLONG start_time = GetTickCount64();
    ULONGLONG last_data_time = 0;

    while (GetTickCount64() - start_time < timeout_ms) {
        DWORD bytes_read;
        if (ReadFile(com_port.get(), buffer, sizeof(buffer), &bytes_read, NULL)) {
            if (bytes_read > 0) {
                result.append(reinterpret_cast<char*>(buffer), bytes_read);
                last_data_time = GetTickCount64();
            }
            else {
                if (!result.empty() && GetTickCount64() - last_data_time >= quiet_after_reply_ms)
                    break;
                Sleep(10);
            }
        }
        else {
            logger.error("Failed to read (error {}).", GetLastError());
            break;
        }
    }

    return result;
}

void Connection::auto_connect() {
    disconnect();
    find_com_ports();

    const DWORD initial_baud_rate = 115200;
    const DWORD high_baud_rate = 4000000;
    const std::string_view version_cmd = "km.version()\r\n";

    BYTE makcu_baud_change_cmd[9] = { 0xDE, 0xAD, 0x05, 0x00, 0xA5, 0x00, 0x09, 0x3D, 0x00 };

    for (const auto& port : com_ports) {
        HANDLE h = open_com_port(port.name.c_str());
        if (h == INVALID_HANDLE_VALUE)
            continue;

        com_port.reset(h);
        if (!configure_com_port(h, initial_baud_rate)) {
            disconnect();
            continue;
        }

        Sleep(100);

        if (!write(version_cmd))
            continue;

        std::string resp = read_response(1000);

        if (resp.find("Ferrum") != std::string::npos) {
            if (!configure_com_port(h, high_baud_rate)) {
                disconnect();
                continue;
            }
            device = "Ferrum";
            return;
        }
        else if (resp.find("MAKCU") != std::string::npos) {
            if (!write(makcu_baud_change_cmd, sizeof(makcu_baud_change_cmd)))
                continue;

            read_response(1000);

            if (!configure_com_port(h, high_baud_rate)) {
                disconnect();
                continue;
            }

            PurgeComm(h, PURGE_RXCLEAR | PURGE_TXCLEAR);
            Sleep(100);

            if (!write(version_cmd))
                continue;

            std::string verify_resp = read_response(1000);
            if (verify_resp.find("km.MAKCU") != std::string::npos) {
                device = "Makcu";
                return;
            }

            disconnect();
        }
        else if (!resp.empty()) {
            device = "Generic B+";
            return;
        }
        else {
            if (!configure_com_port(h, high_baud_rate)) {
                disconnect();
                continue;
            }

            Sleep(100);

            if (!write(version_cmd))
                continue;

            resp = read_response(1000);

            if (resp.find("Ferrum") != std::string::npos) {
                device = "Ferrum";
                return;
            }
            else if (resp.find("km.MAKCU") != std::string::npos) {
                device = "Makcu";
                return;
            }

            disconnect();
        }
    }
}

} // namespace volk::hid
