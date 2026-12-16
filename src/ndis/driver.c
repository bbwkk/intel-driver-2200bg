/*
 * src/ndis/driver.c - DriverEntry and the NDIS miniport callbacks.
 *
 * Stage 1 scope (AGENTS.md milestone 1): the NDIS 6.20 skeleton plus a
 * read-only hardware probe.  MiniportInitializeEx maps BAR0, resets the
 * 2200BG, reads the station MAC from the serial EEPROM, logs it and unmaps
 * BAR0 again.  It still returns NDIS_STATUS_NOT_SUPPORTED, so the adapter
 * stays down: there is no DMA, firmware or 802.11 state machine yet.
 *
 * The callbacks that only need to exist for the registration to be accepted
 * are implemented as explicit no-ops with a log line; they are the seams where
 * Stages 2..5 plug in (OID handling, NBL TX/RX, RF-kill notifications).
 */
#include "driver.h"

#include "ndis_compat.h"

#include "../common/iwi_log.h"
#include "../common/iwi_text.h"
#include "../hal/iwi_hw.h"

#if IWI2200_NDIS_REGISTER
/* NDIS driver handle returned by NdisMRegisterMiniportDriver(). */
static NDIS_HANDLE g_iwi_driver_handle = NULL;
#endif

/* Service key path remembered from DriverEntry; Stage 1 writes the MAC and
 * probe result there so iwi2200-diag.exe can show them without DebugView. */
static WCHAR g_iwi_service_key[256];
static UNICODE_STRING g_iwi_service_key_name;
static BOOLEAN g_iwi_service_key_valid = FALSE;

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

static void iwi_save_service_key(PUNICODE_STRING registry_path)
{
    ULONG chars;
    ULONG i;

    if (g_iwi_service_key_valid || registry_path == NULL ||
        registry_path->Buffer == NULL) {
        return;
    }
    chars = registry_path->Length / sizeof(WCHAR);
    if (chars >= (ULONG)(sizeof(g_iwi_service_key) / sizeof(WCHAR))) {
        chars = (ULONG)(sizeof(g_iwi_service_key) / sizeof(WCHAR)) - 1;
    }
    for (i = 0; i < chars; i++) {
        g_iwi_service_key[i] = registry_path->Buffer[i];
    }
    g_iwi_service_key[chars] = L'\0';
    RtlInitUnicodeString(&g_iwi_service_key_name, g_iwi_service_key);
    g_iwi_service_key_valid = TRUE;
}

#if IWI2200_NDIS_REGISTER
static HANDLE iwi_open_service_key(void)
{
    OBJECT_ATTRIBUTES attributes;
    HANDLE key = NULL;

    if (!g_iwi_service_key_valid) {
        return NULL;
    }
    InitializeObjectAttributes(&attributes, &g_iwi_service_key_name,
                               OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL,
                               NULL);
    if (!NT_SUCCESS(ZwOpenKey(&key, KEY_SET_VALUE, &attributes))) {
        return NULL;
    }
    return key;
}

static void iwi_write_service_text(const WCHAR *name, const WCHAR *text)
{
    UNICODE_STRING value_name;
    HANDLE key;
    ULONG chars = 0;

    if (name == NULL || text == NULL) {
        return;
    }
    key = iwi_open_service_key();
    if (key == NULL) {
        return;
    }
    while (text[chars] != L'\0') {
        chars++;
    }
    RtlInitUnicodeString(&value_name, name);
    ZwSetValueKey(key, &value_name, 0, REG_SZ, (PVOID)text,
                  (ULONG)((chars + 1) * sizeof(WCHAR)));
    ZwClose(key);
}

static void iwi_write_service_dword(const WCHAR *name, ULONG data)
{
    UNICODE_STRING value_name;
    HANDLE key;

    if (name == NULL) {
        return;
    }
    key = iwi_open_service_key();
    if (key == NULL) {
        return;
    }
    RtlInitUnicodeString(&value_name, name);
    ZwSetValueKey(key, &value_name, 0, REG_DWORD, &data, sizeof(data));
    ZwClose(key);
}

static void iwi_ascii_to_wide(const char *text, WCHAR *wide, size_t capacity)
{
    size_t i = 0;

    if (wide == NULL || capacity == 0) {
        return;
    }
    if (text != NULL) {
        while (text[i] != '\0' && i + 1 < capacity) {
            wide[i] = (WCHAR)(unsigned char)text[i];
            i++;
        }
    }
    wide[i] = L'\0';
}
#endif /* IWI2200_NDIS_REGISTER */

/*
 * Leave a breadcrumb in the service key.  DbgPrint is only visible in a
 * kernel debugger, and the current Sysinternals DebugView release needs
 * Windows 8+ API-set DLLs that Windows 7 does not ship.  The diagnostics
 * utility reads these values, so the operator can prove that the kernel
 * loaded the image and called DriverEntry without installing DebugView.
 *
 * This is best effort: a failure to write the registry must never stop the
 * driver from reaching its safety gate.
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
    iwi_save_service_key(registry_path);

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

#if IWI2200_NDIS_REGISTER
static uint32_t iwi_mmio_read32(void *context, uint32_t offset)
{
    return *(volatile uint32_t *)((volatile uint8_t *)context + offset);
}

static void iwi_mmio_write32(void *context, uint32_t offset, uint32_t value)
{
    *(volatile uint32_t *)((volatile uint8_t *)context + offset) = value;
}

static void iwi_stall_us(void *context, uint32_t microseconds)
{
    (void)context;
    KeStallExecutionProcessor(microseconds);
}

/* Find the translated memory resource that holds BAR0.  Prefer the first
 * resource large enough for the EEPROM window; if none is large enough return
 * the first memory resource so the caller can log its length. */
static const CM_PARTIAL_RESOURCE_DESCRIPTOR *iwi_find_bar0(
    PCM_RESOURCE_LIST list, PULONG length_out)
{
    const CM_PARTIAL_RESOURCE_DESCRIPTOR *first = NULL;
    ULONG full;
    ULONG index;

    if (length_out != NULL) {
        *length_out = 0;
    }
    if (list == NULL || length_out == NULL) {
        return NULL;
    }
    for (full = 0; full < list->Count; full++) {
        const CM_FULL_RESOURCE_DESCRIPTOR *full_desc = &list->List[full];
        const CM_PARTIAL_RESOURCE_LIST *partial =
            &full_desc->PartialResourceList;
        for (index = 0; index < partial->Count; index++) {
            const CM_PARTIAL_RESOURCE_DESCRIPTOR *descriptor =
                &partial->PartialDescriptors[index];
            if (descriptor->Type != CmResourceTypeMemory) {
                continue;
            }
            if (first == NULL) {
                first = descriptor;
            }
            if (descriptor->u.Memory.Length >= IWI_HW_MIN_MMIO_SIZE) {
                *length_out = descriptor->u.Memory.Length;
                return descriptor;
            }
        }
    }
    if (first != NULL) {
        *length_out = first->u.Memory.Length;
    }
    return first;
}

/*
 * Stage 1 read-only probe.  Everything here runs in MiniportInitializeEx at
 * PASSIVE_LEVEL: query the translated BAR, map it with NDIS, reset the chip,
 * read the EEPROM MAC, then unmap.  No memory is kept across the return.
 */
static void iwi_stage1_probe(NDIS_HANDLE adapter_handle)
{
    PCM_RESOURCE_LIST translated = NULL;
    const CM_PARTIAL_RESOURCE_DESCRIPTOR *bar;
    NDIS_PHYSICAL_ADDRESS physical;
    ULONG bar_length = 0;
    NDIS_STATUS status;
    PVOID bar0 = NULL;
    iwi_hw hw;
    uint8_t mac[6];
    char mac_text[24];
    WCHAR mac_wide[24];
    int rc;

    iwi_write_service_text(L"Iwi2200Stage1Result", L"starting");
    iwi_write_service_text(L"Iwi2200Mac", L"unavailable");
    iwi_write_service_dword(L"Iwi2200Bar0Length", 0);
    IWI_LOG_INFO("Stage 1: querying translated resources");
    NdisMGetDeviceProperty(adapter_handle, NULL, NULL, NULL, NULL,
                           &translated);
    if (translated == NULL) {
        IWI_LOG_ERR("Stage 1: no translated resource list");
        iwi_write_service_text(L"Iwi2200Stage1Result", L"no-resources");
        return;
    }

    bar = iwi_find_bar0(translated, &bar_length);
    if (bar == NULL) {
        IWI_LOG_ERR("Stage 1: no memory BAR in translated resources");
        iwi_write_service_text(L"Iwi2200Stage1Result", L"no-memory-bar");
        return;
    }
    iwi_write_service_dword(L"Iwi2200Bar0Length", bar_length);
    physical = bar->u.Memory.Start;
    IWI_LOG_INFO("Stage 1: BAR0 physical=%08x%08x length=0x%x",
                 (unsigned)(physical.QuadPart >> 32),
                 (unsigned)(physical.QuadPart & 0xffffffff),
                 (unsigned)bar_length);
    if (bar_length < IWI_HW_MIN_MMIO_SIZE) {
        IWI_LOG_ERR("Stage 1: BAR0 is too small for the EEPROM window");
        iwi_write_service_text(L"Iwi2200Stage1Result", L"bar-too-small");
        return;
    }

    status = NdisMMapIoSpace(&bar0, adapter_handle, physical, bar_length);
    if (status != NDIS_STATUS_SUCCESS || bar0 == NULL) {
        IWI_LOG_ERR("Stage 1: NdisMMapIoSpace failed (status=0x%08x)",
                    (unsigned)status);
        iwi_write_service_text(L"Iwi2200Stage1Result", L"map-failed");
        return;
    }
    IWI_LOG_INFO("Stage 1: BAR0 mapped at %p", bar0);

    iwi_hw_init(&hw, bar0, iwi_mmio_read32, iwi_mmio_write32, iwi_stall_us,
                (uint32_t)bar_length);
    rc = iwi_hw_reset(&hw);
    if (rc != IWI_HW_OK) {
        if (rc == IWI_HW_ERR_CLOCK_TIMEOUT) {
            IWI_LOG_ERR("Stage 1: chip reset timed out waiting for the clock");
            iwi_write_service_text(L"Iwi2200Stage1Result",
                                   L"reset-clock-timeout");
        } else {
            IWI_LOG_ERR("Stage 1: chip reset failed (rc=%d)", rc);
            iwi_write_service_text(L"Iwi2200Stage1Result", L"reset-failed");
        }
        goto unmap;
    }
    IWI_LOG_INFO("Stage 1: chip reset complete");

    rc = iwi_hw_read_mac(&hw, mac);
    if (rc != IWI_HW_OK) {
        IWI_LOG_ERR("Stage 1: EEPROM MAC read failed (rc=%d)", rc);
        iwi_write_service_text(L"Iwi2200Stage1Result", L"mac-read-failed");
        goto unmap;
    }

    (void)iwi_format_mac(mac_text, sizeof(mac_text), mac);
    IWI_LOG_INFO("MAC = %s", mac_text);
    iwi_ascii_to_wide(mac_text, mac_wide,
                      sizeof(mac_wide) / sizeof(mac_wide[0]));
    iwi_write_service_text(L"Iwi2200Mac", mac_wide);

    if (!iwi_hw_mac_is_valid(mac)) {
        IWI_LOG_WARN("Stage 1: EEPROM MAC is not a valid unicast address");
        iwi_write_service_text(L"Iwi2200Stage1Result", L"bad-mac");
    } else {
        iwi_write_service_text(L"Iwi2200Stage1Result", L"ok");
    }

unmap:
    NdisMUnmapIoSpace(adapter_handle, bar0, bar_length);
    IWI_LOG_INFO("Stage 1: BAR0 unmapped, adapter stays down");
}
#endif /* IWI2200_NDIS_REGISTER */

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
     * Stage 1 only probes the chip (BAR0 reset + EEPROM MAC) and unmaps BAR0
     * again.  Failing here is intentional and safe: there is no DMA, firmware
     * or Native 802.11 state machine yet.
     */
#if IWI2200_NDIS_REGISTER
    iwi_stage1_probe(miniport_adapter_handle);
#else
    (void)miniport_adapter_handle;
    IWI_LOG_WARN("  NDIS registration disabled - no hardware probe");
#endif
    IWI_LOG_WARN("  Stage 1 probe finished - adapter stays down");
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
     * This build answers "not supported" synchronously; later stages replace this
     * with the DOT11 state machine and always complete the request, including
     * from the halt path.
     */
    IWI_LOG_WARN("MiniportOidRequest: not implemented yet");
    return NDIS_STATUS_NOT_SUPPORTED;
}

static VOID NTAPI iwi_miniport_send_net_buffer_lists(
    NDIS_HANDLE miniport_adapter_context,
    struct _NET_BUFFER_LIST *net_buffer_list, ULONG send_flags)
{
    (void)miniport_adapter_context;
    (void)net_buffer_list;
    (void)send_flags;
    /* No TX path yet; NDIS never sends because the adapter is down. */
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
    IWI_LOG_WARN("MiniportResetEx: not implemented yet");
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
                             L"stage1-entry");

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
    iwi_write_service_values(registry_path, TRUE, status, L"stage1-eeprom");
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
