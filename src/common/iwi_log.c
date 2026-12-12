/*
 * src/common/iwi_log.c - see src/common/iwi_log.h.
 *
 * The ring is indexed by a monotonically increasing sequence number; the
 * stored slot is (sequence % IWI_LOG_RING_LINES).  "Oldest first" access is
 * therefore just start = seq - count.
 */
#include "iwi_log.h"

#include "iwi_fmt.h"

#define IWI_LOG_LEVEL_MAX 6

struct log_ring {
    char lines[IWI_LOG_RING_LINES][IWI_LOG_LINE_MAX];
    unsigned long written; /* total lines ever written, may wrap after 4G */
    iwi_log_sink_fn sink;
    void *sink_context;
};

static struct log_ring g_ring;

/* strnlen() is C23 and absent from the kernel; keep a local copy. */
static size_t iwi_strnlen(const char *s, size_t max)
{
    size_t n = 0;

    while (n < max && s[n] != '\0') {
        n++;
    }
    return n;
}

void iwi_log_init(iwi_log_sink_fn sink, void *context)
{
    g_ring.sink = sink;
    g_ring.sink_context = context;
}

void iwi_log_history_reset(void)
{
    g_ring.written = 0;
    g_ring.lines[0][0] = '\0';
}

void iwi_log_vprintf(const char *level, const char *format, va_list args)
{
    char line[IWI_LOG_LINE_MAX];
    char body[IWI_LOG_LINE_MAX - sizeof(IWI_LOG_PREFIX)];
    unsigned slot;
    int body_len;

    if (level == NULL) {
        level = "info";
    }
    if (format == NULL) {
        format = "";
    }

    body_len = iwi_vsnprintf(body, sizeof(body), format, args);
    if (body_len < 0) {
        body_len = 0;
        body[0] = '\0';
    }

    (void)iwi_snprintf(line, sizeof(line), "%s[%s] %s", IWI_LOG_PREFIX, level,
                       body);

    slot = (unsigned)(g_ring.written % IWI_LOG_RING_LINES);
    {
        size_t n = iwi_strnlen(line, sizeof(line) - 1);
        line[n] = '\0';
        for (size_t i = 0; i <= n; i++) {
            g_ring.lines[slot][i] = line[i];
        }
    }
    g_ring.written++;

    if (g_ring.sink != NULL) {
        g_ring.sink(g_ring.sink_context, g_ring.lines[slot]);
    }
}

void iwi_log_printf(const char *level, const char *format, ...)
{
    va_list args;

    va_start(args, format);
    iwi_log_vprintf(level, format, args);
    va_end(args);
}

unsigned iwi_log_history_count(void)
{
    if (g_ring.written >= IWI_LOG_RING_LINES) {
        return IWI_LOG_RING_LINES;
    }
    return (unsigned)g_ring.written;
}

const char *iwi_log_history_line(unsigned index)
{
    unsigned long oldest;
    unsigned slot;

    if (index >= iwi_log_history_count()) {
        return "";
    }
    oldest = g_ring.written - iwi_log_history_count();
    slot = (unsigned)((oldest + index) % IWI_LOG_RING_LINES);
    return g_ring.lines[slot];
}

const char *iwi_log_history_last(void)
{
    unsigned count = iwi_log_history_count();

    if (count == 0) {
        return "";
    }
    return iwi_log_history_line(count - 1);
}

void iwi_log_history_dump(const char *reason)
{
    unsigned count = iwi_log_history_count();
    char header[IWI_LOG_LINE_MAX];

    (void)iwi_snprintf(header, sizeof(header), "%shistory (%u line(s)): %s",
                       IWI_LOG_PREFIX, count, reason != NULL ? reason : "");
    if (g_ring.sink != NULL) {
        g_ring.sink(g_ring.sink_context, header);
        for (unsigned i = 0; i < count; i++) {
            g_ring.sink(g_ring.sink_context, iwi_log_history_line(i));
        }
    }
}
