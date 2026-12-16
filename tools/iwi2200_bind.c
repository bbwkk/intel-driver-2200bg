/*
 * tools/iwi2200_bind.c - force-bind iwi2200.inf to the Intel 2200BG adapter.
 *
 * Why this exists: the Stage 0 build is unsigned, so Windows ranks it below
 * a signed driver that may already be installed for the adapter (including
 * the working Microsoft/Intel NETw2v32 package).  Device Manager's "Have
 * Disk" flow overrides that ranking, and this tool does the same thing
 * programmatically through the documented newdev.dll API:
 *
 *   UpdateDriverForPlugAndPlayDevicesW(..., INSTALLFLAG_FORCE)
 *
 * (this is what `devcon update` does).  It targets only the 2200BG PCI
 * function, PCI\VEN_8086&DEV_4220, and always uses the INF that sits next
 * to the executable.
 *
 * Build (part of build/build_and_test.sh):
 *   i686-w64-mingw32-gcc -std=c11 -Wall -Wextra -Werror -O2 \
 *       tools/iwi2200_bind.c -o iwi2200-bind.exe -lnewdev
 */
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0601

#include <windows.h>
#include <newdev.h>
#include <stdio.h>

#define IWI2200_INF_NAME L"iwi2200.inf"
#define IWI2200_HARDWARE_ID L"PCI\\VEN_8086&DEV_4220"

static void print_last_error(const char *what)
{
    DWORD error = GetLastError();
    char *message = NULL;

    FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                       FORMAT_MESSAGE_IGNORE_INSERTS,
                   NULL, error, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                   (LPSTR)&message, 0, NULL);
    printf("%s failed (error %lu): %s\n", what, (unsigned long)error,
           message != NULL ? message : "(no description)");
    if (message != NULL) {
        LocalFree(message);
    }
}

static int build_inf_path(wchar_t *inf, DWORD capacity)
{
    wchar_t module[MAX_PATH];
    DWORD length = GetModuleFileNameW(NULL, module, MAX_PATH);
    DWORD i;

    if (length == 0 || length >= MAX_PATH) {
        return 0;
    }
    for (i = length; i > 0; i--) {
        if (module[i - 1] == L'\\') {
            break;
        }
    }
    if (i == 0 ||
        i + (DWORD)(sizeof(IWI2200_INF_NAME) / sizeof(WCHAR)) + 1 > capacity) {
        return 0;
    }
    wcsncpy(inf, module, i);
    inf[i] = L'\0';
    wcscat(inf, IWI2200_INF_NAME);
    return 1;
}

int main(void)
{
    wchar_t inf[MAX_PATH];
    BOOL reboot_required = FALSE;
    DWORD last_error;
    BOOL ok;

    printf("iwi2200 bind tool\n");
    printf("=================\n");

    if (!build_inf_path(inf, MAX_PATH)) {
        printf("error: cannot resolve the path to %ls\n", IWI2200_INF_NAME);
        return 2;
    }
    if (GetFileAttributesW(inf) == INVALID_FILE_ATTRIBUTES) {
        printf("error: %ls not found next to this tool\n", inf);
        printf("       put iwi2200-bind.exe in the folder with iwi2200.inf\n");
        return 2;
    }

    printf("INF        : %ls\n", inf);
    printf("hardware ID: %ls\n", IWI2200_HARDWARE_ID);
    printf("forcing the iwi2200 driver package onto the adapter ...\n\n");
    printf("This replaces any driver already bound to the adapter.\n");
    printf("If Windows asks whether to install an unverified driver, choose\n");
    printf("\"Install this driver software anyway\".\n\n");

    SetLastError(0);
    ok = UpdateDriverForPlugAndPlayDevicesW(NULL, IWI2200_HARDWARE_ID, inf,
                                            INSTALLFLAG_FORCE,
                                            &reboot_required);
    last_error = GetLastError();

    if (ok) {
        printf("The driver package is bound to the 2200BG adapter.\n");
        printf("Reboot: %s.\n", reboot_required ? "required" : "recommended");
        printf("\nThis build keeps the adapter down on purpose: Device Manager\n");
        printf("will report code 10.  Run iwi2200-diag.exe and iwi2200-report.exe.\n");
        return 0;
    }

    printf("hardware ID %ls: not bound\n", IWI2200_HARDWARE_ID);
    SetLastError(last_error);
    print_last_error("UpdateDriverForPlugAndPlayDevices");
    if (last_error == ERROR_NO_SUCH_DEVINST ||
        last_error == ERROR_NOT_SUPPORTED) {
        printf("  the 2200BG adapter was not found in Device Manager;\n");
        printf("  check that it is enabled and that this is a 32-bit Windows.\n");
        return 3;
    }
    if (last_error == ERROR_ACCESS_DENIED) {
        printf("  elevated rights are required (Run as administrator).\n");
        return 1;
    }
    if (last_error == ERROR_SERVICE_MARKED_FOR_DELETE) {
        printf("  the old service is marked for deletion; reboot and run\n");
        printf("  install.bat again.\n");
        return 4;
    }
    if (last_error == 0xE0000247u || last_error == 0xE000020Bu) {
        printf("  the INF is not a valid package for this device - run\n");
        printf("  collect-logs.bat and check setupapi.dev.log.\n");
    }
    return 1;
}
