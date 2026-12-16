/*
 * tests/test_iwi_hw.c - mock-register tests for the Stage 1 BAR0/EEPROM code.
 *
 * The mock register file models the parts of the 2200BG reset and serial
 * EEPROM protocol that iwi_hw.c uses.  It is deliberately independent of the
 * driver source: the EEPROM model decodes the bit-banged start/opcode/address
 * sequence and shifts out the requested 16-bit word, so a wrong bit order or
 * a missing clock edge makes the test fail.
 */
#include "framework.h"

#include "../src/common/iwi_text.h"
#include "../src/hal/iwi_hw.h"
#include "../src/hal/iwi_regs.h"

#include <stdint.h>
#include <string.h>

enum eeprom_state {
    EE_WAIT_START = 0,
    EE_GOT_START,
    EE_GOT_OPCODE1,
    EE_ADDRESS,
    EE_WAIT_READ_RISE,
    EE_READING
};

struct mock_iwi {
    uint32_t rst;
    uint32_t ctl;
    uint32_t intr_mask;
    uint32_t read_int;
    uint32_t autoinc_addr;
    uint32_t autoinc_data;
    uint32_t autoinc_writes;
    uint32_t stalls;
    uint32_t last_stall;
    int clock_ready;

    uint32_t eeprom_ctl;
    uint32_t eeprom_q;
    uint32_t indirect_addr;
    uint32_t indirect_data;
    uint16_t prom[256];
    uint16_t eeprom_word;
    uint8_t eeprom_address;
    int eeprom_bit;
    enum eeprom_state eeprom_state;
    int protocol_errors;
};

static void mock_init(struct mock_iwi *m)
{
    memset(m, 0, sizeof(*m));
    m->clock_ready = 1;
    m->ctl = IWI_CTL_CLOCK_READY;
}

static void eeprom_write(struct mock_iwi *m, uint32_t value)
{
    uint32_t old = m->eeprom_ctl;
    int old_c = (old & IWI_EEPROM_C) != 0;
    int new_c = (value & IWI_EEPROM_C) != 0;
    int select = (value & IWI_EEPROM_S) != 0;
    int data = (value & IWI_EEPROM_D) != 0;

    m->eeprom_ctl = value;
    if (new_c && !old_c) {
        if (!select) {
            return;
        }
        switch (m->eeprom_state) {
        case EE_WAIT_START:
            if (data) {
                m->eeprom_state = EE_GOT_START;
            }
            break;
        case EE_GOT_START:
            if (!data) {
                m->protocol_errors++;
            }
            m->eeprom_state = EE_GOT_OPCODE1;
            break;
        case EE_GOT_OPCODE1:
            if (data) {
                m->protocol_errors++;
            }
            m->eeprom_state = EE_ADDRESS;
            m->eeprom_address = 0;
            m->eeprom_bit = 7;
            break;
        case EE_ADDRESS:
            m->eeprom_address =
                (uint8_t)((m->eeprom_address << 1) | (data ? 1 : 0));
            if (m->eeprom_bit == 0) {
                m->eeprom_word = m->prom[m->eeprom_address];
                m->eeprom_bit = 15;
                m->eeprom_state = EE_WAIT_READ_RISE;
            } else {
                m->eeprom_bit--;
            }
            break;
        case EE_WAIT_READ_RISE:
            m->eeprom_state = EE_READING;
            break;
        case EE_READING:
            break;
        }
    } else if (!new_c && old_c) {
        if (select && m->eeprom_state == EE_READING) {
            m->eeprom_q =
                (uint32_t)((m->eeprom_word >> m->eeprom_bit) & 1u);
            if (m->eeprom_bit == 0) {
                /* Ready for the next word's start condition. */
                m->eeprom_state = EE_WAIT_START;
            } else {
                m->eeprom_bit--;
            }
        }
    }
}

static uint32_t mock_read32(void *context, uint32_t offset)
{
    struct mock_iwi *m = (struct mock_iwi *)context;

    switch (offset) {
    case IWI_CSR_RST:
        return m->rst;
    case IWI_CSR_CTL:
        return m->ctl;
    case IWI_CSR_INTR_MASK:
        return m->intr_mask;
    case IWI_CSR_READ_INT:
        return m->read_int;
    case IWI_CSR_AUTOINC_ADDR:
        return m->autoinc_addr;
    case IWI_CSR_AUTOINC_DATA:
        return m->autoinc_data;
    case IWI_CSR_INDIRECT_ADDR:
        return m->indirect_addr;
    case IWI_CSR_INDIRECT_DATA:
        if (m->indirect_addr == IWI_MEM_EEPROM_CTL) {
            return (m->eeprom_ctl & ~IWI_EEPROM_Q) |
                   (m->eeprom_q != 0 ? IWI_EEPROM_Q : 0);
        }
        return m->indirect_data;
    default:
        return 0;
    }
}

static void mock_write32(void *context, uint32_t offset, uint32_t value)
{
    struct mock_iwi *m = (struct mock_iwi *)context;

    switch (offset) {
    case IWI_CSR_RST:
        m->rst = value;
        if ((value & IWI_RST_STOP_MASTER) != 0) {
            /* The real chip reports completion through this bit. */
            m->rst |= IWI_RST_MASTER_DISABLED;
        }
        break;
    case IWI_CSR_CTL:
        m->ctl = value;
        if (m->clock_ready && (value & IWI_CTL_INIT) != 0) {
            m->ctl |= IWI_CTL_CLOCK_READY;
        }
        break;
    case IWI_CSR_INTR_MASK:
        m->intr_mask = value;
        break;
    case IWI_CSR_READ_INT:
        m->read_int = value;
        break;
    case IWI_CSR_AUTOINC_ADDR:
        m->autoinc_addr = value;
        break;
    case IWI_CSR_AUTOINC_DATA:
        m->autoinc_data = value;
        m->autoinc_writes++;
        break;
    case IWI_CSR_INDIRECT_ADDR:
        m->indirect_addr = value;
        break;
    case IWI_CSR_INDIRECT_DATA:
        m->indirect_data = value;
        if (m->indirect_addr == IWI_MEM_EEPROM_CTL) {
            eeprom_write(m, value);
        }
        break;
    default:
        break;
    }
}

static void mock_stall(void *context, uint32_t microseconds)
{
    struct mock_iwi *m = (struct mock_iwi *)context;

    m->stalls++;
    m->last_stall = microseconds;
}

static void attach_mock(iwi_hw *hw, struct mock_iwi *m)
{
    iwi_hw_init(hw, m, mock_read32, mock_write32, mock_stall,
                IWI_HW_MIN_MMIO_SIZE);
}

TEST_CASE(hw_reset_sequence)
{
    struct mock_iwi m;
    iwi_hw hw;

    mock_init(&m);
    attach_mock(&hw, &m);

    CHECK_EQ_U32(iwi_hw_reset(&hw), IWI_HW_OK);
    CHECK_EQ_U32(m.intr_mask, 0u);
    CHECK((m.rst & IWI_RST_MASTER_DISABLED) != 0);
    CHECK((m.rst & IWI_RST_PRINCETON_RESET) != 0);
    CHECK((m.rst & IWI_RST_SOFT_RESET) != 0);
    CHECK_EQ_U32(m.read_int, IWI_READ_INT_INIT_HOST);
    CHECK_EQ_U32(m.autoinc_writes, 0xc000u);
    CHECK_EQ_U32(m.autoinc_data, 0u);
    CHECK(m.stalls > 0);
    CHECK_EQ_U32(m.last_stall, 10u);
}

TEST_CASE(hw_reset_clock_timeout)
{
    struct mock_iwi m;
    iwi_hw hw;

    mock_init(&m);
    m.clock_ready = 0;
    m.ctl = 0;
    attach_mock(&hw, &m);

    CHECK_EQ_U32(iwi_hw_reset(&hw), IWI_HW_ERR_CLOCK_TIMEOUT);
    CHECK_EQ_U32(m.stalls, 1000u);
    CHECK_EQ_U32(m.last_stall, 200u);
    CHECK_EQ_U32(m.autoinc_writes, 0u);
}

TEST_CASE(hw_reset_rejects_short_bar)
{
    struct mock_iwi m;
    iwi_hw hw;
    uint16_t word = 0;

    mock_init(&m);
    iwi_hw_init(&hw, &m, mock_read32, mock_write32, mock_stall,
                IWI_HW_MIN_MMIO_SIZE - 1u);

    CHECK_EQ_U32(iwi_hw_reset(&hw), IWI_HW_ERR_RANGE);
    CHECK_EQ_U32(iwi_hw_read_prom_word(&hw, IWI_EEPROM_MAC, &word),
                 IWI_HW_ERR_RANGE);
}

TEST_CASE(hw_eeprom_reads_all_three_mac_words)
{
    struct mock_iwi m;
    iwi_hw hw;
    uint16_t word = 0;
    uint8_t mac[6] = {0};
    char text[24];

    mock_init(&m);
    m.prom[IWI_EEPROM_MAC + 0] = 0x1100;
    m.prom[IWI_EEPROM_MAC + 1] = 0x3322;
    m.prom[IWI_EEPROM_MAC + 2] = 0x5544;
    attach_mock(&hw, &m);

    CHECK_EQ_U32(iwi_hw_read_prom_word(&hw, IWI_EEPROM_MAC, &word),
                 IWI_HW_OK);
    CHECK_EQ_U32(word, 0x1100u);
    CHECK_EQ_U32(m.protocol_errors, 0);

    CHECK_EQ_U32(iwi_hw_read_mac(&hw, mac), IWI_HW_OK);
    CHECK_EQ_U32(mac[0], 0x00u);
    CHECK_EQ_U32(mac[1], 0x11u);
    CHECK_EQ_U32(mac[2], 0x22u);
    CHECK_EQ_U32(mac[3], 0x33u);
    CHECK_EQ_U32(mac[4], 0x44u);
    CHECK_EQ_U32(mac[5], 0x55u);
    CHECK_EQ_U32(m.protocol_errors, 0);
    iwi_format_mac(text, sizeof(text), mac);
    CHECK(strcmp(text, "00:11:22:33:44:55") == 0);
    CHECK_EQ_U32(iwi_hw_mac_is_valid(mac), 1u);
}

TEST_CASE(hw_mac_validation)
{
    static const uint8_t zero[6] = {0, 0, 0, 0, 0, 0};
    static const uint8_t broadcast[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
    static const uint8_t multicast[6] = {0x01, 0x00, 0x5e, 0x00, 0x00, 0x01};
    static const uint8_t unicast[6] = {0x00, 0x11, 0x22, 0x33, 0x44, 0x55};

    CHECK_EQ_U32(iwi_hw_mac_is_valid(zero), 0u);
    CHECK_EQ_U32(iwi_hw_mac_is_valid(broadcast), 0u);
    CHECK_EQ_U32(iwi_hw_mac_is_valid(multicast), 0u);
    CHECK_EQ_U32(iwi_hw_mac_is_valid(unicast), 1u);
}
