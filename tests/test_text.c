/*
 * tests/test_text.c - unit tests for src/common/iwi_text.c.
 *
 * These helpers feed every diagnostic line: the MAC address from EEPROM
 * (Stage 1), hex dumps of firmware commands (Stage 2) and status names for
 * failed NDIS calls.  Wrong output here means misleading logs on the laptop.
 */
#include "framework.h"

#include "../src/common/iwi_text.h"

#include <string.h>

TEST_CASE(text_mac_address)
{
    const uint8_t mac[6] = {0x00, 0x1b, 0x21, 0x3c, 0x4d, 0x5e};
    char buffer[32];

    CHECK_EQ_U32(iwi_format_mac(buffer, sizeof(buffer), mac), 17u);
    CHECK(strcmp(buffer, "00:1b:21:3c:4d:5e") == 0);
}

TEST_CASE(text_mac_truncated_buffer)
{
    const uint8_t mac[6] = {0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff};
    char buffer[8];

    /* Returns the length that would have been written, like snprintf(). */
    CHECK_EQ_U32(iwi_format_mac(buffer, sizeof(buffer), mac), 17u);
    CHECK(strlen(buffer) == 7u);
    CHECK(buffer[7] == '\0');
}

TEST_CASE(text_hex_bytes)
{
    const uint8_t data[4] = {0xde, 0xad, 0xbe, 0xef};
    char buffer[32];

    CHECK_EQ_U32(iwi_format_hex(buffer, sizeof(buffer), data, sizeof(data),
                                sizeof(data)),
                 11u);
    CHECK(strcmp(buffer, "de:ad:be:ef") == 0);
}

TEST_CASE(text_hex_respects_max_bytes)
{
    const uint8_t data[4] = {0x01, 0x02, 0x03, 0x04};
    char buffer[32];

    CHECK_EQ_U32(iwi_format_hex(buffer, sizeof(buffer), data, sizeof(data), 2u),
                 5u);
    CHECK(strcmp(buffer, "01:02") == 0);
}

TEST_CASE(text_hexdump_line)
{
    const uint8_t data[4] = {0x00, 0x11, 0x22, 0x33};
    char buffer[64];

    CHECK_EQ_U32(iwi_hexdump_line(buffer, sizeof(buffer), data, sizeof(data),
                                  sizeof(data)),
                 19u);
    CHECK(strcmp(buffer, "0x0000: 00 11 22 33") == 0);
}

TEST_CASE(text_hexdump_marks_truncation)
{
    const uint8_t data[8] = {0, 1, 2, 3, 4, 5, 6, 7};
    char buffer[64];

    (void)iwi_hexdump_line(buffer, sizeof(buffer), data, sizeof(data), 3u);
    CHECK(strcmp(buffer, "0x0000: 00 01 02 ...") == 0);
}

TEST_CASE(text_status_names)
{
    char buffer[48];

    (void)iwi_status_name(buffer, sizeof(buffer), 0);
    CHECK(strcmp(buffer, "STATUS_SUCCESS") == 0);

    (void)iwi_status_name(buffer, sizeof(buffer), (int32_t)0xC00000BB);
    CHECK(strcmp(buffer, "STATUS_NOT_SUPPORTED") == 0);

    (void)iwi_status_name(buffer, sizeof(buffer), (int32_t)0xC0010005);
    CHECK(strcmp(buffer, "NDIS_STATUS_BAD_CHARACTERISTICS") == 0);

    (void)iwi_status_name(buffer, sizeof(buffer), (int32_t)0x12345678);
    CHECK(strcmp(buffer, "0x12345678") == 0);
}

TEST_CASE(text_radio_state)
{
    CHECK(strcmp(iwi_radio_state_name(1), "enabled") == 0);
    CHECK(strcmp(iwi_radio_state_name(0), "disabled") == 0);
}
