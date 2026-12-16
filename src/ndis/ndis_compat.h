/*
 * src/ndis/ndis_compat.h - the NDIS 6.20 subset this driver needs.
 *
 * WHY THIS FILE EXISTS
 * --------------------
 * The driver is cross built with MinGW-w64 on Linux.  MinGW ships a DDK that
 * stops at NDIS 5.1 (ddk/ndis.h has NDIS_MINIPORT_CHARACTERISTICS, not the
 * NDIS 6 miniport driver characteristics), and the real WDK cannot be
 * compiled by GCC: its headers reject non-MSVC compilers on purpose.  This
 * file therefore restates exactly the handful of NDIS 6.20 declarations the
 * driver uses.
 *
 * HOW IT WAS WRITTEN (do not "improve" it from memory)
 * ---------------------------------------------------
 * Every declaration below was transcribed from the reference headers of
 * Windows Driver Kit 10.0.26100.0 (km/ndis.h, shared/ntddndis.h,
 * shared/ndis/ headers, shared/ifdef.h) and the Microsoft Learn DDI pages.
 * The values that matter for the ABI are recorded in docs/NDIS_ABI.md
 * together with the way they were checked.  When a newer WDK appears, diff
 * this file against it instead of guessing.
 *
 * The structure layout is locked by the static assertions at the bottom of the
 * file; tests/test_ndis_abi.c verifies it on the build host as well.
 *
 * IWI_ABI_HOST_TEST
 *   Defined only by the native unit tests, where <ntddk.h> is unavailable.
 *   It supplies Windows-sized integer typedefs instead, so the ABI checks can
 *   run on Linux.
 */
#ifndef IWI_NDIS_COMPAT_H
#define IWI_NDIS_COMPAT_H

#include <stddef.h>

#ifdef IWI_ABI_HOST_TEST

#include <stdint.h>

typedef uint8_t UCHAR;
typedef uint8_t *PUCHAR;
typedef uint16_t USHORT;
typedef uint16_t *PUSHORT;
typedef uint32_t ULONG;
typedef uint32_t *PULONG;
typedef int32_t LONG;
typedef int32_t *PLONG;
typedef uint64_t ULONG64;
typedef uint64_t *PULONG64;
typedef void VOID;
typedef void *PVOID;
typedef char CHAR;
typedef char *PCHAR;
typedef const char *PCSTR;
typedef int BOOLEAN;
typedef int *PBOOLEAN;
typedef int32_t INT32;
typedef uint32_t UINT32;
typedef int32_t NTSTATUS;
typedef uint32_t ULONG_PTR;

#define NTAPI
#define FORCEINLINE static inline
#define DECLSPEC_ALIGN(x) __attribute__((aligned(x)))

#else /* kernel build */

#include <ntddk.h>
#include <dpfilter.h>

#endif /* IWI_ABI_HOST_TEST */

/* Opaque kernel objects referenced by the prototypes below.  The kernel
 * build gets the real definitions from <ntddk.h>; the host build only needs
 * the declarations to be visible so -Werror does not reject the pointers. */
struct _DRIVER_OBJECT;
struct _UNICODE_STRING;
struct _NET_BUFFER_LIST;

/* ------------------------------------------------------------------------- */
/* Base NDIS types (WDK: shared/ndis/types.h)                                 */
/* ------------------------------------------------------------------------- */

typedef PVOID NDIS_HANDLE;
typedef PVOID *PNDIS_HANDLE;

/* WDK: "typedef int NDIS_STATUS" - 32 bit signed, not NTSTATUS-typed.
 * LONG is used because <ntddk.h> does not pull in <stdint.h>; both are 32 bit
 * on every supported target. */
typedef LONG NDIS_STATUS;
typedef NDIS_STATUS *PNDIS_STATUS;

typedef ULONG NET_IFINDEX;
typedef ULONG *PNET_IFINDEX;

/* WDK: shared/ifdef.h - one 64 bit value, bitfields are 24/24/16. */
typedef union _NET_LUID_LH {
    ULONG64 Value;
    struct {
        ULONG64 Reserved : 24;
        ULONG64 NetLuidIndex : 24;
        ULONG64 IfType : 16;
    } Info;
} NET_LUID, *PNET_LUID;

/* ------------------------------------------------------------------------- */
/* Object headers and object type values (WDK: shared/ntddndis.h)             */
/* ------------------------------------------------------------------------- */

typedef struct _NDIS_OBJECT_HEADER {
    UCHAR Type;
    UCHAR Revision;
    USHORT Size;
} NDIS_OBJECT_HEADER, *PNDIS_OBJECT_HEADER;

#define NDIS_OBJECT_REVISION_1 1

#define NDIS_OBJECT_TYPE_DEFAULT 0x80
#define NDIS_OBJECT_TYPE_MINIPORT_INIT_PARAMETERS 0x81
#define NDIS_OBJECT_TYPE_MINIPORT_INTERRUPT 0x84
#define NDIS_OBJECT_TYPE_MINIPORT_DRIVER_CHARACTERISTICS 0x8A
#define NDIS_OBJECT_TYPE_MINIPORT_ADAPTER_REGISTRATION_ATTRIBUTES 0x9E
#define NDIS_OBJECT_TYPE_MINIPORT_ADAPTER_GENERAL_ATTRIBUTES 0x9F
#define NDIS_OBJECT_TYPE_MINIPORT_ADAPTER_NATIVE_802_11_ATTRIBUTES 0xA1

/* ------------------------------------------------------------------------- */
/* Status codes (WDK: ndis/status.h; NTSTATUS values from ntstatus.h)         */
/* ------------------------------------------------------------------------- */

#ifndef STATUS_SUCCESS
#define STATUS_SUCCESS ((NTSTATUS)0x00000000L)
#endif
#ifndef STATUS_PENDING
#define STATUS_PENDING ((NTSTATUS)0x00000103L)
#endif
#ifndef STATUS_UNSUCCESSFUL
#define STATUS_UNSUCCESSFUL ((NTSTATUS)0xC0000001L)
#endif
#ifndef STATUS_INVALID_PARAMETER
#define STATUS_INVALID_PARAMETER ((NTSTATUS)0xC000000DL)
#endif
#ifndef STATUS_INSUFFICIENT_RESOURCES
#define STATUS_INSUFFICIENT_RESOURCES ((NTSTATUS)0xC000009AL)
#endif
#ifndef STATUS_NOT_SUPPORTED
#define STATUS_NOT_SUPPORTED ((NTSTATUS)0xC00000BBL)
#endif
#ifndef STATUS_NOT_IMPLEMENTED
#define STATUS_NOT_IMPLEMENTED ((NTSTATUS)0xC0000002L)
#endif

#define NDIS_STATUS_SUCCESS ((NDIS_STATUS)STATUS_SUCCESS)
#define NDIS_STATUS_PENDING ((NDIS_STATUS)STATUS_PENDING)
#define NDIS_STATUS_FAILURE ((NDIS_STATUS)STATUS_UNSUCCESSFUL)
#define NDIS_STATUS_NOT_SUPPORTED ((NDIS_STATUS)STATUS_NOT_SUPPORTED)
#define NDIS_STATUS_NOT_ACCEPTED ((NDIS_STATUS)0x00010003L)
#define NDIS_STATUS_BAD_CHARACTERISTICS ((NDIS_STATUS)0xC0010005L)

/* ------------------------------------------------------------------------- */
/* Enumerations used by the callbacks (WDK: km/ndis.h)                        */
/* ------------------------------------------------------------------------- */

typedef enum _NDIS_HALT_ACTION {
    NdisHaltDeviceDisabled = 0,
    NdisHaltDeviceInstanceDeInitialized,
    NdisHaltDevicePoweredDown,
    NdisHaltDeviceSurpriseRemoved,
    NdisHaltDeviceFailed,
    NdisHaltDeviceInitializationFailed,
    NdisHaltDeviceStopped
} NDIS_HALT_ACTION, *PNDIS_HALT_ACTION;

typedef enum _NDIS_SHUTDOWN_ACTION {
    NdisShutdownPowerOff = 0,
    NdisShutdownBugCheck
} NDIS_SHUTDOWN_ACTION, *PNDIS_SHUTDOWN_ACTION;

typedef enum _NDIS_DEVICE_PNP_EVENT {
    NdisDevicePnPEventQueryRemoved = 0,
    NdisDevicePnPEventRemoved,
    NdisDevicePnPEventSurpriseRemoved,
    NdisDevicePnPEventQueryStopped,
    NdisDevicePnPEventStopped,
    NdisDevicePnPEventPowerProfileChanged,
    NdisDevicePnPEventFilterListChanged,
    NdisDevicePnPEventMaximum
} NDIS_DEVICE_PNP_EVENT, *PNDIS_DEVICE_PNP_EVENT;

/* ------------------------------------------------------------------------- */
/* Initialisation parameters (WDK: km/ndis.h, revision 1)                     */
/* ------------------------------------------------------------------------- */

typedef struct _NDIS_MINIPORT_INIT_PARAMETERS {
    NDIS_OBJECT_HEADER Header;
    ULONG Flags;
    struct _NDIS_RESOURCE_LIST *AllocatedResources;
    NDIS_HANDLE IMDeviceInstanceContext;
    NDIS_HANDLE MiniportAddDeviceContext;
    NET_IFINDEX IfIndex;
    NET_LUID NetLuid;
    struct _NDIS_PORT_AUTHENTICATION_PARAMETERS *DefaultPortAuthStates;
    struct _NDIS_PCI_DEVICE_CUSTOM_PROPERTIES *PciDeviceCustomProperties;
} NDIS_MINIPORT_INIT_PARAMETERS, *PNDIS_MINIPORT_INIT_PARAMETERS;

#define NDIS_MINIPORT_INIT_PARAMETERS_REVISION_1 1

/* ------------------------------------------------------------------------- */
/* Miniport callbacks.  Signatures copied from km/ndis.h; every NDIS callback */
/* is __stdcall (NTAPI) on x86.                                               */
/* ------------------------------------------------------------------------- */

typedef ULONG NDIS_PORT_NUMBER;
typedef ULONG *PNDIS_PORT_NUMBER;

typedef struct _NDIS_OID_REQUEST NDIS_OID_REQUEST, *PNDIS_OID_REQUEST;
typedef struct _NDIS_MINIPORT_RESTART_PARAMETERS NDIS_MINIPORT_RESTART_PARAMETERS,
    *PNDIS_MINIPORT_RESTART_PARAMETERS;
typedef struct _NDIS_MINIPORT_PAUSE_PARAMETERS NDIS_MINIPORT_PAUSE_PARAMETERS,
    *PNDIS_MINIPORT_PAUSE_PARAMETERS;

/* WDK: km/ndis.h, NET_DEVICE_PNP_EVENT_REVISION_1. */
typedef struct _NET_DEVICE_PNP_EVENT {
    NDIS_OBJECT_HEADER Header;
    NDIS_PORT_NUMBER PortNumber;
    NDIS_DEVICE_PNP_EVENT DevicePnPEvent;
    PVOID InformationBuffer;
    ULONG InformationBufferLength;
    UCHAR NdisReserved[2 * sizeof(PVOID)];
} NET_DEVICE_PNP_EVENT, *PNET_DEVICE_PNP_EVENT;

typedef struct _NDIS_CONFIGURATION_OBJECT *PNDIS_CONFIGURATION_OBJECT;

typedef VOID (*SET_OPTIONS)(NDIS_HANDLE NdisDriverHandle,
                            NDIS_HANDLE DriverContext);

typedef NDIS_STATUS(NTAPI *MINIPORT_INITIALIZE_HANDLER)(
    NDIS_HANDLE NdisMiniportHandle, NDIS_HANDLE MiniportDriverContext,
    PNDIS_MINIPORT_INIT_PARAMETERS MiniportInitParameters);

typedef VOID(NTAPI *MINIPORT_HALT_HANDLER)(NDIS_HANDLE MiniportAdapterContext,
                                           NDIS_HALT_ACTION HaltAction);

typedef VOID(NTAPI *MINIPORT_DRIVER_UNLOAD)(struct _DRIVER_OBJECT *DriverObject);

typedef NDIS_STATUS(NTAPI *MINIPORT_PAUSE_HANDLER)(
    NDIS_HANDLE MiniportAdapterContext,
    PNDIS_MINIPORT_PAUSE_PARAMETERS PauseParameters);

typedef NDIS_STATUS(NTAPI *MINIPORT_RESTART_HANDLER)(
    NDIS_HANDLE MiniportAdapterContext,
    PNDIS_MINIPORT_RESTART_PARAMETERS RestartParameters);

typedef NDIS_STATUS(NTAPI *MINIPORT_OID_REQUEST_HANDLER)(
    NDIS_HANDLE MiniportAdapterContext, PNDIS_OID_REQUEST OidRequest);

typedef VOID(NTAPI *MINIPORT_SEND_NET_BUFFER_LISTS_HANDLER)(
    NDIS_HANDLE MiniportAdapterContext, struct _NET_BUFFER_LIST *NetBufferList,
    ULONG SendFlags);

typedef VOID(NTAPI *MINIPORT_RETURN_NET_BUFFER_LISTS_HANDLER)(
    NDIS_HANDLE MiniportAdapterContext,
    struct _NET_BUFFER_LIST *NetBufferLists, ULONG ReturnFlags);

typedef VOID(NTAPI *MINIPORT_CANCEL_SEND_HANDLER)(
    NDIS_HANDLE MiniportAdapterContext, PVOID CancelId);

typedef BOOLEAN(NTAPI *MINIPORT_CHECK_FOR_HANG_HANDLER)(
    NDIS_HANDLE MiniportAdapterContext);

typedef NDIS_STATUS(NTAPI *MINIPORT_RESET_HANDLER)(
    NDIS_HANDLE MiniportAdapterContext, PBOOLEAN AddressingReset);

typedef VOID(NTAPI *MINIPORT_DEVICE_PNP_EVENT_NOTIFY_HANDLER)(
    NDIS_HANDLE MiniportAdapterContext, PNET_DEVICE_PNP_EVENT NetDevicePnPEvent);

typedef VOID(NTAPI *MINIPORT_SHUTDOWN_HANDLER)(
    NDIS_HANDLE MiniportAdapterContext, NDIS_SHUTDOWN_ACTION ShutdownAction);

typedef VOID(NTAPI *MINIPORT_CANCEL_OID_REQUEST_HANDLER)(
    NDIS_HANDLE MiniportAdapterContext, PVOID RequestId);

typedef NDIS_STATUS(NTAPI *MINIPORT_DIRECT_OID_REQUEST_HANDLER)(
    NDIS_HANDLE MiniportAdapterContext, PNDIS_OID_REQUEST OidRequest);

typedef VOID(NTAPI *MINIPORT_CANCEL_DIRECT_OID_REQUEST_HANDLER)(
    NDIS_HANDLE MiniportAdapterContext, PVOID RequestId);

/* ------------------------------------------------------------------------- */
/* Driver characteristics (WDK: km/ndis.h, revision 2 = NDIS 6.1+ layout)     */
/* ------------------------------------------------------------------------- */

#define NDIS_MINIPORT_DRIVER_CHARACTERISTICS_REVISION_1 1
#define NDIS_MINIPORT_DRIVER_CHARACTERISTICS_REVISION_2 2

typedef struct _NDIS_MINIPORT_DRIVER_CHARACTERISTICS {
    NDIS_OBJECT_HEADER Header;
    UCHAR MajorNdisVersion;
    UCHAR MinorNdisVersion;
    UCHAR MajorDriverVersion;
    UCHAR MinorDriverVersion;
    ULONG Flags;
    SET_OPTIONS SetOptionsHandler;
    MINIPORT_INITIALIZE_HANDLER InitializeHandlerEx;
    MINIPORT_HALT_HANDLER HaltHandlerEx;
    MINIPORT_DRIVER_UNLOAD UnloadHandler;
    MINIPORT_PAUSE_HANDLER PauseHandler;
    MINIPORT_RESTART_HANDLER RestartHandler;
    MINIPORT_OID_REQUEST_HANDLER OidRequestHandler;
    MINIPORT_SEND_NET_BUFFER_LISTS_HANDLER SendNetBufferListsHandler;
    MINIPORT_RETURN_NET_BUFFER_LISTS_HANDLER ReturnNetBufferListsHandler;
    MINIPORT_CANCEL_SEND_HANDLER CancelSendHandler;
    MINIPORT_CHECK_FOR_HANG_HANDLER CheckForHangHandlerEx;
    MINIPORT_RESET_HANDLER ResetHandlerEx;
    MINIPORT_DEVICE_PNP_EVENT_NOTIFY_HANDLER DevicePnPEventNotifyHandler;
    MINIPORT_SHUTDOWN_HANDLER ShutdownHandlerEx;
    MINIPORT_CANCEL_OID_REQUEST_HANDLER CancelOidRequestHandler;
    MINIPORT_DIRECT_OID_REQUEST_HANDLER DirectOidRequestHandler;
    MINIPORT_CANCEL_DIRECT_OID_REQUEST_HANDLER CancelDirectOidRequestHandler;
} NDIS_MINIPORT_DRIVER_CHARACTERISTICS,
    *PNDIS_MINIPORT_DRIVER_CHARACTERISTICS;

/* ------------------------------------------------------------------------- */
/* NDIS entry points used by the driver (WDK: km/ndis.h)                      */
/* ------------------------------------------------------------------------- */

NDIS_STATUS NTAPI NdisMRegisterMiniportDriver(
    struct _DRIVER_OBJECT *DriverObject, struct _UNICODE_STRING *RegistryPath,
    NDIS_HANDLE MiniportDriverContext,
    PNDIS_MINIPORT_DRIVER_CHARACTERISTICS MiniportDriverCharacteristics,
    PNDIS_HANDLE NdisMiniportDriverHandle);

VOID NTAPI NdisMDeregisterMiniportDriver(NDIS_HANDLE NdisMiniportDriverHandle);

/* Declared here only because MiniportInitializeEx may log them; the actual
 * resource mapping starts in Stage 1 (AGENTS.md milestone 1). */
VOID NTAPI NdisMSleep(ULONG MicrosecondsToSleep);

#ifndef IWI_ABI_HOST_TEST
/*
 * Stage 1 resource access (WDK: km/ndis.h).  KPROCESSOR_MODE/IRQL rules:
 * NdisMGetDeviceProperty and NdisMMapIoSpace are called from
 * MiniportInitializeEx at PASSIVE_LEVEL.  NDIS_PHYSICAL_ADDRESS is the same
 * LARGE_INTEGER layout Windows uses for a translated PCI BAR address.
 */
typedef LARGE_INTEGER NDIS_PHYSICAL_ADDRESS;

VOID NTAPI NdisMGetDeviceProperty(
    NDIS_HANDLE MiniportAdapterHandle,
    struct _DEVICE_OBJECT **PhysicalDeviceObject,
    struct _DEVICE_OBJECT **FunctionalDeviceObject,
    struct _DEVICE_OBJECT **NextDeviceObject,
    struct _CM_RESOURCE_LIST **AllocatedResources,
    struct _CM_RESOURCE_LIST **AllocatedResourcesTranslated);

NDIS_STATUS NTAPI NdisMMapIoSpace(PVOID *VirtualAddress,
                                  NDIS_HANDLE MiniportAdapterHandle,
                                  NDIS_PHYSICAL_ADDRESS PhysicalAddress,
                                  ULONG Length);

VOID NTAPI NdisMUnmapIoSpace(NDIS_HANDLE MiniportAdapterHandle,
                             PVOID VirtualAddress, ULONG Length);
#endif /* !IWI_ABI_HOST_TEST */

/* ------------------------------------------------------------------------- */
/* ABI self-check                                                             */
/*                                                                            */
/* The expected sizes follow from the field list above and the Windows ABI    */
/* (4 byte pointers on x86, 8 byte pointers and 8 byte alignment on x64).    */
/* They are asserted here so a later edit cannot silently change the layout,  */
/* and tests/test_ndis_abi.c re-checks them on the build host.               */
/* ------------------------------------------------------------------------- */

#if defined(_M_AMD64) || defined(__x86_64__)
#define IWI_ABI_SIZE_DRIVER_CHARACTERISTICS 0x98
#define IWI_ABI_SIZE_INIT_PARAMETERS 0x40
#else
#define IWI_ABI_SIZE_DRIVER_CHARACTERISTICS 0x50
#define IWI_ABI_SIZE_INIT_PARAMETERS 0x28
#endif

_Static_assert(sizeof(NDIS_OBJECT_HEADER) == 4, "NDIS_OBJECT_HEADER must be 4 bytes");
_Static_assert(sizeof(NDIS_MINIPORT_DRIVER_CHARACTERISTICS) ==
                   IWI_ABI_SIZE_DRIVER_CHARACTERISTICS,
               "NDIS_MINIPORT_DRIVER_CHARACTERISTICS layout drifted");
_Static_assert(sizeof(NDIS_MINIPORT_INIT_PARAMETERS) ==
                   IWI_ABI_SIZE_INIT_PARAMETERS,
               "NDIS_MINIPORT_INIT_PARAMETERS layout drifted");
_Static_assert(sizeof(NET_LUID) == 8, "NET_LUID must be 8 bytes");

#if defined(_M_AMD64) || defined(__x86_64__)
_Static_assert(offsetof(NDIS_MINIPORT_DRIVER_CHARACTERISTICS, Flags) == 8,
               "x64: Flags offset");
_Static_assert(offsetof(NDIS_MINIPORT_DRIVER_CHARACTERISTICS,
                        SetOptionsHandler) == 16,
               "x64: first callback offset");
_Static_assert(offsetof(NDIS_MINIPORT_DRIVER_CHARACTERISTICS,
                        CancelDirectOidRequestHandler) == 144,
               "x64: last callback offset");
_Static_assert(offsetof(NDIS_MINIPORT_INIT_PARAMETERS, IfIndex) == 32,
               "x64: IfIndex offset");
_Static_assert(offsetof(NDIS_MINIPORT_INIT_PARAMETERS, NetLuid) == 40,
               "x64: NetLuid offset");
#else
_Static_assert(offsetof(NDIS_MINIPORT_DRIVER_CHARACTERISTICS, Flags) == 8,
               "x86: Flags offset");
_Static_assert(offsetof(NDIS_MINIPORT_DRIVER_CHARACTERISTICS,
                        SetOptionsHandler) == 12,
               "x86: first callback offset");
_Static_assert(offsetof(NDIS_MINIPORT_DRIVER_CHARACTERISTICS,
                        CancelDirectOidRequestHandler) == 76,
               "x86: last callback offset");
_Static_assert(offsetof(NDIS_MINIPORT_INIT_PARAMETERS, IfIndex) == 20,
               "x86: IfIndex offset");
_Static_assert(offsetof(NDIS_MINIPORT_INIT_PARAMETERS, NetLuid) == 24,
               "x86: NetLuid offset");
#endif
_Static_assert(sizeof(((NDIS_MINIPORT_DRIVER_CHARACTERISTICS *)0)
                        ->DirectOidRequestHandler) > 0,
               "DirectOidRequestHandler must exist");

#endif /* IWI_NDIS_COMPAT_H */
