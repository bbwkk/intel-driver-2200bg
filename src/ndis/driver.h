/*
 * src/ndis/driver.h - driver-wide constants and the build-time switches.
 */
#ifndef IWI_DRIVER_H
#define IWI_DRIVER_H

/* Version reported to NDIS (MajorDriverVersion/MinorDriverVersion) and to the
 * INF (DriverVer).  Keep both in sync when bumping. */
#define IWI_DRIVER_VERSION_MAJOR 0
#define IWI_DRIVER_VERSION_MINOR 1

/* NDIS version this driver targets: 6.20, the Windows 7 baseline. */
#define IWI_NDIS_MAJOR_VERSION 6
#define IWI_NDIS_MINOR_VERSION 20

/* Pool tag for everything the miniport allocates. */
#define IWI_POOL_TAG '2iwi' /* "iwi2" little endian */

/*
 * IWI2200_NDIS_REGISTER
 *   1 (default) - DriverEntry registers the miniport driver with NDIS.
 *   0           - DriverEntry only logs and returns; useful for checking that
 *                 the .sys loads and unloads without any NDIS interaction.
 * The hardware is not touched in either mode: Stage 0 deliberately has no
 * MMIO, DMA or firmware code (see AGENTS.md, milestone 0).
 */
#ifndef IWI2200_NDIS_REGISTER
#define IWI2200_NDIS_REGISTER 1
#endif

#endif /* IWI_DRIVER_H */
