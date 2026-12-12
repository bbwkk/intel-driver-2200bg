/*
 * tests/test_abi.c - checks the hand written NDIS 6.20 declarations.
 *
 * The header carries _Static_assert()s for the structure sizes and offsets
 * of the target architectures; this test adds runtime checks for the values
 * that are easy to get wrong (object type ids, revision numbers, the NET_LUID
 * bit layout) and that no compiler will notice on its own.
 *
 * It is compiled for the build host (x86_64 Linux) with IWI_ABI_HOST_TEST,
 * which makes iwi2200's headers use Windows-sized types without <ntddk.h>.
 * The x86 width checks happen during the MinGW x86 build of the .sys itself.
 */
#include "framework.h"

#define IWI_ABI_HOST_TEST 1
#include "../src/ndis/ndis_compat.h"

#include <stddef.h>
#include <string.h>

TEST_CASE(abi_object_header_layout)
{
    NDIS_OBJECT_HEADER header;

    memset(&header, 0, sizeof(header));
    header.Type = NDIS_OBJECT_TYPE_MINIPORT_DRIVER_CHARACTERISTICS;
    header.Revision = NDIS_MINIPORT_DRIVER_CHARACTERISTICS_REVISION_2;
    header.Size = (USHORT)sizeof(NDIS_MINIPORT_DRIVER_CHARACTERISTICS);

    CHECK_EQ_U32(sizeof(header), 4u);
    CHECK_EQ_U32(offsetof(NDIS_OBJECT_HEADER, Type), 0u);
    CHECK_EQ_U32(offsetof(NDIS_OBJECT_HEADER, Revision), 1u);
    CHECK_EQ_U32(offsetof(NDIS_OBJECT_HEADER, Size), 2u);
}

TEST_CASE(abi_object_type_values_match_wdk)
{
    /* Values from WDK 10.0.26100.0 shared/ntddndis.h - see docs/NDIS_ABI.md. */
    CHECK_EQ_U32(NDIS_OBJECT_TYPE_DEFAULT, 0x80u);
    CHECK_EQ_U32(NDIS_OBJECT_TYPE_MINIPORT_INIT_PARAMETERS, 0x81u);
    CHECK_EQ_U32(NDIS_OBJECT_TYPE_MINIPORT_INTERRUPT, 0x84u);
    CHECK_EQ_U32(NDIS_OBJECT_TYPE_MINIPORT_DRIVER_CHARACTERISTICS, 0x8Au);
    CHECK_EQ_U32(NDIS_OBJECT_TYPE_MINIPORT_ADAPTER_NATIVE_802_11_ATTRIBUTES,
                 0xA1u);
}

TEST_CASE(abi_characteristics_field_order)
{
    /*
     * The callback slots are what NDIS will call; a reordering here would turn
     * HaltHandlerEx into OidRequestHandler at runtime.  The expected offsets are
     * those of the Windows x64 ABI, which is what the build host models.
     */
#if defined(__x86_64__)
    CHECK_EQ_U32(offsetof(NDIS_MINIPORT_DRIVER_CHARACTERISTICS,
                          InitializeHandlerEx),
                 24u);
    CHECK_EQ_U32(offsetof(NDIS_MINIPORT_DRIVER_CHARACTERISTICS,
                          OidRequestHandler),
                 64u);
    CHECK_EQ_U32(offsetof(NDIS_MINIPORT_DRIVER_CHARACTERISTICS,
                          ShutdownHandlerEx),
                 120u);
    CHECK_EQ_U32(sizeof(NDIS_MINIPORT_DRIVER_CHARACTERISTICS), 0x98u);
    CHECK_EQ_U32(sizeof(NDIS_MINIPORT_INIT_PARAMETERS), 0x40u);
#endif
}

TEST_CASE(abi_net_luid_bitfields)
{
    NET_LUID luid;

    luid.Value = 0;
    luid.Info.IfType = 71; /* IF_TYPE_IEEE80211 */
    luid.Info.NetLuidIndex = 3;

    CHECK_EQ_U32((uint32_t)(luid.Value >> 48), 71u);
    CHECK_EQ_U32((uint32_t)((luid.Value >> 24) & 0xffffff), 3u);
    CHECK_EQ_U32(sizeof(luid), 8u);
}

TEST_CASE(abi_status_codes)
{
    CHECK_EQ_U32((uint32_t)NDIS_STATUS_SUCCESS, 0x00000000u);
    CHECK_EQ_U32((uint32_t)NDIS_STATUS_PENDING, 0x00000103u);
    CHECK_EQ_U32((uint32_t)NDIS_STATUS_FAILURE, 0xC0000001u);
    CHECK_EQ_U32((uint32_t)NDIS_STATUS_NOT_SUPPORTED, 0xC00000BBu);
    CHECK_EQ_U32((uint32_t)NDIS_STATUS_BAD_CHARACTERISTICS, 0xC0010005u);
}
