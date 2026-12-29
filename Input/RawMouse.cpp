#include "RawMouse.h"
#include <CommCtrl.h>
#include <hidusage.h>
#include <utility>

#pragma comment(lib, "Comctl32.lib")

bool RawMouse::Start(HWND window)
{
    Stop();
    if (!window) return false;
    const auto id = reinterpret_cast<UINT_PTR>(this);
    if (!SetWindowSubclass(window, OnMessage, id, id)) return false;
    RAWINPUTDEVICE mouse{HID_USAGE_PAGE_GENERIC, HID_USAGE_GENERIC_MOUSE, 0, window};
    if (!RegisterRawInputDevices(&mouse, 1, sizeof(mouse))) {
        RemoveWindowSubclass(window, OnMessage, id);
        return false;
    }
    window_ = window;
    return true;
}

void RawMouse::Stop()
{
    if (window_) {
        RAWINPUTDEVICE mouse{HID_USAGE_PAGE_GENERIC, HID_USAGE_GENERIC_MOUSE, RIDEV_REMOVE, nullptr};
        RegisterRawInputDevices(&mouse, 1, sizeof(mouse));
        RemoveWindowSubclass(window_, OnMessage, reinterpret_cast<UINT_PTR>(this));
    }
    window_ = nullptr;
    fallback_ = false;
    dx_ = dy_ = 0;
}

bool RawMouse::Read(float& dx, float& dy)
{
    if (!Active()) return false;
    dx = std::exchange(dx_, 0.0f);
    dy = std::exchange(dy_, 0.0f);
    return true;
}

LRESULT CALLBACK RawMouse::OnMessage(HWND window, UINT msg, WPARAM w, LPARAM l,
                                     UINT_PTR, DWORD_PTR data)
{
    auto& self = *reinterpret_cast<RawMouse*>(data);
    if (msg == WM_INPUT && self.Active() && GetFocus() == window) {
        RAWINPUT packet{};
        UINT bytes = sizeof(packet);
        const UINT read = GetRawInputData(reinterpret_cast<HRAWINPUT>(l), RID_INPUT, &packet,
                                          &bytes, sizeof(RAWINPUTHEADER));
        if (read == UINT(-1)) {
            self.fallback_ = true;
        } else if (packet.header.dwType == RIM_TYPEMOUSE) {
            const auto& mouse = packet.data.mouse;
            if (mouse.usFlags & MOUSE_MOVE_ABSOLUTE) {
                // Tablets and remote desktops can report absolute positions instead of counts.
                self.fallback_ = true;
            } else {
                self.dx_ += float(mouse.lLastX);
                self.dy_ += float(mouse.lLastY);
            }
        }
    } else if (msg == WM_KILLFOCUS || msg == WM_NCDESTROY) {
        self.Stop();
    }
    // FreeGLUT must still receive buttons, wheel and ordinary UI events.
    return DefSubclassProc(window, msg, w, l);
}
