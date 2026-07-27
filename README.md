# CircBuffer
## Since there are so many signals on this protocol not all of em can be checked ;)

Kernel mode Windows driver for mouse input injection using the internal `mouclass` circular buffer

## Features

* Mouse movement injection
* Mouse button support
* Direct communication with `PointerClass0`
* IOCTL interface for usermode communication
* Relative mouse movement support
* Lightweight implementation

## IOCTL Codes

```cpp
IOCTL_CIRCBUF_INIT
IOCTL_CIRCBUF_MOVE_MOUSE
```

## Device Names

```cpp
\\Device\\CircBuffer
\\DosDevices\\CircBuffer
```

## Mouse Request Structure

```cpp
typedef struct _MOUSE_MOVE_REQUEST {
    LONG deltaX;
    LONG deltaY;
    USHORT buttonFlags;
    USHORT buttonData;
} MOUSE_MOVE_REQUEST;
```

## Supported Button Flags

* Left Button
* Right Button
* Middle Button
* XButton1
* XButton2

## Build

* Visual Studio 2022
* Windows Driver Kit (WDK)
* Kernel Mode Driver

## Notes

* Works with relative mouse movement
* Uses `MOUSE_INPUT_DATA`
* Accesses mouclass device extension fields directly
* Queue size validation included

## Warning

This project accesses undocumented internal structures and offsets.
Windows updates may change compatibility.


You'll need a cert for the driver :)