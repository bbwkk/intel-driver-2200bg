/*
 * src/hal/iwi_hw.h - Intel 2200BG BAR0 hardware primitives (Stage 1).
 *
 * The hardware layer is kept free of Windows types so the reset and EEPROM
 * bit-bang sequences can be unit-tested on the build host with a mock
 * register file.  The NDIS glue supplies three callbacks: 32-bit register
 * read/write over the mapped BAR0 and a microsecond delay.
 */
#ifndef IWI_HW_H
#define IWI_HW_H

#include <stdint.h>

/* BAR0 is the 4 KiB CSR window.  The EEPROM registers at 0x00300040 are
 * reached through IWI_CSR_INDIRECT_ADDR/DATA, not by direct BAR0 offsets. */
#define IWI_HW_MIN_MMIO_SIZE 0x00001000u

#define IWI_HW_OK                0
#define IWI_HW_ERR_INVALID      -1
#define IWI_HW_ERR_RANGE        -2
#define IWI_HW_ERR_CLOCK_TIMEOUT -3

typedef uint32_t (*iwi_hw_read32_fn)(void *context, uint32_t offset);
typedef void (*iwi_hw_write32_fn)(void *context, uint32_t offset,
                                  uint32_t value);
typedef void (*iwi_hw_stall_fn)(void *context, uint32_t microseconds);

typedef struct iwi_hw {
    void *context;
    iwi_hw_read32_fn read32;
    iwi_hw_write32_fn write32;
    iwi_hw_stall_fn stall;
    uint32_t regs_length;
} iwi_hw;

void iwi_hw_init(iwi_hw *hw, void *context, iwi_hw_read32_fn read32,
                 iwi_hw_write32_fn write32, iwi_hw_stall_fn stall,
                 uint32_t regs_length);

/* iwi_reset() from if_iwi.c: stop the master, initialise the clock, issue a
 * soft reset and clear the NIC memory through the auto-increment window. */
int iwi_hw_reset(iwi_hw *hw);

/* Read one 16-bit word from the serial EEPROM at address 0..255. */
int iwi_hw_read_prom_word(iwi_hw *hw, uint8_t address, uint16_t *value);

/* Read the three EEPROM words holding the six-byte station MAC address. */
int iwi_hw_read_mac(iwi_hw *hw, uint8_t mac[6]);

/* Reject the all-zero, all-FF and multicast addresses an unprogrammed or
 * misread EEPROM would produce. */
int iwi_hw_mac_is_valid(const uint8_t mac[6]);

#endif /* IWI_HW_H */
