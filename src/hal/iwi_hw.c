/*
 * src/hal/iwi_hw.c - Intel 2200BG reset and EEPROM bit-bang.
 *
 * The command sequences follow the OpenBSD/FreeBSD iwi(4) reference:
 *   iwi_reset(), iwi_stop_master() and iwi_read_prom_word() in
 *   docs/reference/iwi/if_iwi.c, with the constants from if_iwireg.h.
 *
 * No Windows headers are included here: the NDIS layer passes callbacks, so
 * tests/test_iwi_hw.c can drive the same code against a mock register file.
 */
#include "iwi_hw.h"

#include "iwi_regs.h"

#include <stddef.h>

static uint32_t reg_read(const iwi_hw *hw, uint32_t offset)
{
    return hw->read32(hw->context, offset);
}

static void reg_write(const iwi_hw *hw, uint32_t offset, uint32_t value)
{
    hw->write32(hw->context, offset, value);
}

static void hw_delay(const iwi_hw *hw, uint32_t microseconds)
{
    if (hw->stall != NULL) {
        hw->stall(hw->context, microseconds);
    }
}

/* iwi(4) MEM_READ_4/MEM_WRITE_4: the CSR window is only 4 KiB, so the chip's
 * 0x0030xxxx memory space is accessed through the indirect address/data
 * registers in BAR0. */
static uint32_t mem_read32(const iwi_hw *hw, uint32_t address)
{
    reg_write(hw, IWI_CSR_INDIRECT_ADDR, address);
    return reg_read(hw, IWI_CSR_INDIRECT_DATA);
}

static void mem_write32(const iwi_hw *hw, uint32_t address, uint32_t value)
{
    reg_write(hw, IWI_CSR_INDIRECT_ADDR, address);
    reg_write(hw, IWI_CSR_INDIRECT_DATA, value);
}

static void eeprom_ctl(const iwi_hw *hw, uint32_t value)
{
    mem_write32(hw, IWI_MEM_EEPROM_CTL, value);
    hw_delay(hw, IWI_EEPROM_DELAY);
}

void iwi_hw_init(iwi_hw *hw, void *context, iwi_hw_read32_fn read32,
                 iwi_hw_write32_fn write32, iwi_hw_stall_fn stall,
                 uint32_t regs_length)
{
    if (hw == NULL) {
        return;
    }
    hw->context = context;
    hw->read32 = read32;
    hw->write32 = write32;
    hw->stall = stall;
    hw->regs_length = regs_length;
}

int iwi_hw_reset(iwi_hw *hw)
{
    uint32_t tmp;
    int ntries;
    uint32_t i;

    if (hw == NULL || hw->read32 == NULL || hw->write32 == NULL) {
        return IWI_HW_ERR_INVALID;
    }
    if (hw->regs_length < IWI_HW_MIN_MMIO_SIZE) {
        return IWI_HW_ERR_RANGE;
    }

    /* iwi_stop_master(): mask interrupts and stop the bus master. */
    reg_write(hw, IWI_CSR_INTR_MASK, 0);
    reg_write(hw, IWI_CSR_RST, IWI_RST_STOP_MASTER);
    for (ntries = 0; ntries < 5; ntries++) {
        if (reg_read(hw, IWI_CSR_RST) & IWI_RST_MASTER_DISABLED) {
            break;
        }
        hw_delay(hw, 10);
    }
    /* iwi(4) only logs this timeout and continues with the reset. */
    tmp = reg_read(hw, IWI_CSR_RST);
    reg_write(hw, IWI_CSR_RST, tmp | IWI_RST_PRINCETON_RESET);

    /* iwi_reset(): initialise the clock. */
    tmp = reg_read(hw, IWI_CSR_CTL);
    reg_write(hw, IWI_CSR_CTL, tmp | IWI_CTL_INIT);
    reg_write(hw, IWI_CSR_READ_INT, IWI_READ_INT_INIT_HOST);

    for (ntries = 0; ntries < 1000; ntries++) {
        if (reg_read(hw, IWI_CSR_CTL) & IWI_CTL_CLOCK_READY) {
            break;
        }
        hw_delay(hw, 200);
    }
    if (ntries == 1000) {
        return IWI_HW_ERR_CLOCK_TIMEOUT;
    }

    tmp = reg_read(hw, IWI_CSR_RST);
    reg_write(hw, IWI_CSR_RST, tmp | IWI_RST_SOFT_RESET);
    hw_delay(hw, 10);

    tmp = reg_read(hw, IWI_CSR_CTL);
    reg_write(hw, IWI_CSR_CTL, tmp | IWI_CTL_INIT);

    /* Clear NIC memory via the auto-increment register pair. */
    reg_write(hw, IWI_CSR_AUTOINC_ADDR, 0);
    for (i = 0; i < 0xc000u; i++) {
        reg_write(hw, IWI_CSR_AUTOINC_DATA, 0);
    }
    return IWI_HW_OK;
}

int iwi_hw_read_prom_word(iwi_hw *hw, uint8_t address, uint16_t *value)
{
    uint32_t tmp;
    uint16_t result = 0;
    int n;

    if (hw == NULL || value == NULL || hw->read32 == NULL ||
        hw->write32 == NULL) {
        return IWI_HW_ERR_INVALID;
    }
    if (hw->regs_length < IWI_HW_MIN_MMIO_SIZE) {
        return IWI_HW_ERR_RANGE;
    }

    /* Clock C once before the first command. */
    eeprom_ctl(hw, 0);
    eeprom_ctl(hw, IWI_EEPROM_S);
    eeprom_ctl(hw, IWI_EEPROM_S | IWI_EEPROM_C);
    eeprom_ctl(hw, IWI_EEPROM_S);

    /* Start bit (1). */
    eeprom_ctl(hw, IWI_EEPROM_S | IWI_EEPROM_D);
    eeprom_ctl(hw, IWI_EEPROM_S | IWI_EEPROM_D | IWI_EEPROM_C);

    /* READ opcode (10). */
    eeprom_ctl(hw, IWI_EEPROM_S | IWI_EEPROM_D);
    eeprom_ctl(hw, IWI_EEPROM_S | IWI_EEPROM_D | IWI_EEPROM_C);
    eeprom_ctl(hw, IWI_EEPROM_S);
    eeprom_ctl(hw, IWI_EEPROM_S | IWI_EEPROM_C);

    /* Address A7..A0, most significant bit first. */
    for (n = 7; n >= 0; n--) {
        uint32_t d = ((uint32_t)((address >> n) & 1u)) << IWI_EEPROM_SHIFT_D;
        eeprom_ctl(hw, IWI_EEPROM_S | d);
        eeprom_ctl(hw, IWI_EEPROM_S | d | IWI_EEPROM_C);
    }
    eeprom_ctl(hw, IWI_EEPROM_S);

    /* Read Q15..Q0. */
    for (n = 15; n >= 0; n--) {
        eeprom_ctl(hw, IWI_EEPROM_S | IWI_EEPROM_C);
        eeprom_ctl(hw, IWI_EEPROM_S);
        tmp = mem_read32(hw, IWI_MEM_EEPROM_CTL);
        result |= (uint16_t)(((tmp & IWI_EEPROM_Q) >> IWI_EEPROM_SHIFT_Q)
                             << n);
    }

    eeprom_ctl(hw, 0);
    eeprom_ctl(hw, IWI_EEPROM_S);
    eeprom_ctl(hw, 0);
    eeprom_ctl(hw, IWI_EEPROM_C);

    *value = result;
    return IWI_HW_OK;
}

int iwi_hw_read_mac(iwi_hw *hw, uint8_t mac[6])
{
    uint16_t word;
    int error;
    int i;

    if (mac == NULL) {
        return IWI_HW_ERR_INVALID;
    }
    for (i = 0; i < 3; i++) {
        error = iwi_hw_read_prom_word(hw,
                                      (uint8_t)(IWI_EEPROM_MAC + i), &word);
        if (error != IWI_HW_OK) {
            return error;
        }
        mac[i * 2] = (uint8_t)(word & 0xffu);
        mac[i * 2 + 1] = (uint8_t)(word >> 8);
    }
    return IWI_HW_OK;
}

int iwi_hw_mac_is_valid(const uint8_t mac[6])
{
    int all_zero = 1;
    int all_ff = 1;
    int i;

    for (i = 0; i < 6; i++) {
        if (mac[i] != 0x00) {
            all_zero = 0;
        }
        if (mac[i] != 0xff) {
            all_ff = 0;
        }
    }
    if (all_zero || all_ff || (mac[0] & 0x01u) != 0) {
        return 0;
    }
    return 1;
}
