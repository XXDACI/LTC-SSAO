#pragma once
#include <Windows.h>

// One foreground-only subscription for the duration of a viewport drag.
class RawMouse {
public:
    RawMouse() = default;
    RawMouse(const RawMouse&) = delete;
    RawMouse& operator=(const RawMouse&) = delete;
    ~RawMouse() { Stop(); }

    bool Start(HWND window);
    void Stop();
    bool Active() const { return window_ && !fallback_; }
    bool Read(float& dx, float& dy);

private:
    static LRESULT CALLBACK OnMessage(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    HWND window_ = nullptr;
    float dx_ = 0, dy_ = 0;
    bool fallback_ = false;
};
