/*
 * src/common/iwi_text.h - formatting helpers shared by the driver and tests.
 *
 * Kept separate from iwi_log so the formatting rules can be unit tested
 * without installing a log sink, and reused by the DbgPrint paths that run
 * before iwi_log_init().
 */
#ifndef IWI_TEXT_H
#define IWI_TEXT_H

#include <stddef.h>
#include <stdint.h>

/* "00:1b:21:3c:4d:5e" - always 17 characters plus NUL. Returns needed length. */
int iwi_format_mac(char *buffer, size_t capacity, const uint8_t mac[6]);

/* "de:ad:be:ef" - colon separated lowercase hex, at most "max_bytes". */
int iwi_format_hex(char *buffer, size_t capacity, const void *data,
                   size_t length, size_t max_bytes);

/* One-line dump: "0x0000: 00 11 22 ..." truncated with "..." when needed. */
int iwi_hexdump_line(char *buffer, size_t capacity, const void *data,
                     size_t length, size_t max_bytes);

/*
 * Name of an NTSTATUS/NDIS_STATUS value used in the driver logs, written into
 * caller storage so the function stays safe on every IRQL (no static buffer).
 * Unknown values are rendered as their hex code, e.g. "0xC0000001".
 */
int iwi_status_name(char *buffer, size_t capacity, int32_t status);

/* "enabled" / "disabled" - used when RF-kill state is reported (Stage 2). */
const char *iwi_radio_state_name(int enabled);

#endif /* IWI_TEXT_H */
