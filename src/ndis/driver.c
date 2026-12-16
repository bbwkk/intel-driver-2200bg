/*
 * src/ndis/driver.c - DriverEntry and the NDIS miniport callbacks.
 *
 * Stage 0 scope (AGENTS.md milestone 0): register a valid NDIS 6.20 miniport
 * driver, answer every mandatory callback, and log what NDIS tells us.  No
 * MMIO access, no DMA, no firmware: MiniportInitializeEx reports that the
 * hardware layer is not implemented yet and returns a clean failure, so this
 * binary can be installed on the test laptop without any chance of a BSOD.
 *
 * The callbacks that only need to exist for the registration to be accepted
 * are implemented as explicit no-ops with a log line; they are the seams where
 * Stages 2..5 plug in (OID handling, NBL TX/RX, RF-kill notifications).
 */
#include "driver.h"

#include "ndis_compat.h"

#include "../common/iwi_log.h"
#include "../common/iwi_text.h"

#if IWI2200_NDIS_REGISTER
/* NDIS driver handle returned by NdisMRegisterMiniportDriver(). */
static NDIS_HANDLE g_iwi_driver_handle = NULL;
#endif

/*
 * Log sink: KdPrintEx() equivalent required by AGENTS.md - the network IHV
 * filter id makes the lines visible in DebugView under "Enable Verbose Kernel
 * Output" without polluting every other component.
 */
static VOID iwi_debug_sink(void *context, const char *line)
{
    (void)context;
    DbgPrintEx(DPFLTR_IHVNETWORK_ID, DPFLTR_INFO_LEVEL, "%s\n", line);
}

static const char *iwi_halt_action_name(NDIS_HALT_ACTION action)
{
    switch (action) {
    case NdisHaltDeviceDisabled:
        return "disabled";
    case NdisHaltDeviceInstanceDeInitialized:
        return "instance-deinitialized";
    case NdisHaltDevicePoweredDown:
        return "powered-down";
    case NdisHaltDeviceSurpriseRemoved:
        return "surprise-removed";
    case NdisHaltDeviceFailed:
        return "device-failed";
    case NdisHaltDeviceInitializationFailed:
        return "initialization-failed";
    case NdisHaltDeviceStopped:
        return "stopped";
    default:
        return "unknown";
    }
}

/*
 * Leave a breadcrumb in the service key.  DbgPrint is only visible in a
 * kernel debugger, and the current Sysinternals DebugView release needs
 * Windows 8+ API-set DLLs that Windows 7 does not ship.  The diagnostics
 * utility reads these values, so the operator can prove that the kernel
 * loaded the image and called DriverEntry without installing DebugView.
 *
 * This is best effort: a failure to write the registry must never stop the
 * driver from reaching its Stage 0 safety gate.
 */
static void iwi_write_service_values(PUNICODE_STRING registry_path,
                                     BOOLEAN registered, NDIS_STATUS status,
                                     const WCHAR *build_stage)
{
    OBJECT_ATTRIBUTES attributes;
    UNICODE_STRING value_name;
    HANDLE key = NULL;
    ULONG ran = 1;
    ULONG interface_version = 0x00060014UL; /* NDIS 6.20 */
    ULONG register_status = (ULONG)status;
    ULONG is_registered = registered ? 1UL : 0UL;
    ULONG stage_chars = 0;

    if (registry_path == NULL || registry_path->Buffer == NULL ||
        build_stage == NULL) {
        return;
    }

    InitializeObjectAttributes(&attributes, registry_path,
                               OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL,
                               NULL);
    if (!NT_SUCCESS(ZwOpenKey(&key, KEY_SET_VALUE, &attributes))) {
        return;
    }

    RtlInitUnicodeString(&value_name, L"Iwi2200DriverEntryRan");
    ZwSetValueKey(key, &value_name, 0, REG_DWORD, &ran, sizeof(ran));

    RtlInitUnicodeString(&value_name, L"Iwi2200InterfaceVersion");
    ZwSetValueKey(key, &value_name, 0, REG_DWORD, &interface_version,
                  sizeof(interface_version));

    RtlInitUnicodeString(&value_name, L"Iwi2200NdisRegistered");
    ZwSetValueKey(key, &value_name, 0, REG_DWORD, &is_registered,
                  sizeof(is_registered));

    RtlInitUnicodeString(&value_name, L"Iwi2200NdisRegisterStatus");
    ZwSetValueKey(key, &value_name, 0, REG_DWORD, &register_status,
                  sizeof(register_status));

    RtlInitUnicodeString(&value_name, L"Iwi2200BuildStage");
    while (build_stage[stage_chars] != L'\0') {
        stage_chars++;
    }
    ZwSetValueKey(key, &value_name, 0, REG_SZ, (PVOID)build_stage,
                  (ULONG)((stage_chars + 1) * sizeof(WCHAR)));

    ZwClose(key);
}

/* ------------------------------------------------------------------------- */
/* Miniport callbacks                                                        */
/* ------------------------------------------------------------------------- */

static NDIS_STATUS NTAPI iwi_miniport_initialize(
    NDIS_HANDLE miniport_adapter_handle, NDIS_HANDLE miniport_driver_context,
    PNDIS_MINIPORT_INIT_PARAMETERS init_parameters)
{
    (void)miniport_driver_context;

    IWI_LOG_INFO("MiniportInitializeEx: handle=%p init-params=%p", miniport_adapter_handle,
                 init_parameters);

    if (init_parameters != NULL) {
        /* Only the documented, always-present revision 1 fields are read. */
        IWI_LOG_INFO(
            "  init: header type=0x%02x rev=%u size=%u flags=0x%08x",
            (unsigned)init_parameters->Header.Type,
            (unsigned)init_parameters->Header.Revision,
            (unsigned)init_parameters->Header.Size,
            (unsigned)init_parameters->Flags);
        IWI_LOG_INFO("  init: ifIndex=%lu netLuid=0x%016llx",
                     (unsigned long)init_parameters->IfIndex,
                     (unsigned long long)init_parameters->NetLuid.Value);
    }

    /*
     * Stage 0: the HAL is not implemented yet (no BAR0 mapping, no EEPROM,
     * no firmware).  Failing here is intentional and safe - returning success
     * without NdisMSetMiniportAttributes() would make NDIS wait for an
     * adapter that never becomes ready.
     */
    IWI_LOG_WARN("  hardware layer not implemented in Stage 0 - adapter stays down");
    return NDIS_STATUS_NOT_SUPPORTED;
}

static VOID NTAPI iwi_miniport_halt(NDIS_HANDLE miniport_adapter_context,
                                    NDIS_HALT_ACTION halt_action)
{
    IWI_LOG_INFO("MiniportHaltEx: context=%p action=%s(%d)", miniport_adapter_context,
                 iwi_halt_action_name(halt_action), (int)halt_action);
    iwi_log_history_dump("halt");
}

static NDIS_STATUS NTAPI iwi_miniport_pause(
    NDIS_HANDLE miniport_adapter_context,
    PNDIS_MINIPORT_PAUSE_PARAMETERS pause_parameters)
{
    (void)miniport_adapter_context;
    (void)pause_parameters;
    IWI_LOG_INFO("MiniportPause");
    return NDIS_STATUS_SUCCESS;
}

static NDIS_STATUS NTAPI iwi_miniport_restart(
    NDIS_HANDLE miniport_adapter_context,
    PNDIS_MINIPORT_RESTART_PARAMETERS restart_parameters)
{
    (void)miniport_adapter_context;
    (void)restart_parameters;
    IWI_LOG_INFO("MiniportRestart");
    return NDIS_STATUS_SUCCESS;
}

static NDIS_STATUS NTAPI iwi_miniport_oid_request(
    NDIS_HANDLE miniport_adapter_context, PNDIS_OID_REQUEST oid_request)
{
    (void)miniport_adapter_context;
    (void)oid_request;
    /*
     * Every OID must be answered - a request left pending without a matching
     * NdisMOidRequestComplete() hangs WlanSvc (AGENTS.md, "no stuck OIDs").
     * Stage 0 answers "not supported" synchronously; Stages 3..5 replace this
     * with the DOT11 state machine and always complete the request, including
     * from the halt path.
     */
    IWI_LOG_WARN("MiniportOidRequest: not implemented (stage 0)");
    return NDIS_STATUS_NOT_SUPPORTED;
}

static VOID NTAPI iwi_miniport_send_net_buffer_lists(
    NDIS_HANDLE miniport_adapter_context,
    struct _NET_BUFFER_LIST *net_buffer_list, ULONG send_flags)
{
    (void)miniport_adapter_context;
    (void)net_buffer_list;
    (void)send_flags;
    /* No TX path in Stage 0; NDIS never sends because the adapter is down. */
}

static VOID NTAPI iwi_miniport_return_net_buffer_lists(
    NDIS_HANDLE miniport_adapter_context,
    struct _NET_BUFFER_LIST *net_buffer_lists, ULONG return_flags)
{
    (void)miniport_adapter_context;
    (void)net_buffer_lists;
    (void)return_flags;
}

static VOID NTAPI iwi_miniport_cancel_send(NDIS_HANDLE miniport_adapter_context,
                                           PVOID cancel_id)
{
    (void)miniport_adapter_context;
    (void)cancel_id;
}

static BOOLEAN NTAPI iwi_miniport_check_for_hang(
    NDIS_HANDLE miniport_adapter_context)
{
    (void)miniport_adapter_context;
    /* No rings or timers yet, so the driver cannot be wedged.  Keeping the
     * callback NULL would be equally valid; an explicit "no hang" keeps the
     * registration table complete for the later stages. */
    return 0;
}

static NDIS_STATUS NTAPI iwi_miniport_reset(NDIS_HANDLE miniport_adapter_context,
                                            PBOOLEAN addressing_reset)
{
    (void)miniport_adapter_context;
    if (addressing_reset != NULL) {
        *addressing_reset = 0;
    }
    IWI_LOG_WARN("MiniportResetEx: not implemented (stage 0)");
    return NDIS_STATUS_NOT_SUPPORTED;
}

static VOID NTAPI iwi_miniport_device_pnp_event_notify(
    NDIS_HANDLE miniport_adapter_context, PNET_DEVICE_PNP_EVENT pnp_event)
{
    (void)miniport_adapter_context;
    if (pnp_event != NULL) {
        IWI_LOG_INFO("MiniportDevicePnPEventNotify: event=%d port=%lu",
                     (int)pnp_event->DevicePnPEvent,
                     (unsigned long)pnp_event->PortNumber);
    }
}

static VOID NTAPI iwi_miniport_shutdown(
    NDIS_HANDLE miniport_adapter_context,
    NDIS_SHUTDOWN_ACTION shutdown_action)
{
    (void)miniport_adapter_context;
    IWI_LOG_INFO("MiniportShutdownEx: action=%d", (int)shutdown_action);
}

static VOID NTAPI iwi_miniport_cancel_oid_request(
    NDIS_HANDLE miniport_adapter_context, PVOID request_id)
{
    (void)miniport_adapter_context;
    (void)request_id;
}

static NDIS_STATUS NTAPI iwi_miniport_direct_oid_request(
    NDIS_HANDLE miniport_adapter_context, PNDIS_OID_REQUEST oid_request)
{
    (void)miniport_adapter_context;
    (void)oid_request;
    return NDIS_STATUS_NOT_SUPPORTED;
}

static VOID NTAPI iwi_miniport_cancel_direct_oid_request(
    NDIS_HANDLE miniport_adapter_context, PVOID request_id)
{
    (void)miniport_adapter_context;
    (void)request_id;
}

static VOID NTAPI iwi_driver_unload(struct _DRIVER_OBJECT *driver_object)
{
    (void)driver_object;
    IWI_LOG_INFO("MiniportDriverUnload");
#if IWI2200_NDIS_REGISTER
    /* The inert build never registers, so it must not import NDIS at all:
     * that keeps the "does the image even load?" experiment meaningful. */
    NdisMDeregisterMiniportDriver(g_iwi_driver_handle);
    g_iwi_driver_handle = NULL;
#endif
    iwi_log_history_reset();
}

/* ------------------------------------------------------------------------- */
/* DriverEntry                                                               */
/* ------------------------------------------------------------------------- */

static VOID iwi_prepare_characteristics(
    NDIS_MINIPORT_DRIVER_CHARACTERISTICS *characteristics)
{
    /* Zeroing without libc: the driver is linked as a freestanding image. */
    UCHAR *bytes = (UCHAR *)characteristics;

    for (size_t i = 0; i < sizeof(*characteristics); i++) {
        bytes[i] = 0;
    }

    characteristics->Header.Type =
        NDIS_OBJECT_TYPE_MINIPORT_DRIVER_CHARACTERISTICS;
    characteristics->Header.Revision =
        NDIS_MINIPORT_DRIVER_CHARACTERISTICS_REVISION_2;
    characteristics->Header.Size = (USHORT)sizeof(*characteristics);

    characteristics->MajorNdisVersion = IWI_NDIS_MAJOR_VERSION;
    characteristics->MinorNdisVersion = IWI_NDIS_MINOR_VERSION;
    characteristics->MajorDriverVersion = IWI_DRIVER_VERSION_MAJOR;
    characteristics->MinorDriverVersion = IWI_DRIVER_VERSION_MINOR;
    characteristics->Flags = 0; /* physical, non-WDM, non-intermediate */

    characteristics->SetOptionsHandler = NULL;
    characteristics->InitializeHandlerEx = iwi_miniport_initialize;
    characteristics->HaltHandlerEx = iwi_miniport_halt;
    characteristics->UnloadHandler = iwi_driver_unload;
    characteristics->PauseHandler = iwi_miniport_pause;
    characteristics->RestartHandler = iwi_miniport_restart;
    characteristics->OidRequestHandler = iwi_miniport_oid_request;
    characteristics->SendNetBufferListsHandler =
        iwi_miniport_send_net_buffer_lists;
    characteristics->ReturnNetBufferListsHandler =
        iwi_miniport_return_net_buffer_lists;
    characteristics->CancelSendHandler = iwi_miniport_cancel_send;
    characteristics->CheckForHangHandlerEx = iwi_miniport_check_for_hang;
    characteristics->ResetHandlerEx = iwi_miniport_reset;
    characteristics->DevicePnPEventNotifyHandler =
        iwi_miniport_device_pnp_event_notify;
    characteristics->ShutdownHandlerEx = iwi_miniport_shutdown;
    characteristics->CancelOidRequestHandler = iwi_miniport_cancel_oid_request;
    characteristics->DirectOidRequestHandler = iwi_miniport_direct_oid_request;
    characteristics->CancelDirectOidRequestHandler =
        iwi_miniport_cancel_direct_oid_request;
}

NTSTATUS NTAPI DriverEntry(PDRIVER_OBJECT driver_object,
                           PUNICODE_STRING registry_path)
{
    NDIS_MINIPORT_DRIVER_CHARACTERISTICS characteristics;
    NDIS_STATUS status;
    char status_text[48];

    iwi_log_init(iwi_debug_sink, NULL);
    iwi_log_history_reset();

    IWI_LOG_INFO("DriverEntry: Intel PRO/Wireless 2200BG, NDIS %u.%u, build "
                 __DATE__ " " __TIME__,
                 (unsigned)IWI_NDIS_MAJOR_VERSION,
                 (unsigned)IWI_NDIS_MINOR_VERSION);
    IWI_LOG_INFO("  interface: Native 802.11 (ExtSTA), PCI\\VEN_8086&DEV_4220");

    if (driver_object == NULL || registry_path == NULL) {
        IWI_LOG_ERR("DriverEntry: invalid arguments");
        return STATUS_INVALID_PARAMETER;
    }

    /* Record the NDIS 6.20 ABI marker before touching NDIS. */
    iwi_write_service_values(registry_path, FALSE, NDIS_STATUS_SUCCESS,
                             L"stage0-entry");

    iwi_prepare_characteristics(&characteristics);
    IWI_LOG_INFO("  characteristics: type=0x%02x rev=%u size=%u (%u bytes)",
                 (unsigned)characteristics.Header.Type,
                 (unsigned)characteristics.Header.Revision,
                 (unsigned)characteristics.Header.Size,
                 (unsigned)sizeof(characteristics));

#if IWI2200_NDIS_REGISTER
    status = NdisMRegisterMiniportDriver(
        driver_object, registry_path, NULL, &characteristics,
        &g_iwi_driver_handle);

    (void)iwi_status_name(status_text, sizeof(status_text), status);
    if (status != NDIS_STATUS_SUCCESS) {
        IWI_LOG_ERR("NdisMRegisterMiniportDriver failed: %s", status_text);
        iwi_write_service_values(registry_path, FALSE, status,
                                 L"ndis-register-failed");
        return (NTSTATUS)status;
    }
    iwi_write_service_values(registry_path, TRUE, status, L"stage0-skeleton");
    IWI_LOG_INFO("NdisMRegisterMiniportDriver: success (handle=%p)",
                 g_iwi_driver_handle);
#else
    (void)status;
    (void)status_text;
    IWI_LOG_WARN("NDIS registration disabled at build time "
                 "(IWI2200_NDIS_REGISTER=0) - driver will not bind");
    return STATUS_NOT_SUPPORTED;
#endif

    /*
     * The adapter is created by NDIS only when a matching device is started,
     * so DriverEntry must not touch hardware here (AGENTS.md, IRQL rules).
     */
    return STATUS_SUCCESS;
}
