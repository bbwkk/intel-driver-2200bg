/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Intel PRO/Wireless 2200BG (iwi) - BAR0 register and command map.
 *
 * Re-derived from the OpenBSD/FreeBSD iwi(4) driver header
 * sys/dev/iwi/if_iwireg.h (FreeBSD main):
 *
 *   Copyright (c) 2004, 2005
 *       Damien Bergamini <damien.bergamini@free.fr>. All rights reserved.
 *
 * A verbatim copy of the reference header is kept in
 * docs/reference/iwi/if_iwireg.h; see docs/reference/NOTES.md for
 * provenance, checksums, licensing and the verification procedure.
 *
 * This file is header-only and depends only on <stdint.h>.  It contains
 * no driver logic: only constants plus a few static inline helpers that
 * assemble/parse little-endian descriptor fields.  Safe to include from
 * both C11 and C++ translation units.
 *
 * Every constant carries the reference #define it was taken from.
 * Values tagged "layout:" are byte offsets/sizes derived from the packed
 * struct definitions in the same reference header (checked mechanically
 * by tools/verify_regs.py); values tagged "if_iwi.c:" come from the
 * reference driver source (also checked by tools/verify_regs.py).
 */

#ifndef IWI_REGS_H
#define IWI_REGS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/* BAR0 control/status register offsets (CSR)                          */
/* ------------------------------------------------------------------ */

#define IWI_CSR_INTR			0x0008u	/* iwi(4): IWI_CSR_INTR */
#define IWI_CSR_INTR_MASK		0x000cu	/* iwi(4): IWI_CSR_INTR_MASK (offset; bits: IWI_INTR_MASK) */
#define IWI_CSR_INDIRECT_ADDR		0x0010u	/* iwi(4): IWI_CSR_INDIRECT_ADDR */
#define IWI_CSR_INDIRECT_DATA		0x0014u	/* iwi(4): IWI_CSR_INDIRECT_DATA */
#define IWI_CSR_AUTOINC_ADDR		0x0018u	/* iwi(4): IWI_CSR_AUTOINC_ADDR */
#define IWI_CSR_AUTOINC_DATA		0x001cu	/* iwi(4): IWI_CSR_AUTOINC_DATA */
#define IWI_CSR_RST			0x0020u	/* iwi(4): IWI_CSR_RST */
#define IWI_CSR_CTL			0x0024u	/* iwi(4): IWI_CSR_CTL */
#define IWI_CSR_IO			0x0030u	/* iwi(4): IWI_CSR_IO */

/* command ring */
#define IWI_CSR_CMD_BASE		0x0200u	/* iwi(4): IWI_CSR_CMD_BASE */
#define IWI_CSR_CMD_SIZE		0x0204u	/* iwi(4): IWI_CSR_CMD_SIZE */
#define IWI_CSR_CMD_RIDX		0x0280u	/* iwi(4): IWI_CSR_CMD_RIDX */
#define IWI_CSR_CMD_WIDX		0x0f80u	/* iwi(4): IWI_CSR_CMD_WIDX */

/* TX rings 1..4 (one per WME access category) */
#define IWI_CSR_TX1_BASE		0x0208u	/* iwi(4): IWI_CSR_TX1_BASE */
#define IWI_CSR_TX1_SIZE		0x020cu	/* iwi(4): IWI_CSR_TX1_SIZE */
#define IWI_CSR_TX2_BASE		0x0210u	/* iwi(4): IWI_CSR_TX2_BASE */
#define IWI_CSR_TX2_SIZE		0x0214u	/* iwi(4): IWI_CSR_TX2_SIZE */
#define IWI_CSR_TX3_BASE		0x0218u	/* iwi(4): IWI_CSR_TX3_BASE */
#define IWI_CSR_TX3_SIZE		0x021cu	/* iwi(4): IWI_CSR_TX3_SIZE */
#define IWI_CSR_TX4_BASE		0x0220u	/* iwi(4): IWI_CSR_TX4_BASE */
#define IWI_CSR_TX4_SIZE		0x0224u	/* iwi(4): IWI_CSR_TX4_SIZE */
#define IWI_CSR_TX1_RIDX		0x0284u	/* iwi(4): IWI_CSR_TX1_RIDX */
#define IWI_CSR_TX2_RIDX		0x0288u	/* iwi(4): IWI_CSR_TX2_RIDX */
#define IWI_CSR_TX3_RIDX		0x028cu	/* iwi(4): IWI_CSR_TX3_RIDX */
#define IWI_CSR_TX4_RIDX		0x0290u	/* iwi(4): IWI_CSR_TX4_RIDX */
#define IWI_CSR_TX1_WIDX		0x0f84u	/* iwi(4): IWI_CSR_TX1_WIDX */
#define IWI_CSR_TX2_WIDX		0x0f88u	/* iwi(4): IWI_CSR_TX2_WIDX */
#define IWI_CSR_TX3_WIDX		0x0f8cu	/* iwi(4): IWI_CSR_TX3_WIDX */
#define IWI_CSR_TX4_WIDX		0x0f90u	/* iwi(4): IWI_CSR_TX4_WIDX */

/* RX ring: IWI_CSR_RX_BASE + 4 * slot holds the slot's physical address */
#define IWI_CSR_RX_BASE			0x0500u	/* iwi(4): IWI_CSR_RX_BASE */
#define IWI_CSR_RX_RIDX			0x02a0u	/* iwi(4): IWI_CSR_RX_RIDX */
#define IWI_CSR_RX_WIDX			0x0fa0u	/* iwi(4): IWI_CSR_RX_WIDX */

/* misc */
#define IWI_CSR_TABLE0_SIZE		0x0700u	/* iwi(4): IWI_CSR_TABLE0_SIZE */
#define IWI_CSR_TABLE0_BASE		0x0704u	/* iwi(4): IWI_CSR_TABLE0_BASE */
#define IWI_CSR_NODE_BASE		0x0c0cu	/* iwi(4): IWI_CSR_NODE_BASE */
#define IWI_CSR_READ_INT		0x0ff4u	/* iwi(4): IWI_CSR_READ_INT */

/* alias: current TX rate is returned through table 0 */
#define IWI_CSR_CURRENT_TX_RATE		IWI_CSR_TABLE0_BASE /* iwi(4): IWI_CSR_CURRENT_TX_RATE */

/* ------------------------------------------------------------------ */
/* IWI_CSR_INTR interrupt bits                                         */
/* ------------------------------------------------------------------ */

#define IWI_INTR_RX_DONE		0x00000002u	/* iwi(4): IWI_INTR_RX_DONE */
#define IWI_INTR_CMD_DONE		0x00000800u	/* iwi(4): IWI_INTR_CMD_DONE */
#define IWI_INTR_TX1_DONE		0x00001000u	/* iwi(4): IWI_INTR_TX1_DONE */
#define IWI_INTR_TX2_DONE		0x00002000u	/* iwi(4): IWI_INTR_TX2_DONE */
#define IWI_INTR_TX3_DONE		0x00004000u	/* iwi(4): IWI_INTR_TX3_DONE */
#define IWI_INTR_TX4_DONE		0x00008000u	/* iwi(4): IWI_INTR_TX4_DONE */
#define IWI_INTR_FW_INITED		0x01000000u	/* iwi(4): IWI_INTR_FW_INITED */
#define IWI_INTR_RADIO_OFF		0x04000000u	/* iwi(4): IWI_INTR_RADIO_OFF */
#define IWI_INTR_FATAL_ERROR		0x40000000u	/* iwi(4): IWI_INTR_FATAL_ERROR */
#define IWI_INTR_PARITY_ERROR		0x80000000u	/* iwi(4): IWI_INTR_PARITY_ERROR */

/* mask to write to IWI_CSR_INTR_MASK (0xc500f802) */
#define IWI_INTR_MASK							\
	(IWI_INTR_RX_DONE | IWI_INTR_CMD_DONE | IWI_INTR_TX1_DONE |	\
	 IWI_INTR_TX2_DONE | IWI_INTR_TX3_DONE | IWI_INTR_TX4_DONE |	\
	 IWI_INTR_FW_INITED | IWI_INTR_RADIO_OFF |			\
	 IWI_INTR_FATAL_ERROR | IWI_INTR_PARITY_ERROR) /* iwi(4): IWI_INTR_MASK */

/* ------------------------------------------------------------------ */
/* IWI_CSR_RST reset bits                                              */
/* ------------------------------------------------------------------ */

#define IWI_RST_PRINCETON_RESET		0x00000001u	/* iwi(4): IWI_RST_PRINCETON_RESET */
#define IWI_RST_STANDBY			0x00000004u	/* iwi(4): IWI_RST_STANDBY */
#define IWI_RST_LED_ACTIVITY		0x00000010u	/* iwi(4): IWI_RST_LED_ACTIVITY */
#define IWI_RST_LED_ASSOCIATED		0x00000020u	/* iwi(4): IWI_RST_LED_ASSOCIATED */
#define IWI_RST_LED_OFDM		0x00000040u	/* iwi(4): IWI_RST_LED_OFDM */
#define IWI_RST_SOFT_RESET		0x00000080u	/* iwi(4): IWI_RST_SOFT_RESET */
#define IWI_RST_MASTER_DISABLED		0x00000100u	/* iwi(4): IWI_RST_MASTER_DISABLED */
#define IWI_RST_STOP_MASTER		0x00000200u	/* iwi(4): IWI_RST_STOP_MASTER */
#define IWI_RST_GATE_ODMA		0x02000000u	/* iwi(4): IWI_RST_GATE_ODMA */
#define IWI_RST_GATE_IDMA		0x04000000u	/* iwi(4): IWI_RST_GATE_IDMA */
#define IWI_RST_GATE_ADMA		0x20000000u	/* iwi(4): IWI_RST_GATE_ADMA */

/* ------------------------------------------------------------------ */
/* IWI_CSR_CTL control bits                                            */
/* ------------------------------------------------------------------ */

#define IWI_CTL_CLOCK_READY		0x00000001u	/* iwi(4): IWI_CTL_CLOCK_READY */
#define IWI_CTL_ALLOW_STANDBY		0x00000002u	/* iwi(4): IWI_CTL_ALLOW_STANDBY */
#define IWI_CTL_INIT			0x00000004u	/* iwi(4): IWI_CTL_INIT */

/* ------------------------------------------------------------------ */
/* IWI_CSR_IO / IWI_CSR_READ_INT bits                                  */
/* ------------------------------------------------------------------ */

#define IWI_IO_RADIO_ENABLED		0x00010000u	/* iwi(4): IWI_IO_RADIO_ENABLED */
#define IWI_READ_INT_INIT_HOST		0x20000000u	/* iwi(4): IWI_READ_INT_INIT_HOST */

/* ------------------------------------------------------------------ */
/* Command block constants                                             */
/* ------------------------------------------------------------------ */

#define IWI_CB_DEFAULT_CTL		0x8cea0000u	/* iwi(4): IWI_CB_DEFAULT_CTL */
#define IWI_CB_MAXDATALEN		8191u		/* iwi(4): IWI_CB_MAXDATALEN */

/* ------------------------------------------------------------------ */
/* Ring geometry and descriptor layout                                 */
/* ------------------------------------------------------------------ */

#define IWI_CMD_RING_COUNT		16u	/* iwi(4): IWI_CMD_RING_COUNT */
#define IWI_TX_RING_COUNT		64u	/* iwi(4): IWI_TX_RING_COUNT */
#define IWI_RX_RING_COUNT		32u	/* iwi(4): IWI_RX_RING_COUNT */
#define IWI_MAX_NSEG			6u	/* iwi(4): IWI_MAX_NSEG */

/* Descriptor strides (both hardware descriptors are 128 bytes). */
#define IWI_TX_DESC_SIZE		128u	/* layout: sizeof(struct iwi_tx_desc) */
#define IWI_CMD_DESC_SIZE		128u	/* layout: sizeof(struct iwi_cmd_desc) */
#define IWI_CMD_DESC_DATA_MAX		120u	/* layout: struct iwi_cmd_desc.data[120] */

/* Common 4-byte descriptor header: struct iwi_hdr (type, seq, flags, rsvd). */
#define IWI_HDR_SIZE			4u	/* layout: sizeof(struct iwi_hdr) */

/*
 * RX ring.  A slot is a single 32-bit BAR0 register that holds the
 * physical address of an MCLBYTES buffer; the device prefixes received
 * frames with struct iwi_hdr + struct iwi_frame.  There is no RX
 * descriptor length field: the payload length is iwi_frame.len.
 */
#define IWI_RX_RING_SLOT_STRIDE		4u	/* if_iwi.c: data->reg = IWI_CSR_RX_BASE + i * 4 */
#define IWI_RX_FRAME_HDR_SIZE		24u	/* layout: sizeof(struct iwi_frame) */
#define IWI_RX_FRAME_OFF_LEN		22u	/* layout: offsetof(struct iwi_frame, len) */

/* Ring descriptor DMA alignment used by the reference driver. */
#define IWI_RING_DMA_ALIGN		4u	/* if_iwi.c: bus_dma_tag_create(..., 4, 0, ...) */

/* struct iwi_tx_desc byte offsets (packed struct; wepkey[16]). */
#define IWI_TX_DESC_OFF_HDR		0u	/* layout: struct iwi_tx_desc.hdr */
#define IWI_TX_DESC_OFF_STATION		8u	/* layout: struct iwi_tx_desc.station */
#define IWI_TX_DESC_OFF_CMD		12u	/* layout: struct iwi_tx_desc.cmd */
#define IWI_TX_DESC_OFF_SEQ		13u	/* layout: struct iwi_tx_desc.seq */
#define IWI_TX_DESC_OFF_LEN		14u	/* layout: struct iwi_tx_desc.len */
#define IWI_TX_DESC_OFF_PRIORITY	16u	/* layout: struct iwi_tx_desc.priority */
#define IWI_TX_DESC_OFF_FLAGS		17u	/* layout: struct iwi_tx_desc.flags */
#define IWI_TX_DESC_OFF_XFLAGS		18u	/* layout: struct iwi_tx_desc.xflags */
#define IWI_TX_DESC_OFF_WEP_TXKEY	19u	/* layout: struct iwi_tx_desc.wep_txkey */
#define IWI_TX_DESC_OFF_WEPKEY		20u	/* layout: struct iwi_tx_desc.wepkey */
#define IWI_TX_DESC_OFF_RATE		36u	/* layout: struct iwi_tx_desc.rate */
#define IWI_TX_DESC_OFF_ANTENNA		37u	/* layout: struct iwi_tx_desc.antenna */
#define IWI_TX_DESC_OFF_WH		48u	/* layout: struct iwi_tx_desc.wh */
#define IWI_TX_DESC_OFF_IV		80u	/* layout: struct iwi_tx_desc.iv */
#define IWI_TX_DESC_OFF_EIV		84u	/* layout: struct iwi_tx_desc.eiv */
#define IWI_TX_DESC_OFF_NSEG		88u	/* layout: struct iwi_tx_desc.nseg */
#define IWI_TX_DESC_OFF_SEG_ADDR	92u	/* layout: struct iwi_tx_desc.seg_addr */
#define IWI_TX_DESC_OFF_SEG_LEN		116u	/* layout: struct iwi_tx_desc.seg_len */

/* ------------------------------------------------------------------ */
/* Descriptor header values (struct iwi_hdr)                           */
/* ------------------------------------------------------------------ */

#define IWI_HDR_TYPE_DATA		0u	/* iwi(4): IWI_HDR_TYPE_DATA */
#define IWI_HDR_TYPE_COMMAND		1u	/* iwi(4): IWI_HDR_TYPE_COMMAND */
#define IWI_HDR_TYPE_NOTIF		3u	/* iwi(4): IWI_HDR_TYPE_NOTIF */
#define IWI_HDR_TYPE_FRAME		9u	/* iwi(4): IWI_HDR_TYPE_FRAME */
#define IWI_HDR_FLAG_IRQ		0x04u	/* iwi(4): IWI_HDR_FLAG_IRQ */

/* ------------------------------------------------------------------ */
/* Data (TX) frame descriptor values                                   */
/* ------------------------------------------------------------------ */

#define IWI_DATA_CMD_TX			0x0bu	/* iwi(4): IWI_DATA_CMD_TX */
#define IWI_DATA_FLAG_SHPREAMBLE	0x04u	/* iwi(4): IWI_DATA_FLAG_SHPREAMBLE */
#define IWI_DATA_FLAG_NO_WEP		0x20u	/* iwi(4): IWI_DATA_FLAG_NO_WEP */
#define IWI_DATA_FLAG_NEED_ACK		0x80u	/* iwi(4): IWI_DATA_FLAG_NEED_ACK */
#define IWI_DATA_XFLAG_QOS		0x10u	/* iwi(4): IWI_DATA_XFLAG_QOS */

/* ------------------------------------------------------------------ */
/* Command codes (struct iwi_cmd_desc.type)                            */
/* ------------------------------------------------------------------ */

#define IWI_CMD_ENABLE			2u	/* iwi(4): IWI_CMD_ENABLE */
#define IWI_CMD_SET_CONFIG		6u	/* iwi(4): IWI_CMD_SET_CONFIG */
#define IWI_CMD_SET_ESSID		8u	/* iwi(4): IWI_CMD_SET_ESSID */
#define IWI_CMD_SET_MAC_ADDRESS		11u	/* iwi(4): IWI_CMD_SET_MAC_ADDRESS */
#define IWI_CMD_SET_RTS_THRESHOLD	15u	/* iwi(4): IWI_CMD_SET_RTS_THRESHOLD */
#define IWI_CMD_SET_FRAG_THRESHOLD	16u	/* iwi(4): IWI_CMD_SET_FRAG_THRESHOLD */
#define IWI_CMD_SET_POWER_MODE		17u	/* iwi(4): IWI_CMD_SET_POWER_MODE */
#define IWI_CMD_SET_WEP_KEY		18u	/* iwi(4): IWI_CMD_SET_WEP_KEY */
#define IWI_CMD_SCAN			20u	/* iwi(4): IWI_CMD_SCAN */
#define IWI_CMD_ASSOCIATE		21u	/* iwi(4): IWI_CMD_ASSOCIATE */
#define IWI_CMD_SET_RATES		22u	/* iwi(4): IWI_CMD_SET_RATES */
#define IWI_CMD_ABORT_SCAN		23u	/* iwi(4): IWI_CMD_ABORT_SCAN */
#define IWI_CMD_SET_WME_PARAMS		25u	/* iwi(4): IWI_CMD_SET_WME_PARAMS */
#define IWI_CMD_SCAN_EXT		26u	/* iwi(4): IWI_CMD_SCAN_EXT */
#define IWI_CMD_SET_OPTIE		31u	/* iwi(4): IWI_CMD_SET_OPTIE */
#define IWI_CMD_DISABLE			33u	/* iwi(4): IWI_CMD_DISABLE */
#define IWI_CMD_SET_IV			34u	/* iwi(4): IWI_CMD_SET_IV */
#define IWI_CMD_SET_TX_POWER		35u	/* iwi(4): IWI_CMD_SET_TX_POWER */
#define IWI_CMD_SET_SENSITIVITY		42u	/* iwi(4): IWI_CMD_SET_SENSITIVITY */
#define IWI_CMD_SET_WMEIE		84u	/* iwi(4): IWI_CMD_SET_WMEIE */

/* ------------------------------------------------------------------ */
/* Command arguments                                                   */
/* ------------------------------------------------------------------ */

/* IWI_CMD_SET_POWER_MODE */
#define IWI_POWER_MODE_CAM		0u	/* iwi(4): IWI_POWER_MODE_CAM */
#define IWI_POWER_MODE_PSP		3u	/* iwi(4): IWI_POWER_MODE_PSP */
#define IWI_POWER_MODE_MAX		5u	/* iwi(4): IWI_POWER_MODE_MAX */

/* mode fields (11a/11b/11g) */
#define IWI_MODE_11A			0u	/* iwi(4): IWI_MODE_11A */
#define IWI_MODE_11B			1u	/* iwi(4): IWI_MODE_11B */
#define IWI_MODE_11G			2u	/* iwi(4): IWI_MODE_11G */

/* IWI_CMD_ASSOCIATE: auth */
#define IWI_AUTH_OPEN			0u	/* iwi(4): IWI_AUTH_OPEN */
#define IWI_AUTH_SHARED			1u	/* iwi(4): IWI_AUTH_SHARED */
#define IWI_AUTH_NONE			3u	/* iwi(4): IWI_AUTH_NONE */

/* IWI_CMD_ASSOCIATE: type */
#define IWI_HC_ASSOC			0u	/* iwi(4): IWI_HC_ASSOC */
#define IWI_HC_REASSOC			1u	/* iwi(4): IWI_HC_REASSOC */
#define IWI_HC_DISASSOC			2u	/* iwi(4): IWI_HC_DISASSOC */
#define IWI_HC_IBSS_START		3u	/* iwi(4): IWI_HC_IBSS_START */
#define IWI_HC_IBSS_RECONF		4u	/* iwi(4): IWI_HC_IBSS_RECONF */
#define IWI_HC_DISASSOC_QUIET		5u	/* iwi(4): IWI_HC_DISASSOC_QUIET */

/* IWI_CMD_ASSOCIATE: policy */
#define IWI_POLICY_WME			1u	/* iwi(4): IWI_POLICY_WME */
#define IWI_POLICY_WPA			2u	/* iwi(4): IWI_POLICY_WPA */

/* IWI_CMD_SET_CONFIG: antenna diversity */
#define IWI_ANTENNA_AUTO		0u	/* iwi(4): IWI_ANTENNA_AUTO */
#define IWI_ANTENNA_A			1u	/* iwi(4): IWI_ANTENNA_A */
#define IWI_ANTENNA_SLOWDIV		2u	/* iwi(4): IWI_ANTENNA_SLOWDIV */
#define IWI_ANTENNA_B			3u	/* iwi(4): IWI_ANTENNA_B */

/* IWI_CMD_SET_RATES */
#define IWI_RATESET_TYPE_NEGOTIATED	0u	/* iwi(4): IWI_RATESET_TYPE_NEGOTIATED */
#define IWI_RATESET_TYPE_SUPPORTED	1u	/* iwi(4): IWI_RATESET_TYPE_SUPPORTED */
#define IWI_RATESET_SIZE		12u	/* iwi(4): IWI_RATESET_SIZE */

/* IWI_CMD_SET_TX_POWER */
#define IWI_TXPOWER_MAX			20u	/* iwi(4): IWI_TXPOWER_MAX */

/* IWI_CMD_SCAN / IWI_CMD_SCAN_EXT */
#define IWI_SCAN_CHANNELS		54u	/* iwi(4): IWI_SCAN_CHANNELS */
#define IWI_CHAN_5GHZ			0u	/* iwi(4): IWI_CHAN_5GHZ (0 << 6) */
#define IWI_CHAN_2GHZ			64u	/* iwi(4): IWI_CHAN_2GHZ (1 << 6) */
#define IWI_SCAN_TYPE_PASSIVE_STOP	0u	/* iwi(4): IWI_SCAN_TYPE_PASSIVE_STOP */
#define IWI_SCAN_TYPE_PASSIVE		1u	/* iwi(4): IWI_SCAN_TYPE_PASSIVE */
#define IWI_SCAN_TYPE_DIRECTED		2u	/* iwi(4): IWI_SCAN_TYPE_DIRECTED */
#define IWI_SCAN_TYPE_BROADCAST		3u	/* iwi(4): IWI_SCAN_TYPE_BROADCAST */
#define IWI_SCAN_TYPE_BDIRECTED		4u	/* iwi(4): IWI_SCAN_TYPE_BDIRECTED */
#define IWI_SCAN_TYPES			5u	/* iwi(4): IWI_SCAN_TYPES */

/* IWI_CMD_SET_WEP_KEY */
#define IWI_WEP_KEY_CMD_SETKEY		0x08u	/* iwi(4): IWI_WEP_KEY_CMD_SETKEY */

/* IWI_CMD_SET_SENSITIVITY */
#define IWI_RSSI_TO_DBM			112u	/* iwi(4): IWI_RSSI_TO_DBM */

/* ------------------------------------------------------------------ */
/* EEPROM access (indirect memory window + bit-banged control)         */
/* ------------------------------------------------------------------ */

#define IWI_MEM_EEPROM_EVENT		0x00300004u	/* iwi(4): IWI_MEM_EEPROM_EVENT */
#define IWI_MEM_EEPROM_CTL		0x00300040u	/* iwi(4): IWI_MEM_EEPROM_CTL */

#define IWI_EEPROM_MAC			0x21u	/* iwi(4): IWI_EEPROM_MAC */
#define IWI_EEPROM_NIC			0x25u	/* iwi(4): IWI_EEPROM_NIC */
#define IWI_EEPROM_SKU			0x25u	/* iwi(4): IWI_EEPROM_SKU */
#define IWI_EEPROM_DELAY		1u	/* iwi(4): IWI_EEPROM_DELAY (us) */

#define IWI_EEPROM_C			(1u << 0)	/* iwi(4): IWI_EEPROM_C */
#define IWI_EEPROM_S			(1u << 1)	/* iwi(4): IWI_EEPROM_S */
#define IWI_EEPROM_D			(1u << 2)	/* iwi(4): IWI_EEPROM_D */
#define IWI_EEPROM_Q			(1u << 4)	/* iwi(4): IWI_EEPROM_Q */

#define IWI_EEPROM_SHIFT_D		2u	/* iwi(4): IWI_EEPROM_SHIFT_D */
#define IWI_EEPROM_SHIFT_Q		4u	/* iwi(4): IWI_EEPROM_SHIFT_Q */

/* ------------------------------------------------------------------ */
/* Descriptor field helpers (little-endian, no includes beyond stdint) */
/* ------------------------------------------------------------------ */

/*
 * Assemble/parse the 4-byte descriptor header word described by
 * struct iwi_hdr { uint8_t type, seq, flags, reserved; }.
 * The hardware reads the header as little-endian bytes, so the word is
 * type | seq << 8 | flags << 16.
 */
static inline uint32_t
iwi_hdr_word(uint8_t type, uint8_t seq, uint8_t flags)
{
	return (uint32_t)type | ((uint32_t)seq << 8) | ((uint32_t)flags << 16);
}

static inline uint8_t
iwi_hdr_type(uint32_t word)
{
	return (uint8_t)(word & 0xffu);
}

static inline uint8_t
iwi_hdr_seq(uint32_t word)
{
	return (uint8_t)((word >> 8) & 0xffu);
}

static inline uint8_t
iwi_hdr_flags(uint32_t word)
{
	return (uint8_t)((word >> 16) & 0xffu);
}

/* struct iwi_tx_desc.len: little-endian uint16_t at offset 14. */
static inline void
iwi_tx_desc_set_len(uint8_t *desc, uint16_t len)
{
	desc[IWI_TX_DESC_OFF_LEN + 0] = (uint8_t)(len & 0xffu);
	desc[IWI_TX_DESC_OFF_LEN + 1] = (uint8_t)((len >> 8) & 0xffu);
}

static inline uint16_t
iwi_tx_desc_len(const uint8_t *desc)
{
	return (uint16_t)((uint16_t)desc[IWI_TX_DESC_OFF_LEN + 0] |
	    (uint16_t)((uint16_t)desc[IWI_TX_DESC_OFF_LEN + 1] << 8));
}

/*
 * struct iwi_frame.len: little-endian uint16_t at offset 22 of the
 * per-frame header that follows the 4-byte struct iwi_hdr.
 */
static inline uint16_t
iwi_rx_frame_len(const uint8_t *frame)
{
	return (uint16_t)((uint16_t)frame[IWI_RX_FRAME_OFF_LEN + 0] |
	    (uint16_t)((uint16_t)frame[IWI_RX_FRAME_OFF_LEN + 1] << 8));
}

#ifdef __cplusplus
}
#endif

#endif /* IWI_REGS_H */
