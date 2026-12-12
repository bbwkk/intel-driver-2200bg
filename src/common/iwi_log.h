/*
 * src/common/iwi_log.h - kernel-safe logging with a small in-memory history.
 *
 * The driver must be diagnosable from a single DebugView capture on the test
 * laptop, including events that happened before the operator started looking
 * (firmware hand-shake, RF-kill transitions, OID completions).  Two pieces
 * make that possible:
 *
 *   - a sink: a function pointer installed by the platform.  The kernel sets
 *     it to DbgPrintEx(DPFLTR_IHVNETWORK_ID, ...) so every line shows up in
 *     DebugView with the "[IWI2200]" prefix required by AGENTS.md;
 *   - a ring of the last IWI_LOG_RING_LINES formatted lines, so the driver
 *     can dump recent history on demand (for example when WlanSvc times out)
 *     and so the unit tests can assert on what was logged.
 *
 * Nothing here allocates, blocks or raises IRQL: the ring is static and the
 * formatter is allocation-free, which is what makes the same code usable from
 * PASSIVE_LEVEL initialisation and from a DISPATCH_LEVEL DPC.
 */
#ifndef IWI_LOG_H
#define IWI_LOG_H

#include <stdarg.h>
#include <stddef.h>

/* Prefix required by AGENTS.md for every debug line. */
#define IWI_LOG_PREFIX "[IWI2200] "

/* Longest line kept in the ring, including the prefix and the NUL. */
#define IWI_LOG_LINE_MAX 192

/* How many recent lines iwi_log_history() can return. */
#define IWI_LOG_RING_LINES 32

typedef void (*iwi_log_sink_fn)(void *context, const char *line);

/* Install the sink.  Passing NULL disables output but keeps the history. */
void iwi_log_init(iwi_log_sink_fn sink, void *context);

/* Format one line, prefix it, store it in the ring and hand it to the sink. */
void iwi_log_vprintf(const char *level, const char *format, va_list args);
void iwi_log_printf(const char *level, const char *format, ...);

#define IWI_LOG_INFO(...) iwi_log_printf("info", __VA_ARGS__)
#define IWI_LOG_WARN(...) iwi_log_printf("warn", __VA_ARGS__)
#define IWI_LOG_ERR(...) iwi_log_printf("err ", __VA_ARGS__)

/* Clear the ring (used at DriverEntry and by the tests). */
void iwi_log_history_reset(void);

/* Number of valid lines currently held, 0..IWI_LOG_RING_LINES. */
unsigned iwi_log_history_count(void);

/* Oldest-first access to the ring; index must be < iwi_log_history_count(). */
const char *iwi_log_history_line(unsigned index);

/* Last line or "" when the ring is empty. */
const char *iwi_log_history_last(void);

/*
 * Dump the whole ring through the sink with an explanatory header.  Called
 * from MiniportHaltEx and from the hang-reset path so a crash report still
 * contains the sequence that led to it.
 */
void iwi_log_history_dump(const char *reason);

#endif /* IWI_LOG_H */
