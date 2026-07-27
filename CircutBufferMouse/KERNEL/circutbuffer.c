#include <ntddk.h>
#include <ntddmou.h>

#define CIRCBUF_DEVICE_NAME L"\\Device\\CircBuffer"
#define CIRCBUF_SYMBOLIC_NAME L"\\DosDevices\\CircBuffer"

#define IOCTL_CIRCBUF_INIT         CTL_CODE(FILE_DEVICE_UNKNOWN, 0x9DF, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_CIRCBUF_MOVE_MOUSE   CTL_CODE(FILE_DEVICE_UNKNOWN, 0x9EF, METHOD_BUFFERED, FILE_ANY_ACCESS)

// mouclass device extension offsets should work for all versions
#define MOUCLASS_DEVEXT_INPUT_COUNT      0x54
#define MOUCLASS_DEVEXT_DATA_QUEUE_BASE  0x68
#define MOUCLASS_DEVEXT_WRITE_POINTER    0x70
#define MOUCLASS_DEVEXT_READ_POINTER     0x78
#define MOUCLASS_DEVEXT_QUEUE_SIZE       0x88
#define MOUCLASS_DEVEXT_SPINLOCK         0x90
#define MOUCLASS_DEVEXT_PENDING_IRP      0x98

typedef struct _MOUSE_MOVE_REQUEST {
    LONG deltaX;
    LONG deltaY;
    USHORT buttonFlags;
    USHORT buttonData;
} MOUSE_MOVE_REQUEST, * PMOUSE_MOVE_REQUEST;

typedef struct _DRIVER_CONTEXT {
    PDEVICE_OBJECT ourDevice;
    PDEVICE_OBJECT mouseClassDevice;
    PFILE_OBJECT mouseFileObject;
    PVOID mouseDeviceExtension;
    BOOLEAN initialized;
} DRIVER_CONTEXT, * PDRIVER_CONTEXT;

static DRIVER_CONTEXT g_ctx = { 0 };

DRIVER_UNLOAD DriverUnload;
DRIVER_DISPATCH DispatchCreate;
DRIVER_DISPATCH DispatchClose;
DRIVER_DISPATCH DispatchIoctl;

NTSTATUS findMouseClassDevice(void) {
    NTSTATUS status;
    UNICODE_STRING deviceName;

    RtlInitUnicodeString(&deviceName, L"\\Device\\PointerClass0");

    status = IoGetDeviceObjectPointer(
        &deviceName,
        FILE_READ_ATTRIBUTES,
        &g_ctx.mouseFileObject,
        &g_ctx.mouseClassDevice
    );

    if (!NT_SUCCESS(status)) {
        return status;
    }

    g_ctx.mouseDeviceExtension = g_ctx.mouseClassDevice->DeviceExtension;

    // validate queue size
    ULONG queueSize = *(PULONG)((PUCHAR)g_ctx.mouseDeviceExtension + MOUCLASS_DEVEXT_QUEUE_SIZE);
    if (queueSize == 0 || queueSize > 0x100000) {
        ObDereferenceObject(g_ctx.mouseFileObject);
        g_ctx.mouseFileObject = NULL;
        g_ctx.mouseClassDevice = NULL;
        return STATUS_INVALID_PARAMETER;
    }

    g_ctx.initialized = TRUE;
    return STATUS_SUCCESS;
}

NTSTATUS injectMouseInput(LONG deltaX, LONG deltaY, USHORT buttonFlags, USHORT buttonData) {
    if (!g_ctx.initialized || !g_ctx.mouseDeviceExtension)
        return STATUS_DEVICE_NOT_READY;

    PUCHAR devExt = (PUCHAR)g_ctx.mouseDeviceExtension;
    PKSPIN_LOCK spinLock = (PKSPIN_LOCK)(devExt + MOUCLASS_DEVEXT_SPINLOCK);
    KIRQL oldIrql;

    MOUSE_INPUT_DATA inputData = { 0 };
    inputData.UnitId = 0;
    inputData.Flags = MOUSE_MOVE_RELATIVE;
    inputData.ButtonFlags = buttonFlags;
    inputData.ButtonData = buttonData;
    inputData.RawButtons = 0;
    inputData.LastX = deltaX;
    inputData.LastY = deltaY;
    inputData.ExtraInformation = 0;

    PIRP pendingIrp = NULL;
    PIO_STACK_LOCATION irpStack = NULL;
    ULONG bytesToCopy = 0;

    KeAcquireSpinLock(spinLock, &oldIrql);

    PLIST_ENTRY pendingQueue = (PLIST_ENTRY)(devExt + MOUCLASS_DEVEXT_PENDING_IRP);

    if (!IsListEmpty(pendingQueue)) {
        PLIST_ENTRY entry = RemoveHeadList(pendingQueue);
        pendingIrp = CONTAINING_RECORD(entry, IRP, Tail.Overlay.ListEntry);

        PDRIVER_CANCEL oldCancelRoutine = IoSetCancelRoutine(pendingIrp, NULL);

        if (oldCancelRoutine == NULL) {
            InsertHeadList(pendingQueue, entry);
            pendingIrp = NULL;
        }
        else {
            irpStack = IoGetCurrentIrpStackLocation(pendingIrp);
            ULONG bufferSize = irpStack->Parameters.Read.Length;

            bytesToCopy = sizeof(MOUSE_INPUT_DATA);
            if (bytesToCopy > bufferSize) {
                bytesToCopy = bufferSize;
            }

            PVOID irpBuffer = NULL;
            if (pendingIrp->MdlAddress != NULL) {
                irpBuffer = MmGetSystemAddressForMdlSafe(pendingIrp->MdlAddress, NormalPagePriority);
            }
            if (irpBuffer == NULL) {
                irpBuffer = pendingIrp->AssociatedIrp.SystemBuffer;
            }

            if (irpBuffer && bytesToCopy >= sizeof(MOUSE_INPUT_DATA)) {
                RtlCopyMemory(irpBuffer, &inputData, sizeof(MOUSE_INPUT_DATA));
            }
            else {
                bytesToCopy = 0;
            }
        }
    }

    if (pendingIrp == NULL) {
        PVOID queueBase = *(PVOID*)(devExt + MOUCLASS_DEVEXT_DATA_QUEUE_BASE);
        PVOID writePtr = *(PVOID*)(devExt + MOUCLASS_DEVEXT_WRITE_POINTER);
        ULONG queueSize = *(PULONG)(devExt + MOUCLASS_DEVEXT_QUEUE_SIZE);
        PULONG inputCount = (PULONG)(devExt + MOUCLASS_DEVEXT_INPUT_COUNT);

        if (!queueBase || !writePtr || queueSize == 0) {
            KeReleaseSpinLock(spinLock, oldIrql);
            return STATUS_INVALID_DEVICE_STATE;
        }

        ULONG currentCount = *inputCount;
        ULONG maxEntries = queueSize / sizeof(MOUSE_INPUT_DATA);

        if (currentCount >= maxEntries - 1) {
            KeReleaseSpinLock(spinLock, oldIrql);
            return STATUS_INSUFFICIENT_RESOURCES;
        }

        PMOUSE_INPUT_DATA bufEntry = (PMOUSE_INPUT_DATA)writePtr;
        *bufEntry = inputData;

        PVOID newWritePtr = (PUCHAR)writePtr + sizeof(MOUSE_INPUT_DATA);
        PVOID bufferEnd = (PUCHAR)queueBase + queueSize;

        if (newWritePtr >= bufferEnd) {
            newWritePtr = queueBase;
        }

        *(PVOID*)(devExt + MOUCLASS_DEVEXT_WRITE_POINTER) = newWritePtr;
        (*inputCount)++;
    }

    KeReleaseSpinLock(spinLock, oldIrql);

    if (pendingIrp != NULL) {
        pendingIrp->IoStatus.Status = STATUS_SUCCESS;
        pendingIrp->IoStatus.Information = bytesToCopy;
        IoCompleteRequest(pendingIrp, IO_MOUSE_INCREMENT);
    }

    return STATUS_SUCCESS;
}

NTSTATUS DispatchCreate(PDEVICE_OBJECT DeviceObject, PIRP Irp) {
    UNREFERENCED_PARAMETER(DeviceObject);
    Irp->IoStatus.Status = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

NTSTATUS DispatchClose(PDEVICE_OBJECT DeviceObject, PIRP Irp) {
    UNREFERENCED_PARAMETER(DeviceObject);
    Irp->IoStatus.Status = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

NTSTATUS DispatchIoctl(PDEVICE_OBJECT DeviceObject, PIRP Irp) {
    UNREFERENCED_PARAMETER(DeviceObject);

    PIO_STACK_LOCATION irpSp = IoGetCurrentIrpStackLocation(Irp);
    NTSTATUS status = STATUS_SUCCESS;

    switch (irpSp->Parameters.DeviceIoControl.IoControlCode) {
    case IOCTL_CIRCBUF_INIT: {
        if (!g_ctx.initialized) {
            status = findMouseClassDevice();
        }
        break;
    }

    case IOCTL_CIRCBUF_MOVE_MOUSE: {
        if (irpSp->Parameters.DeviceIoControl.InputBufferLength < sizeof(MOUSE_MOVE_REQUEST)) {
            status = STATUS_BUFFER_TOO_SMALL;
            break;
        }

        PMOUSE_MOVE_REQUEST req = (PMOUSE_MOVE_REQUEST)Irp->AssociatedIrp.SystemBuffer;
        status = injectMouseInput(req->deltaX, req->deltaY, req->buttonFlags, req->buttonData);
        break;
    }

    default:
        status = STATUS_INVALID_DEVICE_REQUEST;
        break;
    }

    Irp->IoStatus.Status = status;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return status;
}

void DriverUnload(PDRIVER_OBJECT DriverObject) {
    UNREFERENCED_PARAMETER(DriverObject);

    if (g_ctx.mouseFileObject) {
        ObDereferenceObject(g_ctx.mouseFileObject);
        g_ctx.mouseFileObject = NULL;
    }

    UNICODE_STRING symLink;
    RtlInitUnicodeString(&symLink, CIRCBUF_SYMBOLIC_NAME);
    IoDeleteSymbolicLink(&symLink);

    if (g_ctx.ourDevice) {
        IoDeleteDevice(g_ctx.ourDevice);
    }
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
    UNREFERENCED_PARAMETER(RegistryPath);

    NTSTATUS status;
    UNICODE_STRING deviceName, symLink;

    RtlInitUnicodeString(&deviceName, CIRCBUF_DEVICE_NAME);
    RtlInitUnicodeString(&symLink, CIRCBUF_SYMBOLIC_NAME);

    status = IoCreateDevice(
        DriverObject,
        0,
        &deviceName,
        FILE_DEVICE_UNKNOWN,
        FILE_DEVICE_SECURE_OPEN,
        FALSE,
        &g_ctx.ourDevice
    );

    if (!NT_SUCCESS(status)) {
        return status;
    }

    status = IoCreateSymbolicLink(&symLink, &deviceName);
    if (!NT_SUCCESS(status)) {
        IoDeleteDevice(g_ctx.ourDevice);
        return status;
    }

    DriverObject->DriverUnload = DriverUnload;
    DriverObject->MajorFunction[IRP_MJ_CREATE] = DispatchCreate;
    DriverObject->MajorFunction[IRP_MJ_CLOSE] = DispatchClose;
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = DispatchIoctl;

    return STATUS_SUCCESS;
}