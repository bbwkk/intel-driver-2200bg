/*
 * iwi2200_diag.c - user-mode diagnostic utility for the Intel PRO/Wireless
 *                  2200BG (PCI\VEN_8086&DEV_4220) on Windows 7 .. Windows 11.
 *
 * Read-only Win32 diagnostic: it never installs, enables, disables or starts
 * anything.  It prints a report that can be pasted into a chat or bug log.
 *
 * Build (project toolchain, no root required):
 *
 *   CC=/home/node/drivers_refactor/intel_2200bg/.toolchain/bin/i686-w64-mingw32-gcc
 *   $CC -std=c11 -Wall -Wextra -Werror -O2 -D_WIN32_WINNT=0x0601 \
 *       -c tools/iwi2200_diag.c -o /tmp/diag32.o
 *   $CC -o /tmp/iwi2200-diag.exe /tmp/diag32.o \
 *       -lsetupapi -ladvapi32 -luser32 -lversion
 *
 * The x86_64-w64-mingw32-gcc compiler is used with the same flags for x64.
 *
 * Implementation notes:
 *   - Only Win32 APIs and the C11 runtime are used (no external libraries).
 *   - All report strings are ASCII literals or UTF-8 produced with
 *     WideCharToMultiByte(CP_UTF8); no printf("%ls") or locale-dependent
 *     case mapping / formatting is used.
 *   - Device problem codes come from DEVPKEY_Device_ProblemCode via
 *     SetupDiGetDevicePropertyW().  CM_Get_DevNode_Status() lives in
 *     cfgmgr32.lib, which is not part of the required link line; the
 *     SetupAPI property is the equivalent and is available on Windows 7+.
 *   - The report is written to stdout and, with -o FILE, to a UTF-8 file
 *     with CRLF line endings.
 */

#define WIN32_LEAN_AND_MEAN

#ifndef WINVER
#define WINVER 0x0601
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif

#include <windows.h>
#include <initguid.h>
#include <setupapi.h>
#include <devguid.h>
#include <devpkey.h>
#include <winsvc.h>
#include <winver.h>
#include <strsafe.h>

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <wchar.h>

#define DIAG_VERSION        "1.0.0"
#define DIAG_MATCH_ID       L"VEN_8086&DEV_4220"
#define DIAG_MATCH_ID_A     "VEN_8086&DEV_4220"
#define DIAG_SERVICE        L"iwi2200"
#define DIAG_SERVICE_A      "iwi2200"
#define DIAG_DRIVER_FILE    L"iwi2200.sys"
#define MAX_MATCHES         16
#define STR_SZ              512
#define PATH_SZ             1024
#define MAX_MSGS            8
#define MSG_SZ              192

#if defined(__GNUC__)
#define DIAG_PRINTF(a, b) __attribute__((format(printf, a, b)))
#else
#define DIAG_PRINTF(a, b)
#endif

/* ------------------------------------------------------------------------- */
/* Report state                                                              */
/* ------------------------------------------------------------------------- */

typedef struct {
    int     present_matches;    /* matches in the DIGCF_PRESENT network set   */
    int     total_matches;      /* matches in the all-classes set             */
    BOOL    enum_failed;        /* SetupAPI enumeration failed                */
    BOOL    service_installed;
    BOOL    service_state_known;
    DWORD   service_state;
    BOOL    service_running;
    BOOL    driver_file_ok;
    char    service_text[MSG_SZ];
    char    file_text[MSG_SZ];
    char    ndis_text[128];
    int     issue_count;
    int     warning_count;
    char    issues[MAX_MSGS][MSG_SZ];
    char    warnings[MAX_MSGS][MSG_SZ];
} Report;

static Report  g_rep;
static HANDLE  g_log = INVALID_HANDLE_VALUE;
static wchar_t g_log_path[PATH_SZ];
static int     g_verbose = 0;
static int     g_log_write_error = 0;

/* Service details shared with the driver-file section. */
static BOOL    g_svc_start_known = FALSE;
static DWORD   g_svc_start_type = 0;
static wchar_t g_svc_image_path[PATH_SZ];

/* ------------------------------------------------------------------------- */
/* Allocation and string helpers                                             */
/* ------------------------------------------------------------------------- */

static void *xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (!p) {
        fputs("iwi2200_diag: out of memory\n", stderr);
        exit(3);
    }
    return p;
}

static void *xcalloc(size_t n, size_t size)
{
    void *p = calloc(n ? n : 1, size ? size : 1);
    if (!p) {
        fputs("iwi2200_diag: out of memory\n", stderr);
        exit(3);
    }
    return p;
}

static void copy_a(char *dst, size_t cap, const char *src)
{
    size_t n;
    if (!dst || cap == 0) {
        return;
    }
    if (!src) {
        dst[0] = '\0';
        return;
    }
    n = strlen(src);
    if (n >= cap) {
        n = cap - 1;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static void copy_w(wchar_t *dst, size_t cap, const wchar_t *src)
{
    size_t n;
    if (!dst || cap == 0) {
        return;
    }
    if (!src) {
        dst[0] = L'\0';
        return;
    }
    n = wcslen(src);
    if (n >= cap) {
        n = cap - 1;
    }
    wmemcpy(dst, src, n);
    dst[n] = L'\0';
}

static void to_utf8(const wchar_t *src, char *dst, size_t cap)
{
    int n;
    if (!dst || cap == 0) {
        return;
    }
    dst[0] = '\0';
    if (!src || !*src || cap > 0x7FFFFFFFu) {
        return;
    }
    n = WideCharToMultiByte(CP_UTF8, 0, src, -1, dst, (int)cap, NULL, NULL);
    if (n <= 0) {
        dst[0] = '\0';
    }
}

static char *wdup_utf8_n(const wchar_t *src, size_t nchars)
{
    int need;
    char *p;

    if (!src || nchars == 0) {
        return NULL;
    }
    if (nchars > 0x7FFFFFFFu) {
        nchars = 0x7FFFFFFFu;
    }
    need = WideCharToMultiByte(CP_UTF8, 0, src, (int)nchars, NULL, 0, NULL, NULL);
    if (need <= 0) {
        return NULL;
    }
    p = (char *)xmalloc((size_t)need + 1);
    if (WideCharToMultiByte(CP_UTF8, 0, src, (int)nchars, p, need, NULL, NULL) <= 0) {
        free(p);
        return NULL;
    }
    p[need] = '\0';
    return p;
}

static void sanitize_one_line(char *s)
{
    size_t i;
    if (!s) {
        return;
    }
    for (i = 0; s[i]; ++i) {
        if (s[i] == '\r' || s[i] == '\n' || s[i] == '\t') {
            s[i] = ' ';
        }
    }
}

static wchar_t up_w(wchar_t c)
{
    if (c >= L'a' && c <= L'z') {
        return (wchar_t)(c - (L'a' - L'A'));
    }
    return c;
}

static BOOL wide_equals_ci_ascii(const wchar_t *a, const wchar_t *b)
{
    while (*a && *b) {
        if (up_w(*a) != up_w(*b)) {
            return FALSE;
        }
        ++a;
        ++b;
    }
    return *a == L'\0' && *b == L'\0';
}

static const wchar_t *wide_find_ci(const wchar_t *hay, const wchar_t *needle)
{
    size_t nlen = wcslen(needle);

    if (nlen == 0) {
        return hay;
    }
    for (; *hay; ++hay) {
        size_t i;
        for (i = 0; i < nlen && hay[i]; ++i) {
            if (up_w(hay[i]) != up_w(needle[i])) {
                break;
            }
        }
        if (i == nlen) {
            return hay;
        }
    }
    return NULL;
}

static BOOL wide_contains_ci(const wchar_t *hay, const wchar_t *needle)
{
    return wide_find_ci(hay, needle) != NULL;
}

static BOOL wide_starts_ci(const wchar_t *s, const wchar_t *prefix)
{
    while (*prefix) {
        if (!*s || up_w(*s) != up_w(*prefix)) {
            return FALSE;
        }
        ++s;
        ++prefix;
    }
    return TRUE;
}

static BOOL multi_sz_contains_ci(const wchar_t *list, const wchar_t *needle)
{
    const wchar_t *p;

    if (!list) {
        return FALSE;
    }
    for (p = list; *p; p += wcslen(p) + 1) {
        if (wide_contains_ci(p, needle)) {
            return TRUE;
        }
    }
    return FALSE;
}

/* ------------------------------------------------------------------------- */
/* Output engine: stdout plus optional UTF-8/CRLF log file                   */
/* ------------------------------------------------------------------------- */

static void out_write(const char *s, size_t n)
{
    size_t start;
    size_t i;

    if (n == 0) {
        return;
    }
    fwrite(s, 1, n, stdout);

    if (g_log == INVALID_HANDLE_VALUE) {
        return;
    }

    start = 0;
    for (i = 0; i < n; ++i) {
        DWORD written = 0;
        if (s[i] != '\n') {
            continue;
        }
        if (i > start) {
            if (!WriteFile(g_log, s + start, (DWORD)(i - start), &written, NULL) ||
                written != (DWORD)(i - start)) {
                g_log_write_error = 1;
            }
        }
        if (!WriteFile(g_log, "\r\n", 2, &written, NULL) || written != 2) {
            g_log_write_error = 1;
        }
        start = i + 1;
    }
    if (start < n) {
        DWORD written = 0;
        if (!WriteFile(g_log, s + start, (DWORD)(n - start), &written, NULL) ||
            written != (DWORD)(n - start)) {
            g_log_write_error = 1;
        }
    }
}

static void out_vformat(int newline, const char *fmt, va_list ap)
{
    char stackbuf[2048];
    char *heap = NULL;
    va_list ap2;
    int n;

    va_copy(ap2, ap);
    n = vsnprintf(stackbuf, sizeof stackbuf, fmt, ap);
    if (n >= 0) {
        if ((size_t)n < sizeof stackbuf) {
            out_write(stackbuf, (size_t)n);
        } else {
            heap = (char *)xmalloc((size_t)n + 1);
            vsnprintf(heap, (size_t)n + 1, fmt, ap2);
            out_write(heap, (size_t)n);
            free(heap);
        }
        if (newline) {
            out_write("\n", 1);
        }
    }
    va_end(ap2);
}

static void out_line(const char *fmt, ...) DIAG_PRINTF(1, 2);
static void out_line(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    out_vformat(1, fmt, ap);
    va_end(ap);
}

static void out_fmt(const char *fmt, ...) DIAG_PRINTF(1, 2);
static void out_fmt(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    out_vformat(0, fmt, ap);
    va_end(ap);
}

static void section(const char *title)
{
    out_line("\n%s\n", title);
    out_line("----------------------------------------------------------------\n");
}

static void field_at(int indent, const char *label, const char *value)
{
    char pad[24];
    int i;

    for (i = 0; i < indent && i < 20; ++i) {
        pad[i] = ' ';
    }
    pad[i] = '\0';
    out_line("%s%-18s: %s\n", pad, label, (value && *value) ? value : "n/a");
}

static void field(const char *label, const char *value)
{
    field_at(4, label, value);
}

static void field_w(int indent, const char *label, const wchar_t *value)
{
    char b[2048];
    if (value && *value) {
        to_utf8(value, b, sizeof b);
    } else {
        copy_a(b, sizeof b, "n/a");
    }
    field_at(indent, label, b);
}

static void field_u32(int indent, const char *label, DWORD value)
{
    char b[32];
    snprintf(b, sizeof b, "%lu", (unsigned long)value);
    field_at(indent, label, b);
}

/* ------------------------------------------------------------------------- */
/* Formatting helpers (locale independent)                                   */
/* ------------------------------------------------------------------------- */

static void fmt_systime(const SYSTEMTIME *st, char *out, size_t cap)
{
    snprintf(out, cap, "%04u-%02u-%02u %02u:%02u:%02u",
             (unsigned)st->wYear, (unsigned)st->wMonth, (unsigned)st->wDay,
             (unsigned)st->wHour, (unsigned)st->wMinute, (unsigned)st->wSecond);
}

static void fmt_date(const SYSTEMTIME *st, char *out, size_t cap)
{
    snprintf(out, cap, "%04u-%02u-%02u",
             (unsigned)st->wYear, (unsigned)st->wMonth, (unsigned)st->wDay);
}

static void fmt_u64(ULONGLONG value, char *out, size_t cap)
{
    char tmp[24];
    int i = 0;
    int j = 0;

    if (!cap) {
        return;
    }
    if (value == 0) {
        if (cap > 1) {
            out[0] = '0';
            out[1] = '\0';
        } else {
            out[0] = '\0';
        }
        return;
    }
    while (value > 0 && i < (int)sizeof tmp) {
        tmp[i++] = (char)('0' + (int)(value % 10));
        value /= 10;
    }
    while (i > 0 && (size_t)j + 1 < cap) {
        out[j++] = tmp[--i];
    }
    out[j] = '\0';
}

static BOOL filetime_is_set(const FILETIME *ft)
{
    return !(ft->dwLowDateTime == 0 && ft->dwHighDateTime == 0);
}

/* ------------------------------------------------------------------------- */
/* Win32 error text (stable ASCII, no FormatMessage / localized strings)     */
/* ------------------------------------------------------------------------- */

static const char *winerr_text(DWORD e)
{
    switch (e) {
    case ERROR_SUCCESS:                   return "success";
    case ERROR_FILE_NOT_FOUND:            return "file not found";
    case ERROR_PATH_NOT_FOUND:            return "path not found";
    case ERROR_ACCESS_DENIED:             return "access denied (try running as Administrator)";
    case ERROR_INSUFFICIENT_BUFFER:       return "insufficient buffer";
    case ERROR_INVALID_PARAMETER:         return "invalid parameter";
    case ERROR_NOT_ENOUGH_MEMORY:         return "not enough memory";
    case ERROR_NOT_FOUND:                 return "not found";
    case ERROR_SERVICE_DOES_NOT_EXIST:    return "service does not exist";
    case ERROR_SERVICE_NOT_ACTIVE:        return "service not active";
    case ERROR_SERVICE_DISABLED:          return "service disabled";
    case ERROR_SERVICE_CANNOT_ACCEPT_CTRL: return "service cannot accept control";
    case ERROR_SERVICE_SPECIFIC_ERROR:    return "service-specific error";
    case ERROR_INVALID_HANDLE:            return "invalid handle";
    case ERROR_CALL_NOT_IMPLEMENTED:      return "not supported on this OS";
    case ERROR_INVALID_DATA:              return "invalid data";
    case ERROR_NO_MORE_ITEMS:             return "no more items";
    case ERROR_NOT_SUPPORTED:             return "not supported";
    case ERROR_BAD_PATHNAME:              return "bad path";
    case ERROR_MOD_NOT_FOUND:             return "module not found";
    case ERROR_PROC_NOT_FOUND:            return "procedure not found";
    default:                              return NULL;
    }
}

static void print_winerr(const char *what, DWORD e)
{
    const char *t = winerr_text(e);
    if (t) {
        out_line("    %s failed: win32 error %lu (%s)\n", what, (unsigned long)e, t);
    } else {
        out_line("    %s failed: win32 error %lu\n", what, (unsigned long)e);
    }
}

/* ------------------------------------------------------------------------- */
/* Issues and warnings                                                       */
/* ------------------------------------------------------------------------- */

static void add_issue(const char *fmt, ...) DIAG_PRINTF(1, 2);
static void add_issue(const char *fmt, ...)
{
    va_list ap;
    if (g_rep.issue_count >= MAX_MSGS) {
        return;
    }
    va_start(ap, fmt);
    vsnprintf(g_rep.issues[g_rep.issue_count], MSG_SZ, fmt, ap);
    va_end(ap);
    g_rep.issue_count++;
}

static void add_warning(const char *fmt, ...) DIAG_PRINTF(1, 2);
static void add_warning(const char *fmt, ...)
{
    va_list ap;
    if (g_rep.warning_count >= MAX_MSGS) {
        return;
    }
    va_start(ap, fmt);
    vsnprintf(g_rep.warnings[g_rep.warning_count], MSG_SZ, fmt, ap);
    va_end(ap);
    g_rep.warning_count++;
}

/* ------------------------------------------------------------------------- */
/* Registry helpers                                                          */
/* ------------------------------------------------------------------------- */

static LONG reg_get_string(HKEY root, const wchar_t *subkey, const wchar_t *value,
                           wchar_t *out, size_t cch)
{
    HKEY h = NULL;
    DWORD type = 0;
    DWORD bytes;
    LONG rc;

    if (!out || cch == 0) {
        return ERROR_INVALID_PARAMETER;
    }
    out[0] = L'\0';
    bytes = (DWORD)(cch * sizeof(wchar_t));

    rc = RegOpenKeyExW(root, subkey, 0, KEY_READ, &h);
    if (rc != ERROR_SUCCESS) {
        return rc;
    }
    rc = RegQueryValueExW(h, value, NULL, &type, (LPBYTE)out, &bytes);
    RegCloseKey(h);
    if (rc != ERROR_SUCCESS) {
        out[0] = L'\0';
        return rc;
    }
    if (type != REG_SZ && type != REG_EXPAND_SZ) {
        out[0] = L'\0';
        return ERROR_INVALID_DATA;
    }
    out[cch - 1] = L'\0';
    return ERROR_SUCCESS;
}

static BOOL build_driver_key_path(const wchar_t *driver_key, wchar_t *out, size_t cch)
{
    if (!driver_key || !*driver_key) {
        return FALSE;
    }
    if (FAILED(StringCchCopyW(out, cch, L"SYSTEM\\CurrentControlSet\\Control\\Class\\"))) {
        return FALSE;
    }
    if (FAILED(StringCchCatW(out, cch, driver_key))) {
        return FALSE;
    }
    return TRUE;
}

static BOOL driver_reg_string(const wchar_t *driver_key, const wchar_t *value,
                              wchar_t *out, size_t cch)
{
    wchar_t subkey[STR_SZ + 96];
    LONG rc;

    if (!out || cch == 0) {
        return FALSE;
    }
    out[0] = L'\0';
    if (!build_driver_key_path(driver_key, subkey, sizeof subkey / sizeof subkey[0])) {
        return FALSE;
    }
    rc = reg_get_string(HKEY_LOCAL_MACHINE, subkey, value, out, cch);
    return rc == ERROR_SUCCESS && out[0] != L'\0';
}

/* ------------------------------------------------------------------------- */
/* SetupAPI property helpers                                                 */
/* ------------------------------------------------------------------------- */

static BOOL devprop_str(HDEVINFO set, PSP_DEVINFO_DATA info, const DEVPROPKEY *key,
                        wchar_t *out, size_t cch)
{
    DEVPROPTYPE type = 0;
    DWORD need = 0;

    if (!out || cch < 2) {
        return FALSE;
    }
    out[0] = L'\0';
    if (!SetupDiGetDevicePropertyW(set, info, key, &type, (PBYTE)out,
                                   (DWORD)(cch * sizeof(wchar_t)), &need, 0)) {
        return FALSE;
    }
    if (type != DEVPROP_TYPE_STRING) {
        out[0] = L'\0';
        return FALSE;
    }
    out[cch - 1] = L'\0';
    return out[0] != L'\0';
}

static BOOL devprop_u32(HDEVINFO set, PSP_DEVINFO_DATA info, const DEVPROPKEY *key,
                        DWORD *out)
{
    DEVPROPTYPE type = 0;
    DWORD value = 0;
    DWORD need = 0;

    if (!SetupDiGetDevicePropertyW(set, info, key, &type, (PBYTE)&value,
                                   sizeof value, &need, 0)) {
        return FALSE;
    }
    if (type != DEVPROP_TYPE_UINT32 || need != sizeof value) {
        return FALSE;
    }
    *out = value;
    return TRUE;
}

static BOOL devprop_bool(HDEVINFO set, PSP_DEVINFO_DATA info, const DEVPROPKEY *key,
                         BOOL *out)
{
    DEVPROPTYPE type = 0;
    BYTE value = 0;
    DWORD need = 0;

    if (!SetupDiGetDevicePropertyW(set, info, key, &type, (PBYTE)&value,
                                   sizeof value, &need, 0)) {
        return FALSE;
    }
    if (type != DEVPROP_TYPE_BOOLEAN || need != sizeof value) {
        return FALSE;
    }
    *out = value ? TRUE : FALSE;
    return TRUE;
}

static BOOL devprop_filetime(HDEVINFO set, PSP_DEVINFO_DATA info, const DEVPROPKEY *key,
                             FILETIME *out)
{
    DEVPROPTYPE type = 0;
    FILETIME value;
    DWORD need = 0;

    ZeroMemory(&value, sizeof value);
    if (!SetupDiGetDevicePropertyW(set, info, key, &type, (PBYTE)&value,
                                   sizeof value, &need, 0)) {
        return FALSE;
    }
    if (type != DEVPROP_TYPE_FILETIME || need != sizeof value) {
        return FALSE;
    }
    *out = value;
    return TRUE;
}

static BOOL devprop_alloc(HDEVINFO set, PSP_DEVINFO_DATA info, const DEVPROPKEY *key,
                          DEVPROPTYPE *type, BYTE **data, DWORD *bytes)
{
    DWORD need = 0;
    BYTE *buf;

    *data = NULL;
    *bytes = 0;
    if (!SetupDiGetDevicePropertyW(set, info, key, type, NULL, 0, &need, 0)) {
        DWORD e = GetLastError();
        if (e != ERROR_INSUFFICIENT_BUFFER) {
            return FALSE;
        }
    }
    if (need == 0) {
        return TRUE;
    }
    buf = (BYTE *)xmalloc(need);
    if (!SetupDiGetDevicePropertyW(set, info, key, type, buf, need, &need, 0)) {
        free(buf);
        return FALSE;
    }
    *data = buf;
    *bytes = need;
    return TRUE;
}

static BOOL spdrp_str(HDEVINFO set, PSP_DEVINFO_DATA info, DWORD prop,
                      wchar_t *out, size_t cch)
{
    DWORD type = 0;
    DWORD bytes = 0;

    if (!out || cch < 2) {
        return FALSE;
    }
    out[0] = L'\0';
    if (!SetupDiGetDeviceRegistryPropertyW(set, info, prop, &type, (PBYTE)out,
                                           (DWORD)((cch - 1) * sizeof(wchar_t)), &bytes)) {
        return FALSE;
    }
    if (type != REG_SZ && type != REG_EXPAND_SZ) {
        out[0] = L'\0';
        return FALSE;
    }
    out[cch - 1] = L'\0';
    return out[0] != L'\0';
}

static BOOL spdrp_dword(HDEVINFO set, PSP_DEVINFO_DATA info, DWORD prop, DWORD *out)
{
    DWORD type = 0;
    DWORD value = 0;
    DWORD bytes = 0;

    if (!SetupDiGetDeviceRegistryPropertyW(set, info, prop, &type, (PBYTE)&value,
                                           sizeof value, &bytes)) {
        return FALSE;
    }
    if (type != REG_DWORD || bytes != sizeof value) {
        return FALSE;
    }
    *out = value;
    return TRUE;
}

static wchar_t *spdrp_multi_alloc(HDEVINFO set, PSP_DEVINFO_DATA info, DWORD prop,
                                  DWORD *out_bytes)
{
    DWORD type = 0;
    DWORD need = 0;
    wchar_t *buf;

    if (!SetupDiGetDeviceRegistryPropertyW(set, info, prop, &type, NULL, 0, &need)) {
        DWORD e = GetLastError();
        if (e != ERROR_INSUFFICIENT_BUFFER || need == 0) {
            return NULL;
        }
    }
    if (need == 0) {
        return NULL;
    }
    buf = (wchar_t *)xcalloc((size_t)need + sizeof(wchar_t), 1);
    if (!SetupDiGetDeviceRegistryPropertyW(set, info, prop, &type, (PBYTE)buf, need, &need)) {
        free(buf);
        return NULL;
    }
    if (type != REG_MULTI_SZ) {
        free(buf);
        return NULL;
    }
    buf[need / sizeof(wchar_t)] = L'\0';
    if (out_bytes) {
        *out_bytes = need;
    }
    return buf;
}

/* ------------------------------------------------------------------------- */
/* GUID / property-key and property-type names                               */
/* ------------------------------------------------------------------------- */

static void format_guid(const GUID *g, char *out, size_t cap)
{
    snprintf(out, cap, "{%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}",
             (unsigned long)g->Data1,
             (unsigned)g->Data2,
             (unsigned)g->Data3,
             (unsigned)g->Data4[0], (unsigned)g->Data4[1],
             (unsigned)g->Data4[2], (unsigned)g->Data4[3],
             (unsigned)g->Data4[4], (unsigned)g->Data4[5],
             (unsigned)g->Data4[6], (unsigned)g->Data4[7]);
}

static void format_devpropkey(const DEVPROPKEY *key, char *out, size_t cap)
{
    char guid[64];
    format_guid(&key->fmtid, guid, sizeof guid);
    snprintf(out, cap, "%s,%lu", guid, (unsigned long)key->pid);
}

typedef struct {
    const DEVPROPKEY *key;
    const char       *name;
} KnownProp;

static const KnownProp g_known_props[] = {
    { &DEVPKEY_NAME,                       "DEVPKEY_NAME" },
    { &DEVPKEY_Device_DeviceDesc,          "DEVPKEY_Device_DeviceDesc" },
    { &DEVPKEY_Device_HardwareIds,         "DEVPKEY_Device_HardwareIds" },
    { &DEVPKEY_Device_CompatibleIds,       "DEVPKEY_Device_CompatibleIds" },
    { &DEVPKEY_Device_Service,             "DEVPKEY_Device_Service" },
    { &DEVPKEY_Device_Class,               "DEVPKEY_Device_Class" },
    { &DEVPKEY_Device_ClassGuid,           "DEVPKEY_Device_ClassGuid" },
    { &DEVPKEY_Device_Driver,              "DEVPKEY_Device_Driver" },
    { &DEVPKEY_Device_ConfigFlags,         "DEVPKEY_Device_ConfigFlags" },
    { &DEVPKEY_Device_Manufacturer,        "DEVPKEY_Device_Manufacturer" },
    { &DEVPKEY_Device_FriendlyName,        "DEVPKEY_Device_FriendlyName" },
    { &DEVPKEY_Device_LocationInfo,        "DEVPKEY_Device_LocationInfo" },
    { &DEVPKEY_Device_Capabilities,        "DEVPKEY_Device_Capabilities" },
    { &DEVPKEY_Device_UINumber,            "DEVPKEY_Device_UINumber" },
    { &DEVPKEY_Device_EnumeratorName,      "DEVPKEY_Device_EnumeratorName" },
    { &DEVPKEY_Device_BusNumber,           "DEVPKEY_Device_BusNumber" },
    { &DEVPKEY_Device_Address,             "DEVPKEY_Device_Address" },
    { &DEVPKEY_Device_InstallState,        "DEVPKEY_Device_InstallState" },
    { &DEVPKEY_Device_IsPresent,           "DEVPKEY_Device_IsPresent" },
    { &DEVPKEY_Device_ProblemCode,         "DEVPKEY_Device_ProblemCode" },
    { &DEVPKEY_Device_DriverVersion,       "DEVPKEY_Device_DriverVersion" },
    { &DEVPKEY_Device_DriverDate,          "DEVPKEY_Device_DriverDate" },
    { &DEVPKEY_Device_DriverProvider,      "DEVPKEY_Device_DriverProvider" },
    { &DEVPKEY_Device_DriverDesc,          "DEVPKEY_Device_DriverDesc" },
    { &DEVPKEY_Device_DriverInfPath,       "DEVPKEY_Device_DriverInfPath" },
    { &DEVPKEY_Device_DriverInfSection,    "DEVPKEY_Device_DriverInfSection" },
    { &DEVPKEY_Device_DriverInfSectionExt, "DEVPKEY_Device_DriverInfSectionExt" },
    { &DEVPKEY_Device_DriverRank,          "DEVPKEY_Device_DriverRank" },
    { &DEVPKEY_Device_MatchingDeviceId,    "DEVPKEY_Device_MatchingDeviceId" },
    { &DEVPKEY_Device_InstanceId,          "DEVPKEY_Device_InstanceId" },
    { &DEVPKEY_Device_HasProblem,          "DEVPKEY_Device_HasProblem" },
    { &DEVPKEY_Device_DevNodeStatus,       "DEVPKEY_Device_DevNodeStatus" },
    { &DEVPKEY_Device_RemovalPolicy,       "DEVPKEY_Device_RemovalPolicy" },
    { &DEVPKEY_Device_Parent,              "DEVPKEY_Device_Parent" },
    { &DEVPKEY_Device_ContainerId,         "DEVPKEY_Device_ContainerId" },
    { &DEVPKEY_Device_Model,               "DEVPKEY_Device_Model" },
    { &DEVPKEY_Device_FirmwareVersion,     "DEVPKEY_Device_FirmwareVersion" },
    { &DEVPKEY_Device_FirstInstallDate,    "DEVPKEY_Device_FirstInstallDate" },
    { &DEVPKEY_Device_LastArrivalDate,     "DEVPKEY_Device_LastArrivalDate" },
    { &DEVPKEY_Device_LastRemovalDate,     "DEVPKEY_Device_LastRemovalDate" }
};

static const char *known_prop_name(const DEVPROPKEY *key)
{
    size_t i;
    for (i = 0; i < sizeof g_known_props / sizeof g_known_props[0]; ++i) {
        if (memcmp(&g_known_props[i].key->fmtid, &key->fmtid, sizeof(GUID)) == 0 &&
            g_known_props[i].key->pid == key->pid) {
            return g_known_props[i].name;
        }
    }
    return NULL;
}

static const char *devprop_type_name(DEVPROPTYPE type)
{
    switch (type) {
    case DEVPROP_TYPE_EMPTY:                      return "EMPTY";
    case DEVPROP_TYPE_NULL:                       return "NULL";
    case DEVPROP_TYPE_SBYTE:                      return "SBYTE";
    case DEVPROP_TYPE_BYTE:                       return "BYTE";
    case DEVPROP_TYPE_INT16:                      return "INT16";
    case DEVPROP_TYPE_UINT16:                     return "UINT16";
    case DEVPROP_TYPE_INT32:                      return "INT32";
    case DEVPROP_TYPE_UINT32:                     return "UINT32";
    case DEVPROP_TYPE_INT64:                      return "INT64";
    case DEVPROP_TYPE_UINT64:                     return "UINT64";
    case DEVPROP_TYPE_FLOAT:                      return "FLOAT";
    case DEVPROP_TYPE_DOUBLE:                     return "DOUBLE";
    case DEVPROP_TYPE_DECIMAL:                    return "DECIMAL";
    case DEVPROP_TYPE_GUID:                       return "GUID";
    case DEVPROP_TYPE_CURRENCY:                   return "CURRENCY";
    case DEVPROP_TYPE_DATE:                       return "DATE";
    case DEVPROP_TYPE_FILETIME:                   return "FILETIME";
    case DEVPROP_TYPE_BOOLEAN:                    return "BOOLEAN";
    case DEVPROP_TYPE_STRING:                     return "STRING";
    case DEVPROP_TYPE_STRING_LIST:                return "STRING_LIST";
    case DEVPROP_TYPE_SECURITY_DESCRIPTOR:        return "SECURITY_DESCRIPTOR";
    case DEVPROP_TYPE_SECURITY_DESCRIPTOR_STRING: return "SECURITY_DESCRIPTOR_STRING";
    case DEVPROP_TYPE_DEVPROPKEY:                 return "DEVPROPKEY";
    case DEVPROP_TYPE_DEVPROPTYPE:                return "DEVPROPTYPE";
    case DEVPROP_TYPE_BINARY:                     return "BINARY";
    case DEVPROP_TYPE_ERROR:                      return "ERROR";
    case DEVPROP_TYPE_NTSTATUS:                   return "NTSTATUS";
    case DEVPROP_TYPE_STRING_INDIRECT:            return "STRING_INDIRECT";
    default:                                      return NULL;
    }
}

/* ------------------------------------------------------------------------- */
/* Problem codes (values from cfgmgr32.h; names kept local because the       */
/* MinGW headers used here do not define CM_PROB_* macros)                   */
/* ------------------------------------------------------------------------- */

typedef struct {
    DWORD       code;
    const char *name;
    const char *hint;
} ProblemInfo;

static const ProblemInfo g_problems[] = {
    {  0, "CM_PROB_NONE",                     "no problem" },
    {  1, "CM_PROB_NOT_CONFIGURED",           "device is not configured" },
    {  2, "CM_PROB_DEVLOADER_FAILED",         "device loader failed" },
    {  3, "CM_PROB_OUT_OF_MEMORY",            "out of memory" },
    {  4, "CM_PROB_ENTRY_IS_WRONG_TYPE",      "registry entry has the wrong type" },
    {  5, "CM_PROB_LACKED_ARBITRATOR",        "resource arbitrator failed" },
    {  6, "CM_PROB_BOOT_CONFIG_CONFLICT",     "boot configuration conflict" },
    {  7, "CM_PROB_FAILED_FILTER",            "filter driver failed" },
    {  8, "CM_PROB_DEVLOADER_NOT_FOUND",      "device loader not found" },
    {  9, "CM_PROB_INVALID_DATA",             "invalid device data" },
    { 10, "CM_PROB_FAILED_START",             "device cannot start (Code 10)" },
    { 11, "CM_PROB_LIAR",                     "device reported a false resource" },
    { 12, "CM_PROB_NORMAL_CONFLICT",          "resource conflict (Code 12)" },
    { 13, "CM_PROB_NOT_VERIFIED",             "device not verified" },
    { 14, "CM_PROB_NEED_RESTART",             "restart required (Code 14)" },
    { 15, "CM_PROB_REENUMERATION",            "device needs re-enumeration" },
    { 16, "CM_PROB_PARTIAL_LOG_CONF",         "partial log configuration" },
    { 17, "CM_PROB_UNKNOWN_RESOURCE",         "unknown resource" },
    { 18, "CM_PROB_REINSTALL",                "reinstall the driver (Code 18)" },
    { 19, "CM_PROB_REGISTRY",                 "registry problem" },
    { 20, "CM_PROB_VXDLDR",                   "VxD loader problem" },
    { 21, "CM_PROB_WILL_BE_REMOVED",          "device will be removed" },
    { 22, "CM_PROB_DISABLED",                 "device is disabled (Code 22)" },
    { 23, "CM_PROB_DEVLOADER_NOT_READY",      "device loader not ready" },
    { 24, "CM_PROB_DEVICE_NOT_THERE",         "device is not present (Code 24)" },
    { 25, "CM_PROB_MOVED",                    "device moved" },
    { 26, "CM_PROB_TOO_EARLY",                "device started too early" },
    { 27, "CM_PROB_NO_VALID_LOG_CONF",        "no valid log configuration" },
    { 28, "CM_PROB_FAILED_INSTALL",           "drivers are not installed (Code 28)" },
    { 29, "CM_PROB_HARDWARE_DISABLED",        "hardware disabled" },
    { 30, "CM_PROB_CANT_SHARE_IRQ",           "cannot share IRQ" },
    { 31, "CM_PROB_FAILED_ADD",               "device failed to add (Code 31)" },
    { 32, "CM_PROB_DISABLED_SERVICE",         "driver service disabled (Code 32)" },
    { 33, "CM_PROB_TRANSLATION_FAILED",       "resource translation failed" },
    { 34, "CM_PROB_NO_SOFTCONFIG",            "no soft configuration" },
    { 35, "CM_PROB_BIOS_TABLE",               "BIOS table problem" },
    { 36, "CM_PROB_IRQ_TRANSLATION_FAILED",   "IRQ translation failed" },
    { 37, "CM_PROB_FAILED_DRIVER_ENTRY",      "driver entry failed" },
    { 38, "CM_PROB_DRIVER_FAILED_PRIOR_UNLOAD", "previous driver instance failed to unload" },
    { 39, "CM_PROB_DRIVER_FAILED_LOAD",       "driver failed to load (Code 39)" },
    { 40, "CM_PROB_DRIVER_SERVICE_KEY_INVALID", "driver service key is invalid" },
    { 41, "CM_PROB_LEGACY_SERVICE_NO_DEVICES", "legacy service has no devices" },
    { 42, "CM_PROB_DUPLICATE_DEVICE",         "duplicate device" },
    { 43, "CM_PROB_FAILED_POST_START",        "driver reported a post-start failure (Code 43)" },
    { 44, "CM_PROB_HALTED",                   "device halted" },
    { 45, "CM_PROB_PHANTOM",                  "device is not present (phantom, Code 45)" },
    { 46, "CM_PROB_SYSTEM_SHUTDOWN",          "system shutdown in progress" },
    { 47, "CM_PROB_HELD_FOR_EJECT",           "device held for eject" },
    { 48, "CM_PROB_DRIVER_BLOCKED",           "driver blocked by policy (Code 48)" },
    { 49, "CM_PROB_REGISTRY_TOO_LARGE",       "registry too large" },
    { 50, "CM_PROB_SETPROPERTIES_FAILED",     "failed to set device properties" },
    { 51, "CM_PROB_WAITING_ON_DEPENDENCY",    "waiting on a dependency" },
    { 52, "CM_PROB_UNSIGNED_DRIVER",          "driver is not signed (Code 52)" }
};

static const char *problem_name(DWORD code)
{
    size_t i;
    for (i = 0; i < sizeof g_problems / sizeof g_problems[0]; ++i) {
        if (g_problems[i].code == code) {
            return g_problems[i].name;
        }
    }
    return NULL;
}

static const char *problem_hint(DWORD code)
{
    size_t i;
    for (i = 0; i < sizeof g_problems / sizeof g_problems[0]; ++i) {
        if (g_problems[i].code == code) {
            return g_problems[i].hint;
        }
    }
    return NULL;
}

/* ------------------------------------------------------------------------- */
/* File information: existence, size, timestamps, version resource           */
/* ------------------------------------------------------------------------- */

typedef struct {
    BOOL    exists;
    DWORD   error;
    DWORD   attributes;
    ULONGLONG size;
    FILETIME mtime;
    char    file_version[64];
    char    file_date[32];
    wchar_t company[256];
    wchar_t file_description[256];
} FileInfo;

static void query_version_string(void *block, WORD lang, WORD codepage,
                                 const wchar_t *name, wchar_t *out, size_t cch)
{
    wchar_t sub[160];
    LPVOID value = NULL;
    UINT value_len = 0;
    static const wchar_t hex[] = L"0123456789ABCDEF";

    out[0] = L'\0';
    if (FAILED(StringCchCopyW(sub, sizeof sub / sizeof sub[0], L"\\StringFileInfo\\"))) {
        return;
    }
    {
        wchar_t part[5];
        part[0] = hex[(lang >> 12) & 0x0F];
        part[1] = hex[(lang >> 8) & 0x0F];
        part[2] = hex[(lang >> 4) & 0x0F];
        part[3] = hex[lang & 0x0F];
        part[4] = L'\0';
        if (FAILED(StringCchCatW(sub, sizeof sub / sizeof sub[0], part))) {
            return;
        }
    }
    {
        wchar_t part[5];
        part[0] = hex[(codepage >> 12) & 0x0F];
        part[1] = hex[(codepage >> 8) & 0x0F];
        part[2] = hex[(codepage >> 4) & 0x0F];
        part[3] = hex[codepage & 0x0F];
        part[4] = L'\0';
        if (FAILED(StringCchCatW(sub, sizeof sub / sizeof sub[0], part))) {
            return;
        }
    }
    if (FAILED(StringCchCatW(sub, sizeof sub / sizeof sub[0], L"\\")) ||
        FAILED(StringCchCatW(sub, sizeof sub / sizeof sub[0], name))) {
        return;
    }
    if (!VerQueryValueW(block, sub, &value, &value_len) || !value ||
        value_len < sizeof(wchar_t)) {
        return;
    }
    {
        const wchar_t *s = (const wchar_t *)value;
        size_t n = value_len / sizeof(wchar_t);
        if (n > 0 && s[n - 1] == L'\0') {
            --n;
        }
        if (n >= cch) {
            n = cch - 1;
        }
        wmemcpy(out, s, n);
        out[n] = L'\0';
    }
}

static void fileinfo_load_version(const wchar_t *path, FileInfo *fi)
{
    DWORD dummy = 0;
    DWORD size;
    void *block;
    VS_FIXEDFILEINFO *ffi = NULL;
    UINT ffi_len = 0;

    size = GetFileVersionInfoSizeW(path, &dummy);
    if (size == 0) {
        return;
    }
    block = xmalloc(size);
    if (!GetFileVersionInfoW(path, 0, size, block)) {
        free(block);
        return;
    }

    if (VerQueryValueW(block, L"\\", (LPVOID *)&ffi, &ffi_len) && ffi &&
        ffi_len >= sizeof(VS_FIXEDFILEINFO) && ffi->dwSignature == 0xFEEF04BDu) {
        snprintf(fi->file_version, sizeof fi->file_version, "%u.%u.%u.%u",
                 (unsigned)HIWORD(ffi->dwFileVersionMS),
                 (unsigned)LOWORD(ffi->dwFileVersionMS),
                 (unsigned)HIWORD(ffi->dwFileVersionLS),
                 (unsigned)LOWORD(ffi->dwFileVersionLS));
        if (ffi->dwFileDateMS != 0 || ffi->dwFileDateLS != 0) {
            FILETIME ft;
            SYSTEMTIME st;
            ft.dwHighDateTime = ffi->dwFileDateMS;
            ft.dwLowDateTime = ffi->dwFileDateLS;
            if (FileTimeToSystemTime(&ft, &st)) {
                fmt_date(&st, fi->file_date, sizeof fi->file_date);
            }
        }
    }

    {
        struct LangCp {
            WORD lang;
            WORD codepage;
        };
        struct LangCp *trans = NULL;
        UINT trans_len = 0;
        if (VerQueryValueW(block, L"\\VarFileInfo\\Translation",
                           (LPVOID *)&trans, &trans_len) &&
            trans && trans_len >= sizeof(struct LangCp)) {
            query_version_string(block, trans[0].lang, trans[0].codepage,
                                 L"CompanyName", fi->company,
                                 sizeof fi->company / sizeof fi->company[0]);
            query_version_string(block, trans[0].lang, trans[0].codepage,
                                 L"FileDescription", fi->file_description,
                                 sizeof fi->file_description / sizeof fi->file_description[0]);
        }
    }

    free(block);
}

static void fileinfo_query(const wchar_t *path, FileInfo *fi)
{
    WIN32_FILE_ATTRIBUTE_DATA ad;

    ZeroMemory(fi, sizeof *fi);
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &ad)) {
        fi->error = GetLastError();
        return;
    }
    fi->exists = TRUE;
    fi->attributes = ad.dwFileAttributes;
    fi->size = ((ULONGLONG)ad.nFileSizeHigh << 32) | (ULONGLONG)ad.nFileSizeLow;
    fi->mtime = ad.ftLastWriteTime;
    fileinfo_load_version(path, fi);
}

/* ------------------------------------------------------------------------- */
/* Path helpers                                                              */
/* ------------------------------------------------------------------------- */

static BOOL process_is_wow64(void)
{
#ifdef _WIN64
    return FALSE;
#else
    BOOL wow = FALSE;
    if (!IsWow64Process(GetCurrentProcess(), &wow)) {
        return FALSE;
    }
    return wow ? TRUE : FALSE;
#endif
}

static BOOL get_windows_dir(wchar_t *out, size_t cch)
{
    DWORD n;

    if (!out || cch == 0) {
        return FALSE;
    }
    n = GetWindowsDirectoryW(out, (UINT)cch);
    return n > 0 && (size_t)n < cch;
}

static BOOL join_root(const wchar_t *root, const wchar_t *tail, wchar_t *out, size_t cch)
{
    size_t n;

    if (!root || !tail) {
        return FALSE;
    }
    n = wcslen(root);
    if (FAILED(StringCchCopyW(out, cch, root))) {
        return FALSE;
    }
    if (n == 0 || (root[n - 1] != L'\\' && root[n - 1] != L'/')) {
        if (FAILED(StringCchCatW(out, cch, L"\\"))) {
            return FALSE;
        }
    }
    return SUCCEEDED(StringCchCatW(out, cch, tail));
}

static BOOL make_sysnative_path(const wchar_t *path, wchar_t *out, size_t cch)
{
    const wchar_t *p = wide_find_ci(path, L"\\System32\\");
    wchar_t tmp[PATH_SZ];
    size_t prefix;

    if (!p) {
        return FALSE;
    }
    prefix = (size_t)(p - path);
    if (prefix >= sizeof tmp / sizeof tmp[0]) {
        return FALSE;
    }
    wmemcpy(tmp, path, prefix);
    tmp[prefix] = L'\0';
    if (FAILED(StringCchCatW(tmp, sizeof tmp / sizeof tmp[0], L"\\Sysnative\\"))) {
        return FALSE;
    }
    if (FAILED(StringCchCatW(tmp, sizeof tmp / sizeof tmp[0], p + 10))) {
        return FALSE;
    }
    return SUCCEEDED(StringCchCopyW(out, cch, tmp));
}

static void fileinfo_query_resilient(const wchar_t *path, FileInfo *fi,
                                     wchar_t *actual, size_t cch)
{
    copy_w(actual, cch, path);
    fileinfo_query(path, fi);
    if (!fi->exists && process_is_wow64()) {
        wchar_t alt[PATH_SZ];
        if (make_sysnative_path(path, alt, sizeof alt / sizeof alt[0])) {
            FileInfo alt_fi;
            fileinfo_query(alt, &alt_fi);
            if (alt_fi.exists) {
                *fi = alt_fi;
                copy_w(actual, cch, alt);
            }
        }
    }
}

static BOOL resolve_image_path(const wchar_t *image_path, wchar_t *out, size_t cch)
{
    wchar_t token[PATH_SZ];
    wchar_t expanded[PATH_SZ * 2];
    wchar_t windir[PATH_SZ];
    const wchar_t *p = image_path;
    size_t n = 0;
    DWORD r;

    if (!image_path || !*image_path || !out || cch == 0) {
        return FALSE;
    }
    out[0] = L'\0';

    while (*p == L' ' || *p == L'\t') {
        ++p;
    }
    if (*p == L'"') {
        ++p;
        while (*p && *p != L'"' && n + 1 < sizeof token / sizeof token[0]) {
            token[n++] = *p++;
        }
    } else {
        while (*p && n + 1 < sizeof token / sizeof token[0]) {
            token[n++] = *p++;
        }
        while (n > 0 && (token[n - 1] == L' ' || token[n - 1] == L'\t')) {
            --n;
        }
    }
    token[n] = L'\0';
    if (!token[0]) {
        return FALSE;
    }

    r = ExpandEnvironmentStringsW(token, expanded,
                                  (DWORD)(sizeof expanded / sizeof expanded[0]));
    if (r == 0) {
        copy_w(expanded, sizeof expanded / sizeof expanded[0], token);
    }
    if (!get_windows_dir(windir, sizeof windir / sizeof windir[0])) {
        return FALSE;
    }

    if (wide_starts_ci(expanded, L"\\SystemRoot\\")) {
        wchar_t tmp[PATH_SZ * 2];
        if (!join_root(windir, expanded + 12, tmp, sizeof tmp / sizeof tmp[0])) {
            return FALSE;
        }
        copy_w(expanded, sizeof expanded / sizeof expanded[0], tmp);
    } else if (wide_starts_ci(expanded, L"SystemRoot\\")) {
        wchar_t tmp[PATH_SZ * 2];
        if (!join_root(windir, expanded + 11, tmp, sizeof tmp / sizeof tmp[0])) {
            return FALSE;
        }
        copy_w(expanded, sizeof expanded / sizeof expanded[0], tmp);
    } else if (wide_starts_ci(expanded, L"\\??\\")) {
        wchar_t tmp[PATH_SZ * 2];
        copy_w(tmp, sizeof tmp / sizeof tmp[0], expanded + 4);
        copy_w(expanded, sizeof expanded / sizeof expanded[0], tmp);
    }

    {
        BOOL absolute = FALSE;
        if (((expanded[0] >= L'A' && expanded[0] <= L'Z') ||
             (expanded[0] >= L'a' && expanded[0] <= L'z')) &&
            expanded[1] == L':') {
            absolute = TRUE;
        }
        if (!absolute && expanded[0] != L'\\') {
            wchar_t tmp[PATH_SZ * 2];
            if (!join_root(windir, expanded, tmp, sizeof tmp / sizeof tmp[0])) {
                return FALSE;
            }
            copy_w(expanded, sizeof expanded / sizeof expanded[0], tmp);
        } else if (!absolute && expanded[0] == L'\\' && expanded[1] != L'\\') {
            wchar_t tmp[PATH_SZ * 2];
            tmp[0] = windir[0];
            tmp[1] = windir[1];
            tmp[2] = L'\0';
            if (FAILED(StringCchCatW(tmp, sizeof tmp / sizeof tmp[0], expanded))) {
                return FALSE;
            }
            copy_w(expanded, sizeof expanded / sizeof expanded[0], tmp);
        }
    }

    {
        wchar_t full[PATH_SZ * 2];
        DWORD fr = GetFullPathNameW(expanded,
                                    (DWORD)(sizeof full / sizeof full[0]),
                                    full, NULL);
        if (fr > 0 && fr < sizeof full / sizeof full[0]) {
            copy_w(out, cch, full);
        } else {
            copy_w(out, cch, expanded);
        }
    }
    return out[0] != L'\0';
}

/* ------------------------------------------------------------------------- */
/* Device information                                                        */
/* ------------------------------------------------------------------------- */

typedef struct {
    HDEVINFO        set;
    SP_DEVINFO_DATA info;
    BOOL            from_present;
    BOOL            present_known;
    BOOL            is_present;
    BOOL            problem_known;
    DWORD           problem;
    BOOL            config_known;
    DWORD           config_flags;
    wchar_t         desc[STR_SZ];
    wchar_t         instance[STR_SZ];
    wchar_t         service[256];
    wchar_t         driver_key[STR_SZ];
    char            driver_version[128];
    char            driver_date[64];
    wchar_t         manufacturer[STR_SZ];
    wchar_t         inf_path[STR_SZ];
    wchar_t         inf_section[256];
    wchar_t         location[STR_SZ];
} DevInfo;

typedef struct {
    DevInfo items[MAX_MATCHES];
    int     count;
    DWORD   scanned;
} MatchList;

static void devinfo_load(DevInfo *di)
{
    wchar_t tmp[STR_SZ];
    FILETIME ft;
    SYSTEMTIME st;

    if (!SetupDiGetDeviceInstanceIdW(di->set, &di->info, di->instance,
                                     sizeof di->instance / sizeof di->instance[0],
                                     NULL)) {
        copy_w(di->instance, sizeof di->instance / sizeof di->instance[0],
               L"<unknown instance id>");
    }

    if (!spdrp_str(di->set, &di->info, SPDRP_DEVICEDESC,
                   di->desc, sizeof di->desc / sizeof di->desc[0])) {
        devprop_str(di->set, &di->info, &DEVPKEY_Device_DeviceDesc,
                    di->desc, sizeof di->desc / sizeof di->desc[0]);
    }
    if (!spdrp_str(di->set, &di->info, SPDRP_SERVICE,
                   di->service, sizeof di->service / sizeof di->service[0])) {
        devprop_str(di->set, &di->info, &DEVPKEY_Device_Service,
                    di->service, sizeof di->service / sizeof di->service[0]);
    }
    if (!spdrp_str(di->set, &di->info, SPDRP_DRIVER,
                   di->driver_key, sizeof di->driver_key / sizeof di->driver_key[0])) {
        devprop_str(di->set, &di->info, &DEVPKEY_Device_Driver,
                    di->driver_key, sizeof di->driver_key / sizeof di->driver_key[0]);
    }
    if (!spdrp_str(di->set, &di->info, SPDRP_MFG,
                   di->manufacturer, sizeof di->manufacturer / sizeof di->manufacturer[0])) {
        devprop_str(di->set, &di->info, &DEVPKEY_Device_Manufacturer,
                    di->manufacturer, sizeof di->manufacturer / sizeof di->manufacturer[0]);
    }
    if (!spdrp_str(di->set, &di->info, SPDRP_LOCATION_INFORMATION,
                   di->location, sizeof di->location / sizeof di->location[0])) {
        devprop_str(di->set, &di->info, &DEVPKEY_Device_LocationInfo,
                    di->location, sizeof di->location / sizeof di->location[0]);
    }

    di->present_known = devprop_bool(di->set, &di->info, &DEVPKEY_Device_IsPresent,
                                     &di->is_present);
    if (!di->present_known) {
        di->is_present = di->from_present;
    }

    di->problem_known = devprop_u32(di->set, &di->info, &DEVPKEY_Device_ProblemCode,
                                    &di->problem);
    di->config_known = spdrp_dword(di->set, &di->info, SPDRP_CONFIGFLAGS,
                                   &di->config_flags);

    di->driver_version[0] = '\0';
    if (devprop_str(di->set, &di->info, &DEVPKEY_Device_DriverVersion,
                    tmp, sizeof tmp / sizeof tmp[0])) {
        to_utf8(tmp, di->driver_version, sizeof di->driver_version);
    } else if (driver_reg_string(di->driver_key, L"DriverVersion",
                                 tmp, sizeof tmp / sizeof tmp[0])) {
        to_utf8(tmp, di->driver_version, sizeof di->driver_version);
    }

    di->driver_date[0] = '\0';
    if (devprop_filetime(di->set, &di->info, &DEVPKEY_Device_DriverDate, &ft)) {
        if (FileTimeToSystemTime(&ft, &st)) {
            fmt_date(&st, di->driver_date, sizeof di->driver_date);
        }
    } else if (driver_reg_string(di->driver_key, L"DriverDate",
                                 tmp, sizeof tmp / sizeof tmp[0])) {
        to_utf8(tmp, di->driver_date, sizeof di->driver_date);
    }

    di->inf_path[0] = L'\0';
    if (!devprop_str(di->set, &di->info, &DEVPKEY_Device_DriverInfPath,
                     di->inf_path, sizeof di->inf_path / sizeof di->inf_path[0])) {
        driver_reg_string(di->driver_key, L"InfPath",
                          di->inf_path, sizeof di->inf_path / sizeof di->inf_path[0]);
    }
    di->inf_section[0] = L'\0';
    if (!devprop_str(di->set, &di->info, &DEVPKEY_Device_DriverInfSection,
                     di->inf_section, sizeof di->inf_section / sizeof di->inf_section[0])) {
        driver_reg_string(di->driver_key, L"InfSection",
                          di->inf_section, sizeof di->inf_section / sizeof di->inf_section[0]);
    }
}

static BOOL device_matches(DevInfo *di)
{
    wchar_t *ids;
    BOOL found = FALSE;

    ids = spdrp_multi_alloc(di->set, &di->info, SPDRP_HARDWAREID, NULL);
    if (ids) {
        found = multi_sz_contains_ci(ids, DIAG_MATCH_ID);
        free(ids);
    }
    if (!found) {
        DEVPROPTYPE type = 0;
        DWORD bytes = 0;
        BYTE *blob = NULL;
        if (devprop_alloc(di->set, &di->info, &DEVPKEY_Device_HardwareIds,
                          &type, &blob, &bytes) &&
            type == DEVPROP_TYPE_STRING_LIST) {
            found = multi_sz_contains_ci((const wchar_t *)blob, DIAG_MATCH_ID);
        }
        free(blob);
    }
    if (!found && wide_contains_ci(di->instance, DIAG_MATCH_ID)) {
        found = TRUE;
    }
    return found;
}

/* ------------------------------------------------------------------------- */
/* Device printing                                                           */
/* ------------------------------------------------------------------------- */

static void print_net_device_line(DWORD number, const DevInfo *di)
{
    char desc[1024];
    char svc[256];
    char prob[32];

    to_utf8(di->desc, desc, sizeof desc);
    sanitize_one_line(desc);
    to_utf8(di->service, svc, sizeof svc);
    if (di->problem_known) {
        snprintf(prob, sizeof prob, "%lu", (unsigned long)di->problem);
    } else {
        copy_a(prob, sizeof prob, "n/a");
    }
    out_line("      #%2lu  problem=%-3s  service=%-12s  %s\n",
             (unsigned long)number, prob, svc[0] ? svc : "-",
             desc[0] ? desc : "<no description>");
}

static void print_id_list(DevInfo *di, DWORD prop, const char *label)
{
    wchar_t *ids = spdrp_multi_alloc(di->set, &di->info, prop, NULL);
    BOOL first = TRUE;
    const wchar_t *p;

    if (!ids) {
        field(label, "n/a");
        return;
    }
    for (p = ids; *p; p += wcslen(p) + 1) {
        char u[2048];
        to_utf8(p, u, sizeof u);
        if (first) {
            field(label, u);
            first = FALSE;
        } else {
            out_line("    %-18s  %s\n", "", u);
        }
    }
    free(ids);
    if (first) {
        field(label, "(empty)");
    }
}

static void print_matching_hwids(DevInfo *di)
{
    wchar_t *ids = spdrp_multi_alloc(di->set, &di->info, SPDRP_HARDWAREID, NULL);
    BOOL first = TRUE;
    const wchar_t *p;

    if (!ids) {
        field("Hardware ID", "n/a");
        return;
    }
    for (p = ids; *p; p += wcslen(p) + 1) {
        char u[2048];
        if (!wide_contains_ci(p, DIAG_MATCH_ID)) {
            continue;
        }
        to_utf8(p, u, sizeof u);
        if (first) {
            field("Hardware ID", u);
            first = FALSE;
        } else {
            out_line("    %-18s  %s\n", "", u);
        }
    }
    free(ids);
    if (first) {
        field("Hardware ID", "n/a");
    }
}

static void print_config_flags(DWORD flags)
{
    char b[160];
    snprintf(b, sizeof b, "0x%08lX%s%s",
             (unsigned long)flags,
             (flags & 0x00000001ul) ? " CONFIGFLAG_DISABLED" : "",
             (flags & 0x00000040ul) ? " CONFIGFLAG_FAILEDINSTALL" : "");
    field("Config flags", b);
}

static void print_hex_blob(const BYTE *data, DWORD bytes)
{
    char buf[3 * 64 + 16];
    size_t pos = 0;
    DWORD i;
    DWORD n = bytes < 64 ? bytes : 64;

    buf[0] = '\0';
    for (i = 0; i < n; ++i) {
        int w = snprintf(buf + pos, sizeof buf - pos, "%02X", (unsigned)data[i]);
        if (w <= 0) {
            break;
        }
        pos += (size_t)w;
    }
    if (bytes > n) {
        snprintf(buf + pos, sizeof buf - pos, "...");
    }
    out_fmt("%s (%lu bytes)\n", buf, (unsigned long)bytes);
}

static void print_prop_value(const char *keybuf, DEVPROPTYPE type,
                             const BYTE *data, DWORD bytes)
{
    const char *tn = devprop_type_name(type);
    char typebuf[48];

    if (tn) {
        copy_a(typebuf, sizeof typebuf, tn);
    } else {
        snprintf(typebuf, sizeof typebuf, "0x%08lX", (unsigned long)type);
    }
    out_fmt("      %-46.46s %-12.12s ", keybuf, typebuf);

    switch (type) {
    case DEVPROP_TYPE_STRING: {
        size_t nchars = bytes / sizeof(wchar_t);
        char *u;
        while (nchars > 0 && ((const wchar_t *)data)[nchars - 1] == L'\0') {
            --nchars;
        }
        u = wdup_utf8_n((const wchar_t *)data, nchars);
        out_fmt("\"%s\"\n", u ? u : "");
        free(u);
        break;
    }
    case DEVPROP_TYPE_STRING_LIST: {
        const wchar_t *list = (const wchar_t *)data;
        size_t total = bytes / sizeof(wchar_t);
        size_t pos = 0;
        BOOL first = TRUE;
        while (pos < total && list[pos]) {
            size_t start = pos;
            char *u;
            while (pos < total && list[pos]) {
                ++pos;
            }
            u = wdup_utf8_n(list + start, pos - start);
            if (first) {
                out_fmt("\"%s\"\n", u ? u : "");
                first = FALSE;
            } else {
                out_line("        \"%s\"", u ? u : "");
            }
            free(u);
            if (pos < total) {
                ++pos;
            }
        }
        if (first) {
            out_line("<empty>");
        }
        break;
    }
    case DEVPROP_TYPE_UINT32: {
        DWORD v = 0;
        if (bytes >= sizeof v) {
            memcpy(&v, data, sizeof v);
            out_fmt("%lu (0x%08lX)\n", (unsigned long)v, (unsigned long)v);
        } else {
            out_line("<short value>");
        }
        break;
    }
    case DEVPROP_TYPE_INT32: {
        INT32 v = 0;
        if (bytes >= sizeof v) {
            memcpy(&v, data, sizeof v);
            out_fmt("%ld\n", (long)v);
        } else {
            out_line("<short value>");
        }
        break;
    }
    case DEVPROP_TYPE_BOOLEAN:
        if (bytes >= 1) {
            out_fmt("%s (%u)\n", data[0] ? "TRUE" : "FALSE", (unsigned)data[0]);
        } else {
            out_line("<short value>");
        }
        break;
    case DEVPROP_TYPE_FILETIME: {
        FILETIME ft;
        SYSTEMTIME st;
        char b[64];
        if (bytes >= sizeof ft) {
            memcpy(&ft, data, sizeof ft);
            if (FileTimeToSystemTime(&ft, &st)) {
                fmt_systime(&st, b, sizeof b);
                out_fmt("%s UTC\n", b);
            } else {
                out_line("<invalid FILETIME>");
            }
        } else {
            out_line("<short value>");
        }
        break;
    }
    case DEVPROP_TYPE_GUID: {
        char g[64];
        if (bytes >= sizeof(GUID)) {
            format_guid((const GUID *)data, g, sizeof g);
            out_fmt("%s\n", g);
        } else {
            out_line("<short value>");
        }
        break;
    }
    case DEVPROP_TYPE_EMPTY:
    case DEVPROP_TYPE_NULL:
        out_line("<empty>");
        break;
    case DEVPROP_TYPE_BINARY:
    default:
        if (bytes == 0) {
            out_line("<empty>");
        } else {
            print_hex_blob(data, bytes);
        }
        break;
    }
}

static void print_one_property(DevInfo *di, const DEVPROPKEY *key)
{
    char keybuf[128];
    char rawkey[96];
    const char *known = known_prop_name(key);
    DEVPROPTYPE type = 0;
    DWORD need = 0;

    if (known) {
        copy_a(keybuf, sizeof keybuf, known);
    } else {
        format_devpropkey(key, rawkey, sizeof rawkey);
        copy_a(keybuf, sizeof keybuf, rawkey);
    }

    if (!SetupDiGetDevicePropertyW(di->set, &di->info, key, &type,
                                   NULL, 0, &need, 0)) {
        DWORD e = GetLastError();
        if (e == ERROR_NOT_FOUND) {
            out_line("      %-46.46s (not set)", keybuf);
            return;
        }
        if (e != ERROR_INSUFFICIENT_BUFFER) {
            out_line("      %-46.46s <error %lu>", keybuf, (unsigned long)e);
            return;
        }
    }
    if (need == 0) {
        out_line("      %-46.46s %-12.12s <empty>", keybuf,
                 devprop_type_name(type) ? devprop_type_name(type) : "?");
        return;
    }
    {
        BYTE *data = (BYTE *)xmalloc(need);
        if (!SetupDiGetDevicePropertyW(di->set, &di->info, key, &type,
                                       data, need, &need, 0)) {
            out_line("      %-46.46s <read error %lu>", keybuf,
                     (unsigned long)GetLastError());
            free(data);
            return;
        }
        print_prop_value(keybuf, type, data, need);
        free(data);
    }
}

static void dump_all_properties(DevInfo *di)
{
    DWORD key_count = 0;
    DWORD i;
    DEVPROPKEY *keys;
    char inst[1024];

    to_utf8(di->instance, inst, sizeof inst);
    out_line("\n    [all properties] %s\n", inst);

    if (!SetupDiGetDevicePropertyKeys(di->set, &di->info, NULL, 0, &key_count, 0)) {
        DWORD e = GetLastError();
        if (e != ERROR_INSUFFICIENT_BUFFER) {
            print_winerr("SetupDiGetDevicePropertyKeys", e);
            return;
        }
    }
    if (key_count == 0) {
        out_line("      (no properties reported)\n");
        return;
    }
    keys = (DEVPROPKEY *)xcalloc(key_count, sizeof *keys);
    if (!SetupDiGetDevicePropertyKeys(di->set, &di->info, keys, key_count,
                                      &key_count, 0)) {
        print_winerr("SetupDiGetDevicePropertyKeys", GetLastError());
        free(keys);
        return;
    }
    for (i = 0; i < key_count; ++i) {
        print_one_property(di, &keys[i]);
    }
    free(keys);
}

static void dump_driver_registry(const wchar_t *driver_key)
{
    wchar_t path[STR_SZ + 96];
    wchar_t full[STR_SZ + 128];
    HKEY h = NULL;
    LONG rc;
    DWORD index = 0;
    char upath[2048];

    if (!driver_key || !*driver_key) {
        return;
    }
    if (!build_driver_key_path(driver_key, path, sizeof path / sizeof path[0])) {
        out_line("\n    [driver registry key] path too long\n");
        return;
    }
    if (FAILED(StringCchCopyW(full, sizeof full / sizeof full[0], L"HKLM\\")) ||
        FAILED(StringCchCatW(full, sizeof full / sizeof full[0], path))) {
        return;
    }
    to_utf8(full, upath, sizeof upath);
    out_line("\n    [driver registry key] %s\n", upath);

    rc = RegOpenKeyExW(HKEY_LOCAL_MACHINE, path, 0, KEY_READ, &h);
    if (rc != ERROR_SUCCESS) {
        out_line("      cannot open key (win32 error %ld)\n", (long)rc);
        return;
    }

    for (;;) {
        wchar_t name[STR_SZ];
        wchar_t wdata[2048];
        DWORD name_cch = STR_SZ;
        DWORD type = 0;
        DWORD bytes = sizeof wdata;
        char uname[STR_SZ * 3];

        rc = RegEnumValueW(h, index, name, &name_cch, NULL, &type,
                           (LPBYTE)wdata, &bytes);
        ++index;
        if (rc == ERROR_NO_MORE_ITEMS) {
            break;
        }
        if (rc != ERROR_SUCCESS) {
            out_line("      <enumeration error %ld>\n", (long)rc);
            break;
        }
        wdata[(sizeof wdata / sizeof wdata[0]) - 1] = L'\0';
        to_utf8(name, uname, sizeof uname);
        out_fmt("      %-20.20s ", uname[0] ? uname : "(Default)");

        switch (type) {
        case REG_SZ:
        case REG_EXPAND_SZ: {
            size_t nchars = bytes / sizeof(wchar_t);
            char *u;
            while (nchars > 0 && wdata[nchars - 1] == L'\0') {
                --nchars;
            }
            u = wdup_utf8_n(wdata, nchars);
            out_fmt("\"%s\"\n", u ? u : "");
            free(u);
            break;
        }
        case REG_DWORD: {
            DWORD v = 0;
            if (bytes >= sizeof v) {
                memcpy(&v, wdata, sizeof v);
                out_fmt("0x%08lX (%lu)\n", (unsigned long)v, (unsigned long)v);
            } else {
                out_fmt("<short DWORD>\n");
            }
            break;
        }
        case REG_MULTI_SZ: {
            size_t total = bytes / sizeof(wchar_t);
            size_t pos = 0;
            BOOL first = TRUE;
            while (pos < total && wdata[pos]) {
                size_t start = pos;
                char *u;
                while (pos < total && wdata[pos]) {
                    ++pos;
                }
                u = wdup_utf8_n(wdata + start, pos - start);
                if (first) {
                    out_fmt("\"%s\"\n", u ? u : "");
                    first = FALSE;
                } else {
                    out_line("                         \"%s\"", u ? u : "");
                }
                free(u);
                if (pos < total) {
                    ++pos;
                }
            }
            if (first) {
                out_fmt("<empty>\n");
            }
            break;
        }
        case REG_BINARY:
            print_hex_blob((const BYTE *)wdata, bytes);
            break;
        default:
            out_fmt("<type %lu, %lu bytes>\n", (unsigned long)type,
                    (unsigned long)bytes);
            break;
        }
    }
    RegCloseKey(h);
}

static void print_device_block(DevInfo *di, const char *tag, BOOL full)
{
    char desc[2048];
    char inst[1024];
    const char *hint;

    to_utf8(di->desc, desc, sizeof desc);
    sanitize_one_line(desc);
    to_utf8(di->instance, inst, sizeof inst);

    out_line("\n  [%s] %s\n", tag, desc[0] ? desc : "<no description>");
    field("Description", desc[0] ? desc : "n/a");
    field("Instance ID", inst);

    if (full) {
        print_id_list(di, SPDRP_HARDWAREID, "Hardware IDs");
        print_id_list(di, SPDRP_COMPATIBLEIDS, "Compatible IDs");
    } else {
        print_matching_hwids(di);
    }

    if (di->present_known) {
        field("Present", di->is_present ? "yes" : "no");
    } else {
        field("Present", di->from_present ? "yes (from DIGCF_PRESENT)" : "unknown");
    }

    if (di->problem_known) {
        char b[160];
        const char *name = problem_name(di->problem);
        if (name) {
            snprintf(b, sizeof b, "%lu (%s)", (unsigned long)di->problem, name);
        } else {
            snprintf(b, sizeof b, "%lu", (unsigned long)di->problem);
        }
        field("Problem code", b);
        hint = problem_hint(di->problem);
        if (hint) {
            field("Problem", hint);
        }
    } else {
        field("Problem code", "n/a (property not available)");
    }

    if (di->config_known) {
        print_config_flags(di->config_flags);
    }

    field("Driver version", di->driver_version);
    field("Driver date", di->driver_date);
    field_w(4, "Service", di->service);
    field_w(4, "Driver key", di->driver_key);
    field_w(4, "INF", di->inf_path);
    field_w(4, "INF section", di->inf_section);
    field_w(4, "Manufacturer", di->manufacturer);
    field_w(4, "Location", di->location);

    if (full) {
        dump_all_properties(di);
        dump_driver_registry(di->driver_key);
    }
}

/* ------------------------------------------------------------------------- */
/* Device enumeration                                                        */
/* ------------------------------------------------------------------------- */

static void enumerate_devices(HDEVINFO set, BOOL from_present, BOOL list_devices,
                              MatchList *ml)
{
    DWORD index;

    for (index = 0;; ++index) {
        SP_DEVINFO_DATA info;
        DevInfo di;

        ZeroMemory(&info, sizeof info);
        info.cbSize = sizeof info;
        if (!SetupDiEnumDeviceInfo(set, index, &info)) {
            DWORD e = GetLastError();
            if (e != ERROR_NO_MORE_ITEMS) {
                print_winerr("SetupDiEnumDeviceInfo", e);
            }
            break;
        }

        ZeroMemory(&di, sizeof di);
        di.set = set;
        di.info = info;
        di.from_present = from_present;
        devinfo_load(&di);
        ++ml->scanned;

        if (list_devices) {
            print_net_device_line(index + 1, &di);
        }
        if (device_matches(&di)) {
            if (ml->count < MAX_MATCHES) {
                ml->items[ml->count] = di;
            }
            ++ml->count;
        }
    }
}

static void scan_present(void)
{
    HDEVINFO set;
    MatchList *ml;
    int shown;
    int i;

    section("[1] Adapter discovery: present network devices "
            "(SetupAPI, GUID_DEVCLASS_NET, DIGCF_PRESENT)");

    ml = (MatchList *)xcalloc(1, sizeof *ml);
    set = SetupDiGetClassDevsW(&GUID_DEVCLASS_NET, NULL, NULL, DIGCF_PRESENT);
    if (set == INVALID_HANDLE_VALUE) {
        print_winerr("SetupDiGetClassDevsW(GUID_DEVCLASS_NET, DIGCF_PRESENT)",
                     GetLastError());
        add_issue("SetupAPI could not enumerate the network device class");
        g_rep.enum_failed = TRUE;
        free(ml);
        return;
    }

    if (g_verbose) {
        out_line("    (verbose) present network devices:\n");
    }
    enumerate_devices(set, TRUE, g_verbose, ml);

    out_line("\n    Network devices scanned      : %lu\n", (unsigned long)ml->scanned);
    out_line("    Matching VEN_8086&DEV_4220   : %d\n", ml->count);
    if (ml->count > MAX_MATCHES) {
        out_line("    (only the first %d matches are detailed)\n", MAX_MATCHES);
    }

    g_rep.present_matches = ml->count;
    g_rep.total_matches = ml->count;

    shown = ml->count < MAX_MATCHES ? ml->count : MAX_MATCHES;
    for (i = 0; i < shown; ++i) {
        char tag[32];
        snprintf(tag, sizeof tag, "1.%d", i + 1);
        print_device_block(&ml->items[i], tag, g_verbose);

        if (ml->items[i].problem_known) {
            if (ml->items[i].problem != 0) {
                const char *name = problem_name(ml->items[i].problem);
                add_issue("adapter has problem code %lu (%s)",
                          (unsigned long)ml->items[i].problem,
                          name ? name : "unknown");
            }
        } else {
            add_warning("problem code of the adapter could not be read");
        }
        if (!ml->items[i].is_present) {
            add_issue("adapter device node reported as not present");
        }
    }

    if (ml->count == 0) {
        out_line("\n    No present device with hardware ID %s was found\n"
                 "    in the network class.\n", DIAG_MATCH_ID_A);
    }

    SetupDiDestroyDeviceInfoList(set);
    free(ml);
}

static void scan_all_nodes(void)
{
    HDEVINFO set;
    MatchList *ml;
    int shown;
    int i;

    section("[2] Adapter not present: search among all device nodes "
            "(SetupAPI, DIGCF_ALLCLASSES, no DIGCF_PRESENT)");

    ml = (MatchList *)xcalloc(1, sizeof *ml);
    set = SetupDiGetClassDevsW(NULL, NULL, NULL, DIGCF_ALLCLASSES);
    if (set == INVALID_HANDLE_VALUE) {
        print_winerr("SetupDiGetClassDevsW(DIGCF_ALLCLASSES)", GetLastError());
        add_issue("SetupAPI could not enumerate all device nodes");
        g_rep.enum_failed = TRUE;
        free(ml);
        return;
    }

    enumerate_devices(set, FALSE, FALSE, ml);

    out_line("\n    Device nodes scanned (all classes): %lu\n",
             (unsigned long)ml->scanned);
    out_line("    Matching VEN_8086&DEV_4220        : %d\n", ml->count);
    if (ml->count > MAX_MATCHES) {
        out_line("    (only the first %d matches are detailed)\n", MAX_MATCHES);
    }

    g_rep.total_matches = ml->count;

    shown = ml->count < MAX_MATCHES ? ml->count : MAX_MATCHES;
    for (i = 0; i < shown; ++i) {
        char tag[32];
        snprintf(tag, sizeof tag, "2.%d", i + 1);
        print_device_block(&ml->items[i], tag, g_verbose);

        if (ml->items[i].is_present) {
            add_issue("adapter node is present but was not found in the network class");
        } else if (ml->items[i].problem_known && ml->items[i].problem != 0) {
            const char *name = problem_name(ml->items[i].problem);
            add_issue("adapter node exists but is not present (problem code %lu, %s)",
                      (unsigned long)ml->items[i].problem,
                      name ? name : "unknown");
        } else {
            add_issue("adapter node exists but is not present "
                      "(disabled, removed, or driver not installed)");
        }
    }

    if (ml->count == 0) {
        out_line("\n    No device node with hardware ID %s exists in this\n"
                 "    Windows installation. Possible reasons: the card is not in\n"
                 "    this machine, the slot/BIOS disabled it, or Windows has\n"
                 "    never seen it.\n", DIAG_MATCH_ID_A);
    } else {
        out_line("\n    CONCLUSION: a 2200BG device node exists in the registry,\n"
                 "    but the adapter is NOT present/active. Typical causes:\n"
                 "      - the device is disabled in Device Manager (Code 22);\n"
                 "      - the card was removed or the slot is empty (phantom node);\n"
                 "      - no driver is installed for the device (Code 28).\n"
                 "    Open Device Manager -> View -> Show hidden devices and look\n"
                 "    for \"Intel(R) PRO/Wireless 2200BG\" under Network adapters.\n");
    }

    SetupDiDestroyDeviceInfoList(set);
    free(ml);
}

static void print_nonpresent_skipped(void)
{
    section("[2] Non-present adapter search (skipped)");
    out_line("    Skipped: a present VEN_8086&DEV_4220 adapter was already\n"
             "    found in section [1].\n");
    g_rep.total_matches = g_rep.present_matches;
}

/* ------------------------------------------------------------------------- */
/* Service state                                                             */
/* ------------------------------------------------------------------------- */

static const char *svc_state_name(DWORD state)
{
    switch (state) {
    case SERVICE_STOPPED:          return "STOPPED";
    case SERVICE_START_PENDING:    return "START_PENDING";
    case SERVICE_STOP_PENDING:     return "STOP_PENDING";
    case SERVICE_RUNNING:          return "RUNNING";
    case SERVICE_CONTINUE_PENDING: return "CONTINUE_PENDING";
    case SERVICE_PAUSE_PENDING:    return "PAUSE_PENDING";
    case SERVICE_PAUSED:           return "PAUSED";
    default:                       return "UNKNOWN";
    }
}

static const char *svc_start_name(DWORD start)
{
    switch (start) {
    case SERVICE_BOOT_START:   return "BOOT_START";
    case SERVICE_SYSTEM_START: return "SYSTEM_START";
    case SERVICE_AUTO_START:   return "AUTO_START";
    case SERVICE_DEMAND_START: return "DEMAND_START";
    case SERVICE_DISABLED:     return "DISABLED";
    default:                   return "UNKNOWN";
    }
}

static const char *svc_error_name(DWORD err)
{
    switch (err) {
    case SERVICE_ERROR_IGNORE:   return "IGNORE";
    case SERVICE_ERROR_NORMAL:   return "NORMAL";
    case SERVICE_ERROR_SEVERE:   return "SEVERE";
    case SERVICE_ERROR_CRITICAL: return "CRITICAL";
    default:                     return "UNKNOWN";
    }
}

static const char *svc_type_name(DWORD type)
{
    switch (type & 0xFFul) {
    case SERVICE_KERNEL_DRIVER:       return "SERVICE_KERNEL_DRIVER";
    case SERVICE_FILE_SYSTEM_DRIVER:  return "SERVICE_FILE_SYSTEM_DRIVER";
    case SERVICE_ADAPTER:             return "SERVICE_ADAPTER";
    case SERVICE_RECOGNIZER_DRIVER:   return "SERVICE_RECOGNIZER_DRIVER";
    case SERVICE_WIN32_OWN_PROCESS:   return "SERVICE_WIN32_OWN_PROCESS";
    case SERVICE_WIN32_SHARE_PROCESS: return "SERVICE_WIN32_SHARE_PROCESS";
    default:                          return "SERVICE_TYPE_UNKNOWN";
    }
}

static QUERY_SERVICE_CONFIGW *query_service_config(SC_HANDLE svc)
{
    DWORD bytes = 0;
    int tries;

    for (tries = 0; tries < 3; ++tries) {
        QUERY_SERVICE_CONFIGW *cfg;
        if (!QueryServiceConfigW(svc, NULL, 0, &bytes)) {
            DWORD e = GetLastError();
            if (e != ERROR_INSUFFICIENT_BUFFER || bytes == 0) {
                return NULL;
            }
        }
        cfg = (QUERY_SERVICE_CONFIGW *)xmalloc(bytes);
        if (QueryServiceConfigW(svc, cfg, bytes, &bytes)) {
            return cfg;
        }
        free(cfg);
        if (GetLastError() != ERROR_INSUFFICIENT_BUFFER) {
            return NULL;
        }
    }
    return NULL;
}

static wchar_t *query_service_description(SC_HANDLE svc)
{
    DWORD bytes = 0;
    SERVICE_DESCRIPTIONW *sd;
    wchar_t *copy = NULL;

    if (!QueryServiceConfig2W(svc, SERVICE_CONFIG_DESCRIPTION, NULL, 0, &bytes)) {
        DWORD e = GetLastError();
        if (e != ERROR_INSUFFICIENT_BUFFER || bytes == 0) {
            return NULL;
        }
    }
    sd = (SERVICE_DESCRIPTIONW *)xmalloc(bytes);
    if (!QueryServiceConfig2W(svc, SERVICE_CONFIG_DESCRIPTION, (LPBYTE)sd,
                              bytes, &bytes)) {
        free(sd);
        return NULL;
    }
    if (sd->lpDescription && sd->lpDescription[0]) {
        size_t n = wcslen(sd->lpDescription);
        copy = (wchar_t *)xmalloc((n + 1) * sizeof(wchar_t));
        wmemcpy(copy, sd->lpDescription, n + 1);
    }
    free(sd);
    return copy;
}

static void print_dependencies(const wchar_t *deps)
{
    const wchar_t *p;
    BOOL first = TRUE;

    if (!deps || !*deps) {
        field("Dependencies", "(none)");
        return;
    }
    for (p = deps; *p; p += wcslen(p) + 1) {
        char u[512];
        to_utf8(p, u, sizeof u);
        if (first) {
            field("Dependencies", u);
            first = FALSE;
        } else {
            out_line("    %-18s  %s\n", "", u);
        }
    }
    if (first) {
        field("Dependencies", "(none)");
    }
}

static void check_service(void)
{
    SC_HANDLE scm;
    SC_HANDLE svc;
    SERVICE_STATUS_PROCESS ssp;
    QUERY_SERVICE_CONFIGW *cfg;
    wchar_t *desc;
    DWORD bytes = 0;
    char buf[256];

    section("[3] Driver service \"" DIAG_SERVICE_A "\"");

    g_rep.service_installed = FALSE;
    g_rep.service_state_known = FALSE;
    g_rep.service_running = FALSE;
    g_svc_start_known = FALSE;
    g_svc_image_path[0] = L'\0';
    copy_a(g_rep.service_text, sizeof g_rep.service_text, "n/a");

    scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
    if (!scm) {
        DWORD e = GetLastError();
        print_winerr("OpenSCManagerW", e);
        field("Service", "unknown (cannot open Service Control Manager)");
        add_warning("cannot open Service Control Manager (win32 error %lu)",
                    (unsigned long)e);
        return;
    }

    svc = OpenServiceW(scm, DIAG_SERVICE, SERVICE_QUERY_STATUS | SERVICE_QUERY_CONFIG);
    if (!svc) {
        DWORD e = GetLastError();
        if (e == ERROR_SERVICE_DOES_NOT_EXIST) {
            field("Service", "NOT INSTALLED");
            copy_a(g_rep.service_text, sizeof g_rep.service_text, "NOT INSTALLED");
            add_issue("service " DIAG_SERVICE_A " is not installed");
        } else {
            print_winerr("OpenServiceW(" DIAG_SERVICE_A ")", e);
            field("Service", "cannot open");
            add_warning("cannot open service " DIAG_SERVICE_A
                        " (win32 error %lu)", (unsigned long)e);
        }
        CloseServiceHandle(scm);
        return;
    }

    g_rep.service_installed = TRUE;
    field("Service", "installed");

    ZeroMemory(&ssp, sizeof ssp);
    if (QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO, (LPBYTE)&ssp,
                             sizeof ssp, &bytes)) {
        g_rep.service_state_known = TRUE;
        g_rep.service_state = ssp.dwCurrentState;
        g_rep.service_running = (ssp.dwCurrentState == SERVICE_RUNNING);

        snprintf(buf, sizeof buf, "%s (%lu)",
                 svc_state_name(ssp.dwCurrentState),
                 (unsigned long)ssp.dwCurrentState);
        field("State", buf);
        snprintf(buf, sizeof buf, "0x%08lX", (unsigned long)ssp.dwWin32ExitCode);
        field("Win32 exit code", buf);
        if (ssp.dwWin32ExitCode == ERROR_SERVICE_SPECIFIC_ERROR) {
            field_u32(4, "Service exit code", ssp.dwServiceSpecificExitCode);
        }
        field_u32(4, "PID", ssp.dwProcessId);

        if (!g_rep.service_running) {
            add_issue("service " DIAG_SERVICE_A " is not running (state %s)",
                      svc_state_name(ssp.dwCurrentState));
        }
    } else {
        DWORD e = GetLastError();
        print_winerr("QueryServiceStatusEx", e);
        field("State", "unknown");
        if (e == ERROR_ACCESS_DENIED) {
            add_warning("cannot query service status (access denied); "
                        "run as Administrator for full details");
        } else {
            add_warning("cannot query service status (win32 error %lu)",
                        (unsigned long)e);
        }
    }

    cfg = query_service_config(svc);
    if (cfg) {
        field_w(4, "Display name", cfg->lpDisplayName);
        snprintf(buf, sizeof buf, "%s (0x%08lX)",
                 svc_type_name(cfg->dwServiceType),
                 (unsigned long)cfg->dwServiceType);
        field("Type", buf);

        g_svc_start_known = TRUE;
        g_svc_start_type = cfg->dwStartType;
        snprintf(buf, sizeof buf, "%s (%lu)",
                 svc_start_name(cfg->dwStartType),
                 (unsigned long)cfg->dwStartType);
        field("Start type", buf);
        if (cfg->dwStartType == SERVICE_DISABLED) {
            add_issue("service " DIAG_SERVICE_A " start type is DISABLED");
        }

        snprintf(buf, sizeof buf, "%s (%lu)",
                 svc_error_name(cfg->dwErrorControl),
                 (unsigned long)cfg->dwErrorControl);
        field("Error control", buf);

        field_w(4, "Binary path", cfg->lpBinaryPathName);
        if (cfg->lpBinaryPathName && cfg->lpBinaryPathName[0]) {
            copy_w(g_svc_image_path,
                   sizeof g_svc_image_path / sizeof g_svc_image_path[0],
                   cfg->lpBinaryPathName);
        }

        if (g_verbose) {
            field_u32(4, "Tag ID", cfg->dwTagId);
            field_w(4, "Load order group", cfg->lpLoadOrderGroup);
            field_w(4, "Start name", cfg->lpServiceStartName);
            print_dependencies(cfg->lpDependencies);
        }
        free(cfg);
    } else {
        DWORD e = GetLastError();
        print_winerr("QueryServiceConfigW", e);
        add_warning("cannot read service configuration (win32 error %lu)",
                    (unsigned long)e);
    }

    desc = query_service_description(svc);
    if (desc) {
        field_w(4, "Description", desc);
        free(desc);
    }

    if (g_rep.service_state_known) {
        if (g_svc_start_known) {
            snprintf(g_rep.service_text, sizeof g_rep.service_text,
                     "installed, %s, %s start",
                     svc_state_name(g_rep.service_state),
                     svc_start_name(g_svc_start_type));
        } else {
            snprintf(g_rep.service_text, sizeof g_rep.service_text,
                     "installed, %s", svc_state_name(g_rep.service_state));
        }
    } else {
        copy_a(g_rep.service_text, sizeof g_rep.service_text,
               "installed, state unknown");
    }

    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
}

/*
 * The kernel driver writes these values into its service key in DriverEntry.
 * They prove that Windows loaded the .sys and called DriverEntry even when
 * DebugView cannot run on Windows 7 (the current DebugView 5.x needs
 * Windows 8+ API-set DLLs; DebugView 4.81 still works).
 */
static void print_driver_entry_marker(void)
{
    const wchar_t *path = L"SYSTEM\\CurrentControlSet\\Services\\iwi2200";
    DWORD value = 0;
    DWORD size = sizeof(value);
    DWORD type = 0;
    LONG rc;

    section("[3a] Driver entry marker");

    rc = RegGetValueW(HKEY_LOCAL_MACHINE, path, L"Iwi2200DriverEntryRan",
                      RRF_RT_REG_DWORD, &type, &value, &size);
    if (rc != ERROR_SUCCESS) {
        field("DriverEntry ran", "not recorded (the driver has not loaded)");
        return;
    }
    field("DriverEntry ran", value ? "yes" : "no");

    size = sizeof(value);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, path, L"Iwi2200InterfaceVersion",
                     RRF_RT_REG_DWORD, &type, &value, &size) == ERROR_SUCCESS) {
        char buffer[64];
        snprintf(buffer, sizeof buffer, "0x%08lx", (unsigned long)value);
        field("Interface version", buffer);
    }
    size = sizeof(value);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, path, L"Iwi2200NdisRegistered",
                     RRF_RT_REG_DWORD, &type, &value, &size) == ERROR_SUCCESS) {
        field("NDIS registered", value ? "yes" : "no");
    }
    size = sizeof(value);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, path, L"Iwi2200NdisRegisterStatus",
                     RRF_RT_REG_DWORD, &type, &value, &size) == ERROR_SUCCESS) {
        char buffer[64];
        snprintf(buffer, sizeof buffer, "0x%08lx", (unsigned long)value);
        field("NDIS register status", buffer);
    }
    {
        wchar_t stage[128];
        DWORD stage_size = sizeof(stage);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, path, L"Iwi2200BuildStage",
                         RRF_RT_REG_SZ, &type, stage, &stage_size) ==
            ERROR_SUCCESS) {
            char utf8[512];
            to_utf8(stage, utf8, sizeof utf8);
            field("Build stage", utf8);
        }
    }
}

/*
 * Stage 1 leaves its read-only BAR0/EEPROM probe result in the service key.
 * A missing value means either an old Stage 0 driver or that
 * MiniportInitializeEx was never reached (for example on a root-enumerated
 * test device, which fails with CM_PROB_FAILED_ADD before start).
 */
static void print_stage1_marker(void)
{
    const wchar_t *path = L"SYSTEM\\CurrentControlSet\\Services\\iwi2200";
    DWORD value = 0;
    DWORD size = sizeof(value);
    DWORD type = 0;
    wchar_t text[128];
    DWORD text_size = sizeof(text);
    LONG rc;

    section("[3b] Stage 1 hardware probe");

    rc = RegGetValueW(HKEY_LOCAL_MACHINE, path, L"Iwi2200Stage1Result",
                      RRF_RT_REG_SZ, &type, text, &text_size);
    if (rc != ERROR_SUCCESS) {
        field("Stage 1 result", "not recorded (Stage 0 driver or init not reached)");
        return;
    }
    {
        char utf8[256];
        to_utf8(text, utf8, sizeof utf8);
        field("Stage 1 result", utf8);
    }

    text_size = sizeof(text);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, path, L"Iwi2200Mac",
                     RRF_RT_REG_SZ, &type, text, &text_size) == ERROR_SUCCESS) {
        char utf8[128];
        to_utf8(text, utf8, sizeof utf8);
        field("EEPROM MAC", utf8);
    }

    size = sizeof(value);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, path, L"Iwi2200Bar0Length",
                     RRF_RT_REG_DWORD, &type, &value, &size) == ERROR_SUCCESS) {
        char buffer[64];
        snprintf(buffer, sizeof buffer, "0x%08lx (%lu bytes)",
                 (unsigned long)value, (unsigned long)value);
        field("BAR0 length", buffer);
    }
}

/* ------------------------------------------------------------------------- */
/* Driver file                                                               */
/* ------------------------------------------------------------------------- */

static void print_file_info(int indent, const char *label,
                            const wchar_t *display_path,
                            const wchar_t *actual_path,
                            const FileInfo *fi)
{
    char p[PATH_SZ * 3];
    char b[256];

    to_utf8(display_path, p, sizeof p);
    field_at(indent, label, p);

    if (actual_path && !wide_equals_ci_ascii(display_path, actual_path)) {
        to_utf8(actual_path, p, sizeof p);
        field_at(indent + 2, "Resolved (Sysnative)", p);
    }

    if (!fi->exists) {
        const char *t = winerr_text(fi->error);
        if (t) {
            snprintf(b, sizeof b, "no (win32 error %lu: %s)",
                     (unsigned long)fi->error, t);
        } else {
            snprintf(b, sizeof b, "no (win32 error %lu)",
                     (unsigned long)fi->error);
        }
        field_at(indent + 2, "Exists", b);
        return;
    }

    field_at(indent + 2, "Exists", "yes");

    {
        char sz[32];
        fmt_u64(fi->size, sz, sizeof sz);
        snprintf(b, sizeof b, "%s bytes", sz);
        field_at(indent + 2, "Size", b);
    }

    if (filetime_is_set(&fi->mtime)) {
        FILETIME local_ft;
        SYSTEMTIME st;
        char loc[64] = "n/a";
        char utc[64] = "n/a";
        if (FileTimeToLocalFileTime(&fi->mtime, &local_ft) &&
            FileTimeToSystemTime(&local_ft, &st)) {
            fmt_systime(&st, loc, sizeof loc);
        }
        if (FileTimeToSystemTime(&fi->mtime, &st)) {
            fmt_systime(&st, utc, sizeof utc);
        }
        snprintf(b, sizeof b, "%s (local) / %s UTC", loc, utc);
        field_at(indent + 2, "Last write", b);
    } else {
        field_at(indent + 2, "Last write", "n/a");
    }

    field_at(indent + 2, "File version",
             fi->file_version[0] ? fi->file_version : "n/a (no version resource)");
    if (fi->file_date[0]) {
        field_at(indent + 2, "File date", fi->file_date);
    }
    if (fi->company[0]) {
        field_w(indent + 2, "Company", fi->company);
    }
    if (fi->file_description[0]) {
        field_w(indent + 2, "File description", fi->file_description);
    }
}

static void check_driver_file(void)
{
    wchar_t windir[PATH_SZ];
    wchar_t canonical[PATH_SZ];
    wchar_t canonical_actual[PATH_SZ];
    FileInfo fi;
    FileInfo fi2;

    section("[4] Driver file");

    ZeroMemory(&fi, sizeof fi);
    ZeroMemory(&fi2, sizeof fi2);
    fi.error = ERROR_FILE_NOT_FOUND;
    fi2.error = ERROR_FILE_NOT_FOUND;

    if (!get_windows_dir(windir, sizeof windir / sizeof windir[0])) {
        print_winerr("GetWindowsDirectoryW", GetLastError());
        field("Canonical path", "n/a");
        copy_a(g_rep.file_text, sizeof g_rep.file_text, "unknown");
        add_issue("could not determine %%SystemRoot%%");
        return;
    }
    if (!join_root(windir, L"System32\\drivers\\" DIAG_DRIVER_FILE, canonical,
                   sizeof canonical / sizeof canonical[0])) {
        field("Canonical path", "n/a (path too long)");
        copy_a(g_rep.file_text, sizeof g_rep.file_text, "unknown");
        add_issue("canonical driver path is too long");
        return;
    }

    fileinfo_query_resilient(canonical, &fi, canonical_actual,
                              sizeof canonical_actual / sizeof canonical_actual[0]);
    print_file_info(4, "Canonical path", canonical, canonical_actual, &fi);
    g_rep.driver_file_ok = fi.exists;

    if (g_svc_image_path[0]) {
        wchar_t resolved[PATH_SZ];
        field_w(4, "Service image", g_svc_image_path);
        if (resolve_image_path(g_svc_image_path, resolved,
                               sizeof resolved / sizeof resolved[0])) {
            if (wide_equals_ci_ascii(resolved, canonical)) {
                field("Resolved path", "same as canonical path");
            } else {
                wchar_t resolved_actual[PATH_SZ];
                fileinfo_query_resilient(resolved, &fi2, resolved_actual,
                                          sizeof resolved_actual / sizeof resolved_actual[0]);
                print_file_info(4, "Service image path", resolved,
                                resolved_actual, &fi2);
                if (fi2.exists) {
                    g_rep.driver_file_ok = TRUE;
                }
            }
        } else {
            field("Resolved path", "n/a (could not resolve image path)");
        }
    } else {
        field("Service image", "n/a (service not installed)");
    }

    if (g_rep.driver_file_ok) {
        char sz[32];
        fmt_u64(fi.exists ? fi.size : fi2.size, sz, sizeof sz);
        snprintf(g_rep.file_text, sizeof g_rep.file_text,
                 "present (%s bytes)", sz);
    } else {
        copy_a(g_rep.file_text, sizeof g_rep.file_text, "MISSING");
        add_issue("driver file iwi2200.sys is missing (checked "
                  "%%SystemRoot%%\\System32\\drivers and the service image path)");
    }
}

/* ------------------------------------------------------------------------- */
/* NDIS version                                                              */
/* ------------------------------------------------------------------------- */

static void print_ndis_file_info(void)
{
    wchar_t windir[PATH_SZ];
    wchar_t path[PATH_SZ];
    wchar_t actual[PATH_SZ];
    FileInfo fi;

    if (!get_windows_dir(windir, sizeof windir / sizeof windir[0]) ||
        !join_root(windir, L"System32\\drivers\\ndis.sys", path,
                   sizeof path / sizeof path[0])) {
        field("ndis.sys version", "n/a");
        return;
    }
    fileinfo_query_resilient(path, &fi, actual, sizeof actual / sizeof actual[0]);
    if (fi.exists && fi.file_version[0]) {
        field("ndis.sys version", fi.file_version);
    } else {
        field("ndis.sys version", "n/a");
    }
}

static void check_ndis(void)
{
    HKEY h = NULL;
    LONG rc;
    DWORD type = 0;
    BYTE data[512];
    DWORD bytes = sizeof data;
    char buf[256];

    section("[5] NDIS version (registry)");
    field("Key", "HKLM\\SYSTEM\\CurrentControlSet\\Services\\NDIS\\Parameters");
    field("Value", "NdisVersion");
    copy_a(g_rep.ndis_text, sizeof g_rep.ndis_text, "n/a");

    rc = RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                       L"SYSTEM\\CurrentControlSet\\Services\\NDIS\\Parameters",
                       0, KEY_READ, &h);
    if (rc != ERROR_SUCCESS) {
        const char *t = winerr_text((DWORD)rc);
        if (t) {
            snprintf(buf, sizeof buf, "n/a (cannot open key: win32 error %ld: %s)",
                     (long)rc, t);
        } else {
            snprintf(buf, sizeof buf, "n/a (cannot open key: win32 error %ld)",
                     (long)rc);
        }
        field("NDIS version", buf);
        add_warning("cannot read the NDIS Parameters key (win32 error %ld)",
                    (long)rc);
        print_ndis_file_info();
        return;
    }

    rc = RegQueryValueExW(h, L"NdisVersion", NULL, &type, data, &bytes);
    if (rc != ERROR_SUCCESS) {
        if (rc == ERROR_FILE_NOT_FOUND) {
            field("NDIS version", "n/a (NdisVersion value not present)");
        } else {
            const char *t = winerr_text((DWORD)rc);
            if (t) {
                snprintf(buf, sizeof buf, "n/a (win32 error %ld: %s)",
                         (long)rc, t);
            } else {
                snprintf(buf, sizeof buf, "n/a (win32 error %ld)", (long)rc);
            }
            field("NDIS version", buf);
        }
        add_warning("NdisVersion value is not available");
        RegCloseKey(h);
        print_ndis_file_info();
        return;
    }

    if (type == REG_DWORD && bytes >= sizeof(DWORD)) {
        DWORD v = 0;
        DWORD major;
        DWORD minor;
        char ver[64];

        memcpy(&v, data, sizeof v);
        major = (v >> 16) & 0xFFFFu;
        minor = v & 0xFFFFu;
        snprintf(buf, sizeof buf, "0x%08lX", (unsigned long)v);
        field("Raw value", buf);
        snprintf(ver, sizeof ver, "%lu.%lu",
                 (unsigned long)major, (unsigned long)minor);
        field("NDIS version", ver);
        snprintf(g_rep.ndis_text, sizeof g_rep.ndis_text,
                 "%s (0x%08lX)", ver, (unsigned long)v);
    } else if ((type == REG_SZ || type == REG_EXPAND_SZ) &&
               bytes >= sizeof(wchar_t)) {
        wchar_t tmp[256];
        DWORD nchars = bytes / (DWORD)sizeof(wchar_t);
        if (nchars >= sizeof tmp / sizeof tmp[0]) {
            nchars = (DWORD)(sizeof tmp / sizeof tmp[0]) - 1;
        }
        memcpy(tmp, data, (size_t)nchars * sizeof(wchar_t));
        tmp[nchars] = L'\0';
        to_utf8(tmp, buf, sizeof buf);
        field("NDIS version", buf);
        copy_a(g_rep.ndis_text, sizeof g_rep.ndis_text, buf);
    } else {
        snprintf(buf, sizeof buf, "n/a (unexpected registry type %lu)",
                 (unsigned long)type);
        field("NDIS version", buf);
        add_warning("NdisVersion has an unexpected registry type %lu",
                    (unsigned long)type);
    }

    RegCloseKey(h);
    print_ndis_file_info();
}

/* ------------------------------------------------------------------------- */
/* Banner / environment                                                      */
/* ------------------------------------------------------------------------- */

typedef struct {
    ULONG dwOSVersionInfoSize;
    ULONG dwMajorVersion;
    ULONG dwMinorVersion;
    ULONG dwBuildNumber;
    ULONG dwPlatformId;
    WCHAR szCSDVersion[128];
} DiagOsVersionInfo;

typedef LONG (WINAPI *RtlGetVersionFn)(DiagOsVersionInfo *);

static BOOL rtl_get_version(DiagOsVersionInfo *osv)
{
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    FARPROC proc;
    RtlGetVersionFn fn = NULL;

    if (!ntdll) {
        return FALSE;
    }
    proc = GetProcAddress(ntdll, "RtlGetVersion");
    if (!proc) {
        return FALSE;
    }
    memcpy(&fn, &proc, sizeof fn);
    if (!fn) {
        return FALSE;
    }
    ZeroMemory(osv, sizeof *osv);
    osv->dwOSVersionInfoSize = sizeof *osv;
    return fn(osv) == 0;
}

static const char *os_name(DWORD major, DWORD minor, DWORD build)
{
    if (major == 6 && minor == 1) {
        return "Windows 7";
    }
    if (major == 6 && minor == 2) {
        return "Windows 8";
    }
    if (major == 6 && minor == 3) {
        return "Windows 8.1";
    }
    if (major == 10 && build >= 22000) {
        return "Windows 11";
    }
    if (major == 10) {
        return "Windows 10";
    }
    if (major == 6 && minor == 0) {
        return "Windows Vista";
    }
    if (major == 5 && minor == 1) {
        return "Windows XP";
    }
    if (major == 5 && minor == 2) {
        return "Windows XP x64 / Server 2003";
    }
    return "Windows (unknown release)";
}

static const char *native_arch_name(WORD arch)
{
    switch (arch) {
    case PROCESSOR_ARCHITECTURE_INTEL: return "x86";
    case PROCESSOR_ARCHITECTURE_AMD64: return "x64";
    case PROCESSOR_ARCHITECTURE_IA64:  return "IA64";
    case PROCESSOR_ARCHITECTURE_ARM:   return "ARM";
#ifdef PROCESSOR_ARCHITECTURE_ARM64
    case PROCESSOR_ARCHITECTURE_ARM64: return "ARM64";
#endif
    default:                           return "unknown";
    }
}

static BOOL is_elevated(void)
{
    HANDLE token = NULL;
    TOKEN_ELEVATION elevation;
    DWORD len = 0;
    BOOL result = FALSE;

    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        if (GetTokenInformation(token, TokenElevation, &elevation,
                                sizeof elevation, &len)) {
            result = elevation.TokenIsElevated ? TRUE : FALSE;
        }
        CloseHandle(token);
    }
    return result;
}

static void print_banner(void)
{
    SYSTEMTIME utc;
    SYSTEMTIME local;
    char utc_s[64];
    char local_s[64];
    char text[PATH_SZ * 3];
    wchar_t comp[256];
    DWORD comp_cch = (DWORD)(sizeof comp / sizeof comp[0]) - 1;
    wchar_t windir[PATH_SZ];
    DiagOsVersionInfo osv;
    SYSTEM_INFO si;

    GetSystemTime(&utc);
    GetLocalTime(&local);
    fmt_systime(&utc, utc_s, sizeof utc_s);
    fmt_systime(&local, local_s, sizeof local_s);

    out_line("================================================================\n");
    out_line(" iwi2200_diag v%s - Intel PRO/Wireless 2200BG (VEN_8086&DEV_4220)\n",
             DIAG_VERSION);
    out_line("================================================================\n");
    out_line(" Generated      : %s UTC / %s local\n", utc_s, local_s);

    comp[0] = L'\0';
    if (GetComputerNameW(comp, &comp_cch)) {
        to_utf8(comp, text, sizeof text);
        out_line(" Computer       : %s\n", text);
    } else {
        out_line(" Computer       : n/a\n");
    }

    if (rtl_get_version(&osv)) {
        char csd[256] = "";
        if (osv.szCSDVersion[0]) {
            to_utf8(osv.szCSDVersion, csd, sizeof csd);
        }
        snprintf(text, sizeof text, "%s (%lu.%lu.%lu)%s%s",
                 os_name(osv.dwMajorVersion, osv.dwMinorVersion, osv.dwBuildNumber),
                 (unsigned long)osv.dwMajorVersion,
                 (unsigned long)osv.dwMinorVersion,
                 (unsigned long)osv.dwBuildNumber,
                 csd[0] ? " " : "", csd);
        out_line(" OS             : %s\n", text);
    } else {
        out_line(" OS             : n/a (RtlGetVersion unavailable)\n");
    }

    GetNativeSystemInfo(&si);
#ifdef _WIN64
    out_line(" Process arch   : x64 (native: %s, WOW64: no)\n",
             native_arch_name(si.wProcessorArchitecture));
#else
    out_line(" Process arch   : x86 (native: %s, WOW64: %s)\n",
             native_arch_name(si.wProcessorArchitecture),
             process_is_wow64() ? "yes" : "no");
#endif
    out_line(" Elevated       : %s\n", is_elevated() ? "yes" : "no");

    if (get_windows_dir(windir, sizeof windir / sizeof windir[0])) {
        to_utf8(windir, text, sizeof text);
        out_line(" SystemRoot     : %s\n", text);
    } else {
        out_line(" SystemRoot     : n/a\n");
    }

    out_line(" Mode           : %s\n",
             g_verbose ? "verbose (-v)" : "short report (use -v for full detail)");

    if (g_log != INVALID_HANDLE_VALUE) {
        to_utf8(g_log_path, text, sizeof text);
        out_line(" Log file       : %s (UTF-8, CRLF)\n", text);
    } else {
        out_line(" Log file       : none (use -o <file> to duplicate the report)\n");
    }
}

/* ------------------------------------------------------------------------- */
/* Summary and exit code                                                     */
/* ------------------------------------------------------------------------- */

static int print_summary(void)
{
    char buf[64];
    const char *result;
    int code;
    int i;

    section("[6] Summary");

    snprintf(buf, sizeof buf, "%d", g_rep.present_matches);
    field("Adapter (present)", buf);
    snprintf(buf, sizeof buf, "%d", g_rep.total_matches);
    field("Adapter (any state)", buf);
    field("Service", g_rep.service_text[0] ? g_rep.service_text : "n/a");
    field("Driver file", g_rep.file_text[0] ? g_rep.file_text : "n/a");
    field("NDIS", g_rep.ndis_text[0] ? g_rep.ndis_text : "n/a");

    if (g_rep.issue_count == 0) {
        field("Issues", "none");
    } else {
        out_line("    ISSUES (%d):\n", g_rep.issue_count);
        for (i = 0; i < g_rep.issue_count; ++i) {
            out_line("      - %s\n", g_rep.issues[i]);
        }
    }
    if (g_rep.warning_count == 0) {
        field("Warnings", "none");
    } else {
        out_line("    WARNINGS (%d):\n", g_rep.warning_count);
        for (i = 0; i < g_rep.warning_count; ++i) {
            out_line("      - %s\n", g_rep.warnings[i]);
        }
    }

    if (g_rep.enum_failed) {
        result = "ENUMERATION FAILED";
        code = 3;
    } else if (g_rep.total_matches == 0) {
        result = "ADAPTER NOT FOUND";
        code = 2;
    } else if (g_rep.issue_count > 0) {
        result = "ADAPTER FOUND WITH PROBLEMS";
        code = 1;
    } else {
        result = "OK";
        code = 0;
    }

    field("RESULT", result);
    snprintf(buf, sizeof buf, "%d", code);
    field("EXIT CODE", buf);
    out_line("\niwi2200_diag: result=%s exit=%d\n", result, code);
    return code;
}

/* ------------------------------------------------------------------------- */
/* Command line                                                              */
/* ------------------------------------------------------------------------- */

static BOOL next_token(const wchar_t **cursor, wchar_t *out, size_t cch)
{
    const wchar_t *p = *cursor;
    size_t n = 0;

    while (*p == L' ' || *p == L'\t') {
        ++p;
    }
    if (!*p) {
        *cursor = p;
        return FALSE;
    }
    if (*p == L'"') {
        ++p;
        while (*p && *p != L'"') {
            if (n + 1 < cch) {
                out[n++] = *p;
            }
            ++p;
        }
        if (*p == L'"') {
            ++p;
        }
    } else {
        while (*p && *p != L' ' && *p != L'\t') {
            if (n + 1 < cch) {
                out[n++] = *p;
            }
            ++p;
        }
    }
    out[n] = L'\0';
    *cursor = p;
    return TRUE;
}

static void print_usage(FILE *f)
{
    fputs(
        "iwi2200_diag v" DIAG_VERSION " - Intel PRO/Wireless 2200BG "
        "(VEN_8086&DEV_4220) diagnostics\n"
        "\n"
        "Usage:\n"
        "  iwi2200-diag.exe [options]\n"
        "\n"
        "Options:\n"
        "  -v              Verbose: list all present network devices, dump all\n"
        "                  properties of each matching device and the driver\n"
        "                  registry key values.\n"
        "  -o <file>       Also write the report to <file> (UTF-8, CRLF).\n"
        "  -h, --help      Show this help and exit.\n"
        "\n"
        "Exit codes:\n"
        "  0  adapter found, no problems detected\n"
        "  1  adapter found, but a problem was detected (not present, device\n"
        "     problem code, service not running, driver file missing)\n"
        "  2  adapter VEN_8086&DEV_4220 not found on this system\n"
        "  3  usage or internal error (bad arguments, cannot write log,\n"
        "     SetupAPI enumeration failed)\n"
        "\n"
        "The tool is read-only: it does not install, start, stop or modify\n"
        "drivers or devices.\n",
        f);
}

static int parse_args(int *verbose, wchar_t *log_path, size_t log_cap,
                      BOOL *want_help)
{
    const wchar_t *cursor = GetCommandLineW();
    wchar_t token[PATH_SZ * 2];
    int index = 0;

    *verbose = 0;
    *want_help = FALSE;
    log_path[0] = L'\0';

    while (next_token(&cursor, token, sizeof token / sizeof token[0])) {
        if (index == 0) {
            ++index;
            continue;
        }
        if (wide_equals_ci_ascii(token, L"-v") ||
            wide_equals_ci_ascii(token, L"--verbose")) {
            *verbose = 1;
        } else if (wide_equals_ci_ascii(token, L"-h") ||
                   wide_equals_ci_ascii(token, L"--help") ||
                   wide_equals_ci_ascii(token, L"-?") ||
                   wide_equals_ci_ascii(token, L"/?")) {
            *want_help = TRUE;
        } else if (wide_equals_ci_ascii(token, L"-o") ||
                   wide_equals_ci_ascii(token, L"--output")) {
            if (!next_token(&cursor, token, sizeof token / sizeof token[0])) {
                fputs("iwi2200_diag: error: -o requires a file name\n", stderr);
                return 3;
            }
            copy_w(log_path, log_cap, token);
        } else if (token[0] == L'-' &&
                   (token[1] == L'o' || token[1] == L'O') && token[2] != L'\0') {
            const wchar_t *value = token + 2;
            if (*value == L'=') {
                ++value;
            }
            if (!*value) {
                fputs("iwi2200_diag: error: -o requires a file name\n", stderr);
                return 3;
            }
            copy_w(log_path, log_cap, value);
        } else {
            char u[PATH_SZ * 3];
            to_utf8(token, u, sizeof u);
            fprintf(stderr, "iwi2200_diag: error: unknown argument '%s'\n", u);
            return 3;
        }
    }

    if (*want_help) {
        return 0;
    }
    return 0;
}

/* ------------------------------------------------------------------------- */
/* main                                                                      */
/* ------------------------------------------------------------------------- */

int main(void)
{
    wchar_t log_path[PATH_SZ];
    BOOL want_help = FALSE;
    int exit_code;

    SetConsoleOutputCP(CP_UTF8);

    if (parse_args(&g_verbose, log_path, sizeof log_path / sizeof log_path[0],
                   &want_help) != 0) {
        print_usage(stderr);
        return 3;
    }
    if (want_help) {
        print_usage(stdout);
        return 0;
    }

    if (log_path[0]) {
        copy_w(g_log_path, sizeof g_log_path / sizeof g_log_path[0], log_path);
        g_log = CreateFileW(log_path, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (g_log == INVALID_HANDLE_VALUE) {
            char u[PATH_SZ * 3];
            DWORD e = GetLastError();
            to_utf8(log_path, u, sizeof u);
            fprintf(stderr,
                    "iwi2200_diag: error: cannot create log file '%s' "
                    "(win32 error %lu)\n",
                    u, (unsigned long)e);
            return 3;
        }
    }

    print_banner();
    scan_present();
    if (g_rep.present_matches == 0) {
        scan_all_nodes();
    } else {
        print_nonpresent_skipped();
    }
    check_service();
    print_driver_entry_marker();
    print_stage1_marker();
    check_driver_file();
    check_ndis();
    exit_code = print_summary();

    fflush(stdout);
    if (g_log != INVALID_HANDLE_VALUE) {
        FlushFileBuffers(g_log);
        CloseHandle(g_log);
        g_log = INVALID_HANDLE_VALUE;
    }
    if (g_log_write_error) {
        fputs("iwi2200_diag: warning: some data could not be written "
              "to the log file\n", stderr);
    }
    return exit_code;
}
