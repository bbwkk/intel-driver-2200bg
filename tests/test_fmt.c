/*
 * tests/test_fmt.c - unit tests for src/common/iwi_fmt.c.
 *
 * The formatter is the only string code that runs on every log line and on
 * every OID dump, so it is checked against C99 snprintf() semantics for the
 * conversions the driver actually uses (including truncation and the return
 * value, which callers use for buffer arithmetic).
 */
#include "framework.h"

#include "../src/common/iwi_fmt.h"

#include <string.h>

TEST_CASE(fmt_plain_string)
{
    char buffer[32];

    CHECK_EQ_U32(iwi_snprintf(buffer, sizeof(buffer), "abc"), 3u);
    CHECK(strcmp(buffer, "abc") == 0);
}

TEST_CASE(fmt_unsigned_and_hex)
{
    char buffer[32];

    CHECK_EQ_U32(iwi_snprintf(buffer, sizeof(buffer), "%u", 4294967295u), 10u);
    CHECK(strcmp(buffer, "4294967295") == 0);

    CHECK_EQ_U32(iwi_snprintf(buffer, sizeof(buffer), "%08x", 0x12u), 8u);
    CHECK(strcmp(buffer, "00000012") == 0);

    CHECK_EQ_U32(iwi_snprintf(buffer, sizeof(buffer), "%X", 0xbeefu), 4u);
    CHECK(strcmp(buffer, "BEEF") == 0);
}

TEST_CASE(fmt_signed_values)
{
    char buffer[32];

    CHECK_EQ_U32(iwi_snprintf(buffer, sizeof(buffer), "%d", -7), 2u);
    CHECK(strcmp(buffer, "-7") == 0);

    CHECK_EQ_U32(iwi_snprintf(buffer, sizeof(buffer), "%d", 2147483647), 10u);
    CHECK(strcmp(buffer, "2147483647") == 0);
}

TEST_CASE(fmt_width_padding)
{
    char buffer[32];

    CHECK_EQ_U32(iwi_snprintf(buffer, sizeof(buffer), "[%4u]", 7u), 6u);
    CHECK(strcmp(buffer, "[   7]") == 0);

    CHECK_EQ_U32(iwi_snprintf(buffer, sizeof(buffer), "[%04x]", 0xabcu), 6u);
    CHECK(strcmp(buffer, "[0abc]") == 0);
}

TEST_CASE(fmt_string_and_char)
{
    char buffer[32];

    CHECK_EQ_U32(iwi_snprintf(buffer, sizeof(buffer), "%s:%c", "mac", 'x'), 5u);
    CHECK(strcmp(buffer, "mac:x") == 0);
}

TEST_CASE(fmt_null_string_is_safe)
{
    char buffer[32];

    CHECK_EQ_U32(iwi_snprintf(buffer, sizeof(buffer), "%s", (char *)0), 6u);
    CHECK(strcmp(buffer, "(null)") == 0);
}

TEST_CASE(fmt_truncation_is_terminated)
{
    char buffer[8];
    int needed;

    needed = iwi_snprintf(buffer, sizeof(buffer), "0123456789");
    CHECK_EQ_U32(needed, 10u);
    CHECK(strlen(buffer) == 7u);
    CHECK(strncmp(buffer, "0123456", 7) == 0);
    CHECK(buffer[7] == '\0');
}

TEST_CASE(fmt_zero_capacity_is_safe)
{
    char buffer[1];
    int needed;

    buffer[0] = 'x';
    needed = iwi_snprintf(buffer, 0, "abc");
    CHECK_EQ_U32(needed, 3u);
    CHECK(buffer[0] == 'x');
}

TEST_CASE(fmt_pointer)
{
    char buffer[32];

    /* Kernel logs only ever need a stable, recognisable pointer spelling. */
    CHECK_EQ_U32(iwi_snprintf(buffer, sizeof(buffer), "%p", (void *)0), 10u);
    CHECK(strcmp(buffer, "0x00000000") == 0);

    CHECK_EQ_U32(iwi_snprintf(buffer, sizeof(buffer), "%p", (void *)0x1234), 10u);
    CHECK(strcmp(buffer, "0x00001234") == 0);
}

TEST_CASE(fmt_unknown_conversion_is_visible)
{
    char buffer[32];

    /* Silently dropping a bad conversion would hide bugs in log formats. */
    CHECK_EQ_U32(iwi_snprintf(buffer, sizeof(buffer), "%q", 1), 2u);
    CHECK(strcmp(buffer, "%q") == 0);
}
