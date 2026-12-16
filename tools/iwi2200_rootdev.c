/*
 * tools/iwi2200_rootdev.c - create a root-enumerated test device for iwi2200.
 *
 * The real driver binds to PCI\VEN_8086&DEV_4220, which does not exist in a
 * VM.  To exercise DriverEntry, NdisMRegisterMiniportDriver() and
 * MiniportInitializeEx() without the 2200BG hardware, this tool creates a
 * root-enumerated network device with that hardware ID.  Bind the package to
 * it with iwi2200-bind.exe; Stage 0 still returns
 * NDIS_STATUS_NOT_SUPPORTED from MiniportInitializeEx (code 10), but the
 * registry marker and DbgPrint prove that the whole NDIS path was reached.
 *
 * Run as Administrator, then let iwi2200-bind.exe bind the package to it.
 * Remove it again with:  iwi2200-rootdev.exe remove
 */

#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0601

#include <windows.h>
#include <initguid.h>
#include <devguid.h>
#include <setupapi.h>
#include <stdio.h>
#include <string.h>

#define IWI2200_TEST_INSTANCE L"IWI2200_TEST"
#define IWI2200_TEST_HWID L"PCI\\VEN_8086&DEV_4220"

static void print_error(const char *what)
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

static int create_device(void)
{
    HDEVINFO dev_info;
    SP_DEVINFO_DATA dev_data;
    const wchar_t hardware_ids[] = IWI2200_TEST_HWID L"\0";
    wchar_t instance_id[64];
    DWORD instance_id_size = sizeof(instance_id) / sizeof(instance_id[0]);

    dev_info = SetupDiCreateDeviceInfoList(&GUID_DEVCLASS_NET, NULL);
    if (dev_info == INVALID_HANDLE_VALUE) {
        print_error("SetupDiCreateDeviceInfoList");
        return 1;
    }
    ZeroMemory(&dev_data, sizeof(dev_data));
    dev_data.cbSize = sizeof(dev_data);
    if (!SetupDiCreateDeviceInfoW(dev_info, IWI2200_TEST_INSTANCE,
                                  &GUID_DEVCLASS_NET,
                                  L"iwi2200 test device (root enumerated)", NULL,
                                  DICD_GENERATE_ID, &dev_data)) {
        print_error("SetupDiCreateDeviceInfo");
        SetupDiDestroyDeviceInfoList(dev_info);
        return 1;
    }
    if (!SetupDiSetDeviceRegistryPropertyW(
            dev_info, &dev_data, SPDRP_HARDWAREID,
            (const BYTE *)hardware_ids, sizeof(hardware_ids))) {
        print_error("SetupDiSetDeviceRegistryProperty(HARDWAREID)");
        SetupDiDestroyDeviceInfoList(dev_info);
        return 1;
    }
    if (!SetupDiCallClassInstaller(DIF_REGISTERDEVICE, dev_info, &dev_data)) {
        print_error("DIF_REGISTERDEVICE");
        SetupDiDestroyDeviceInfoList(dev_info);
        return 1;
    }
    if (SetupDiGetDeviceInstanceIdW(dev_info, &dev_data, instance_id,
                                    instance_id_size, NULL)) {
        printf("created: %ls\n", instance_id);
    }
    SetupDiDestroyDeviceInfoList(dev_info);
    printf("hardware ID: %ls\n", IWI2200_TEST_HWID);
    return 0;
}

static int remove_devices(void)
{
    HDEVINFO dev_info;
    SP_DEVINFO_DATA dev_data;
    DWORD index = 0;
    int removed = 0;

    dev_info = SetupDiGetClassDevsW(&GUID_DEVCLASS_NET, NULL, NULL,
                                    DIGCF_PRESENT | DIGCF_ALLCLASSES);
    if (dev_info == INVALID_HANDLE_VALUE) {
        print_error("SetupDiGetClassDevs");
        return 1;
    }
    for (index = 0; SetupDiEnumDeviceInfo(dev_info, index, &dev_data); index++) {
        wchar_t instance_id[256];
        if (!SetupDiGetDeviceInstanceIdW(dev_info, &dev_data, instance_id,
                                         sizeof(instance_id) /
                                             sizeof(instance_id[0]),
                                         NULL)) {
            continue;
        }
        if (wcsstr(instance_id, L"IWI2200_TEST") == NULL) {
            continue;
        }
        if (SetupDiCallClassInstaller(DIF_REMOVE, dev_info, &dev_data)) {
            printf("removed: %ls\n", instance_id);
            removed++;
        } else {
            print_error("DIF_REMOVE");
        }
    }
    SetupDiDestroyDeviceInfoList(dev_info);
    if (removed == 0) {
        printf("no IWI2200_TEST device found\n");
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc > 1 && _stricmp(argv[1], "remove") == 0) {
        return remove_devices();
    }
    return create_device();
}
