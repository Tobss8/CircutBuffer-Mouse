#include "XD.h"
#include <cstdio>

// Must match the IOCTL codes in the kernel driver
#define IOCTL_CIRCBUF_INIT       CTL_CODE(FILE_DEVICE_UNKNOWN, 0x9DF, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_CIRCBUF_MOVE_MOUSE CTL_CODE(FILE_DEVICE_UNKNOWN, 0x9EF, METHOD_BUFFERED, FILE_ANY_ACCESS)

// Structure matching the kernel MOUSE_MOVE_REQUEST
#pragma pack(push, 1)
struct MouseMoveRequest
{
    LONG   deltaX;
    LONG   deltaY;
    USHORT buttonFlags;
    USHORT buttonData;
};
#pragma pack(pop)

HANDLE XD::s_hDevice = INVALID_HANDLE_VALUE;
bool   XD::s_driverInitialised = false;

bool XD::TryInitDriver()
{
    if (s_hDevice != INVALID_HANDLE_VALUE)
        return true;   // already opened

    // Open the symbolic link created by the driver
    s_hDevice = CreateFileW(
        L"\\\\.\\CircBuffer",
        GENERIC_READ | GENERIC_WRITE,
        0,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );

    if (s_hDevice == INVALID_HANDLE_VALUE)
    {
        printf("XD::TryInitDriver - CreateFile failed, error %lu\n", GetLastError());
        return false;
    }

    // Send the initialisation IOCTL to make the driver locate the mouse device
    DWORD bytesReturned = 0;
    BOOL  ok = DeviceIoControl(
        s_hDevice,
        IOCTL_CIRCBUF_INIT,
        nullptr, 0,
        nullptr, 0,
        &bytesReturned,
        nullptr
    );

    if (!ok)
    {
        printf("XD::TryInitDriver - IOCTL_CIRCBUF_INIT failed, error %lu\n", GetLastError());
        CloseHandle(s_hDevice);
        s_hDevice = INVALID_HANDLE_VALUE;
        return false;
    }

    s_driverInitialised = true;
    return true;
}

void XD::Shutdown()
{
    if (s_hDevice != INVALID_HANDLE_VALUE)
    {
        CloseHandle(s_hDevice);
        s_hDevice = INVALID_HANDLE_VALUE;
        s_driverInitialised = false;
    }
}

void XD::MouseEvent(LONG deltaX, LONG deltaY, ButtonFlags flags, USHORT buttonData)
{
    if (!s_driverInitialised)
    {
        // Auto initialise on first use if not already done
        if (!TryInitDriver())
            return;
    }

    MouseMoveRequest req;
    req.deltaX = deltaX;
    req.deltaY = deltaY;
    req.buttonFlags = static_cast<USHORT>(flags);
    req.buttonData = buttonData;

    DWORD bytesReturned = 0;
    BOOL  ok = DeviceIoControl(
        s_hDevice,
        IOCTL_CIRCBUF_MOVE_MOUSE,
        &req, sizeof(req),
        nullptr, 0,
        &bytesReturned,
        nullptr
    );

    if (!ok)
    {
        // Error is usually harmless; you may enable logging if required.
        // printf("MouseEvent failed, error %lu\n", GetLastError());
    }
}