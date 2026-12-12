/*
 * src/common/iwi_text.c - see src/common/iwi_text.h.
 *
 * Status values are the well known NTSTATUS/NDIS_STATUS codes: the table only
 * exists to make DbgView logs readable, never to make decisions, so unknown
 * codes are printed as hex instead of being guessed.
 */
#include "iwi_text.h"

#include "iwi_fmt.h"

static const char hex_digits[] = "0123456789abcdef";

int iwi_format_mac(char *buffer, size_t capacity, const uint8_t mac[6])
{
    return iwi_format_hex(buffer, capacity, mac, 6, 6);
}

int iwi_format_hex(char *buffer, size_t capacity, const void *data,
                   size_t length, size_t max_bytes)
{
    const uint8_t *bytes = (const uint8_t *)data;
    size_t count = length < max_bytes ? length : max_bytes;
    size_t written = 0;
    size_t needed = 0;

    if (buffer != NULL && capacity > 0) {
        buffer[0] = '\0';
    }
    if (bytes == NULL) {
        return 0;
    }

    for (size_t i = 0; i < count; i++) {
        char text[3];
        text[0] = hex_digits[(bytes[i] >> 4) & 0xf];
        text[1] = hex_digits[bytes[i] & 0xf];

        if (i != 0) {
            if (buffer != NULL && written + 1 < capacity) {
                buffer[written] = ':';
                buffer[written + 1] = '\0';
            }
            written++;
        }
        for (int j = 0; j < 2; j++) {
            if (buffer != NULL && written + 1 < capacity) {
                buffer[written] = text[j];
                buffer[written + 1] = '\0';
            }
            written++;
        }
        needed = written;
    }
    return (int)needed;
}

int iwi_hexdump_line(char *buffer, size_t capacity, const void *data,
                     size_t length, size_t max_bytes)
{
    const uint8_t *bytes = (const uint8_t *)data;
    size_t count = length < max_bytes ? length : max_bytes;
    size_t used = 0;

    if (buffer != NULL && capacity > 0) {
        buffer[0] = '\0';
    }
    if (bytes == NULL) {
        return 0;
    }

    used += (size_t)iwi_snprintf(buffer, capacity, "0x0000:");
    for (size_t i = 0; i < count; i++) {
        used += (size_t)iwi_snprintf(buffer + (used < capacity ? used : 0),
                                     capacity > used ? capacity - used : 0,
                                     " %02x", bytes[i]);
    }
    if (count < length) {
        used += (size_t)iwi_snprintf(buffer + (used < capacity ? used : 0),
                                     capacity > used ? capacity - used : 0,
                                     " ...");
    }
    return (int)used;
}

struct status_name {
    int32_t status;
    const char *name;
};

/*
 * Values from ntstatus.h (Windows SDK) and ndis/status.h (WDK).  Only codes
 * the driver can actually produce are listed.
 */
static const struct status_name status_names[] = {
    {0x00000000, "STATUS_SUCCESS"},
    {0x00000103, "STATUS_PENDING"},
    {0x00010003, "NDIS_STATUS_NOT_ACCEPTED"},
    {0xC0000001, "STATUS_UNSUCCESSFUL"},
    {0xC0000002, "STATUS_NOT_IMPLEMENTED"},
    {0xC000000D, "STATUS_INVALID_PARAMETER"},
    {0xC000009A, "STATUS_INSUFFICIENT_RESOURCES"},
    {0xC00000A3, "STATUS_DEVICE_NOT_READY"},
    {0xC00000B5, "STATUS_IO_TIMEOUT"},
    {0xC00000BB, "STATUS_NOT_SUPPORTED"},
    {0xC0000182, "STATUS_DEVICE_CONFIGURATION_ERROR"},
    {0xC0010005, "NDIS_STATUS_BAD_CHARACTERISTICS"},
};

int iwi_status_name(char *buffer, size_t capacity, int32_t status)
{
    if (buffer != NULL && capacity > 0) {
        buffer[0] = '\0';
    }

    for (size_t i = 0; i < sizeof(status_names) / sizeof(status_names[0]); i++) {
        if (status_names[i].status == status) {
            return iwi_snprintf(buffer, capacity, "%s", status_names[i].name);
        }
    }
    return iwi_snprintf(buffer, capacity, "0x%08x", (unsigned)status);
}

const char *iwi_radio_state_name(int enabled)
{
    return enabled != 0 ? "enabled" : "disabled";
}
