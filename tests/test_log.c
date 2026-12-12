/*
 * tests/test_log.c - unit tests for src/common/iwi_log.c.
 *
 * The ring is the driver's flight recorder: whatever went wrong on the test
 * laptop must still be readable after the fact.  These tests pin down the
 * contract (prefix, level tag, ordering, wrapping and dump) that the kernel
 * side relies on.
 */
#include "framework.h"

#include "../src/common/iwi_fmt.h"
#include "../src/common/iwi_log.h"

#include <string.h>

static char g_last_line[IWI_LOG_LINE_MAX];
static int g_sink_calls;

static void capture_sink(void *context, const char *line)
{
    (void)context;
    g_sink_calls++;
    (void)iwi_snprintf(g_last_line, sizeof(g_last_line), "%s", line);
}

TEST_CASE(log_formats_prefix_and_level)
{
    iwi_log_init(NULL, NULL);
    iwi_log_history_reset();

    IWI_LOG_INFO("hello %u", 42u);

    CHECK_EQ_U32(iwi_log_history_count(), 1u);
    CHECK(strcmp(iwi_log_history_last(),
                 "[IWI2200] [info] hello 42") == 0);
}

TEST_CASE(log_severities_are_distinct)
{
    iwi_log_init(NULL, NULL);
    iwi_log_history_reset();

    IWI_LOG_INFO("i");
    IWI_LOG_WARN("w");
    IWI_LOG_ERR("e");

    CHECK_EQ_U32(iwi_log_history_count(), 3u);
    CHECK(strstr(iwi_log_history_line(0), "[info]") != NULL);
    CHECK(strstr(iwi_log_history_line(1), "[warn]") != NULL);
    CHECK(strstr(iwi_log_history_line(2), "[err ]") != NULL);
}

TEST_CASE(log_ring_wraps_and_keeps_newest)
{
    iwi_log_init(NULL, NULL);
    iwi_log_history_reset();

    for (unsigned i = 0; i < IWI_LOG_RING_LINES + 5u; i++) {
        IWI_LOG_INFO("line %u", i);
    }

    CHECK_EQ_U32(iwi_log_history_count(), (uint32_t)IWI_LOG_RING_LINES);
    /* Oldest surviving line is number 5, newest is the last written. */
    CHECK(strstr(iwi_log_history_line(0), "line 5") != NULL);
    CHECK(strstr(iwi_log_history_last(), "line 36") != NULL);
    CHECK(strstr(iwi_log_history_last(), "[IWI2200]") != NULL);
}

TEST_CASE(log_sink_receives_every_line)
{
    iwi_log_init(capture_sink, NULL);
    iwi_log_history_reset();
    g_sink_calls = 0;
    g_last_line[0] = '\0';

    IWI_LOG_WARN("visible %s", "line");

    CHECK_EQ_U32(g_sink_calls, 1u);
    CHECK(strcmp(g_last_line, "[IWI2200] [warn] visible line") == 0);
    iwi_log_init(NULL, NULL);
}

TEST_CASE(log_long_message_is_truncated_not_overflowed)
{
    char big[512];

    iwi_log_init(NULL, NULL);
    iwi_log_history_reset();

    memset(big, 'A', sizeof(big) - 1);
    big[sizeof(big) - 1] = '\0';
    IWI_LOG_INFO("%s", big);

    CHECK_EQ_U32(iwi_log_history_count(), 1u);
    CHECK(strlen(iwi_log_history_last()) < IWI_LOG_LINE_MAX);
    CHECK(strncmp(iwi_log_history_last(), "[IWI2200] [info] AAAA", 21) == 0);
}

TEST_CASE(log_dump_writes_history_through_sink)
{
    iwi_log_init(capture_sink, NULL);
    iwi_log_history_reset();
    IWI_LOG_INFO("first");
    IWI_LOG_INFO("second");

    g_sink_calls = 0;
    iwi_log_history_dump("test");

    /* header + two stored lines */
    CHECK_EQ_U32(g_sink_calls, 3u);
    CHECK(strstr(g_last_line, "second") != NULL);
    iwi_log_init(NULL, NULL);
}

TEST_CASE(log_out_of_range_access_is_empty)
{
    iwi_log_init(NULL, NULL);
    iwi_log_history_reset();

    CHECK(strcmp(iwi_log_history_line(0), "") == 0);
    CHECK(strcmp(iwi_log_history_last(), "") == 0);
}
