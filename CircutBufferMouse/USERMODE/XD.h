#pragma once

#include <Windows.h>

// Button flags that match the kernel's MOUSE_INPUT_DATA ButtonFlags field
enum class ButtonFlags : USHORT
{
    None = 0x0000,
    LeftButtonDown = 0x0001,   // MOUSE_LEFT_BUTTON_DOWN
    LeftButtonUp = 0x0002,   // MOUSE_LEFT_BUTTON_UP
    RightButtonDown = 0x0004,   // MOUSE_RIGHT_BUTTON_DOWN
    RightButtonUp = 0x0008,   // MOUSE_RIGHT_BUTTON_UP
    MiddleButtonDown = 0x0010,   // MOUSE_MIDDLE_BUTTON_DOWN
    MiddleButtonUp = 0x0020,   // MOUSE_MIDDLE_BUTTON_UP
    XButton1Down = 0x0040,   // MOUSE_XBUTTON1_DOWN
    XButton1Up = 0x0080,   // MOUSE_XBUTTON1_UP
    XButton2Down = 0x0100,   // MOUSE_XBUTTON2_DOWN
    XButton2Up = 0x0200,   // MOUSE_XBUTTON2_UP
    Wheel = 0x0400,   // MOUSE_WHEEL (use ButtonData for delta)
    HWheel = 0x0800    // MOUSE_HWHEEL
};

class XD
{
public:
    // Opens the \\.\CircBuffer device and sends the IOCTL_CIRCBUF_INIT.
    // Returns true if the driver is successfully initialised.
    // Safe to call multiple times.
    static bool TryInitDriver();

    // Closes the device handle. Safe to call multiple times.
    static void Shutdown();

    // Inject a relative mouse movement or button event.
    // deltaX, deltaY: relative movement counts.
    // flags: button action (e.g., ButtonFlags::LeftButtonDown).
    // buttonData: additional data for wheel events (default 0).
    static void MouseEvent(LONG deltaX, LONG deltaY, ButtonFlags flags, USHORT buttonData = 0);

private:
    static HANDLE s_hDevice;
    static bool   s_driverInitialised;
};