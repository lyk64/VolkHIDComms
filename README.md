# VolkHIDComms
A serial communication library for KMBox-style HID devices, with automatic device detection, mouse movement and buttons.

### Currently supports:
- **Connection management**
  - Background connect that probes each COM port and detects the device type
  - Safe to use from several threads

- **Supported devices**
  - Ferrum
  - MAKCU, including switching it to 4 Mbaud
  - Generic KMBox B+ compatible devices

- **Communication**
  - Relative mouse movement
  - Pressing and releasing the left, right, middle and side buttons

## Usage

VolkHIDComms builds as a static library. Add it as a submodule, reference `VolkHIDComms.vcxproj`, and put `external\VolkHIDComms\include` in your project's **Additional Include Directories**.

It logs through [VolkLog](https://github.com/lyk64/VolkLog), which it finds at `$(SolutionDir)external\VolkLog\include`, so the consuming solution needs VolkLog as a submodule too.

```cpp
#include <chrono>
#include <thread>
#include <VolkHIDComms/hidcomms.hh>

int main() {
    volk::hid::Mouse mouse;
    mouse.connect();

    while (mouse.is_connecting())
        std::this_thread::sleep_for(std::chrono::milliseconds{ 10 });

    mouse.move(10, -5);
    mouse.press(volk::hid::Button::Left);
    mouse.release(volk::hid::Button::Left);
}
```

## Contributors
- **Creator:** [lyk64](https://github.com/lyk64)
- [Stipulations](https://github.com/Stipulations)

## License
This project is licensed under the MIT License - see the [LICENSE](LICENSE) file for details.
