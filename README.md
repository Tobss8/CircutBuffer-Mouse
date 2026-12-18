# CircBuffer Mouse

A Windows kernel-mode driver that injects mouse input directly into the internal `mouclass` circular buffer. A usermode program sends movement and button data through an IOCTL interface, and the driver writes it straight into `PointerClass0` as if it came from a real mouse.

> Note: not every signal on this protocol can be checked.

---

## How it works

```mermaid
flowchart TD
    U["Usermode app"] -->|"IOCTL_CIRCBUF_INIT"| D["CircBuffer driver"]
    U -->|"IOCTL_CIRCBUF_MOVE_MOUSE<br/>+ MOUSE_MOVE_REQUEST"| D
    D -->|"validate queue size"| V{"Buffer ok?"}
    V -->|"no"| X["Reject request"]
    V -->|"yes"| M["Build MOUSE_INPUT_DATA"]
    M -->|"write to circular buffer"| P["PointerClass0 / mouclass"]
    P --> S["Windows input stack"]
    S --> C["Cursor moves on screen"]
```

The usermode side opens the device, initializes it once, then sends one request per movement. The driver turns each request into a `MOUSE_INPUT_DATA` entry and pushes it into the mouclass device extension's circular buffer, so Windows handles it like normal mouse input.

---

## Features

- Relative mouse movement injection
- Mouse button support (left, right, middle, XButton1, XButton2)
- Direct communication with `PointerClass0`
- IOCTL interface for usermode communication
- Lightweight implementation

---

## IOCTL interface

| IOCTL | Purpose |
|---|---|
| `IOCTL_CIRCBUF_INIT` | Set up access to the mouclass buffer. Call once before moving the mouse. |
| `IOCTL_CIRCBUF_MOVE_MOUSE` | Send one movement/button request. |

**Device names**

```
\Device\CircBuffer
\DosDevices\CircBuffer
```

**Request structure**

```c
typedef struct _MOUSE_MOVE_REQUEST {
    LONG   deltaX;        // relative movement on X
    LONG   deltaY;        // relative movement on Y
    USHORT buttonFlags;   // which button event (see table)
    USHORT buttonData;    // extra data, e.g. wheel
} MOUSE_MOVE_REQUEST;
```

**Button flags**

| Flag | Button |
|---|---|
| Left | Left mouse button |
| Right | Right mouse button |
| Middle | Middle mouse button |
| XButton1 | Side button 1 |
| XButton2 | Side button 2 |

---

## Build

1. Open the project in **Visual Studio 2022**.
2. Install the **Windows Driver Kit (WDK)**.
3. Build it as a kernel-mode driver.
4. Sign the driver with a certificate. Without a valid signature Windows will not load it (or you need test signing enabled).

---

## Notes

- Works with relative mouse movement and uses `MOUSE_INPUT_DATA`.
- Accesses mouclass device extension fields directly.
- Includes queue size validation before writing to the buffer.

---

## Warning

This driver relies on **undocumented internal structures and offsets**. A Windows update can change those offsets and break the driver at any time. Use it only for learning and testing on a machine you control. Loading an unsigned or broken kernel driver can crash the system (BSOD).