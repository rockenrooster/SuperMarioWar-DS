/* The contract between the two halves of the local wireless link: the ARM9's
 * src/net/Link.cpp and the ARM7's src/arm7/net7_radio.c. Plain C, both sides.
 * Adapted from the owner's Smash64DS_Port (include/nds/nds_net_link.h).
 *
 * RADIO. Calico's Mitsumi driver (mwl) runs in infrastructure mode under a
 * game BSSID with no access point: each console broadcasts data frames marked
 * FromDS under that BSSID, which the receive filter of that mode accepts, and
 * the ARM7 marks the station associated so the driver takes and gives frames.
 *
 * MEMORY. Two packet rings in high main RAM, at 0x02FFA000. Verified against
 * calico 1.2.0:
 *  - ARM7: ds7.ld ends the ARM7's main RAM at 0x02FF4000, so a normally
 *    linked ARM7 never places anything here;
 *  - ARM9: crt0SetupMPU's region 4 (0x02FF0000, 64 KB) is not cacheable, so no
 *    cache maintenance is needed. The ARM9's own DTCM covers 0x02FF0000-
 *    0x02FF3FFF, which is why the rings cannot sit lower in that window;
 *  - the owner of these bytes is the homebrew loader's return stub (32 KB at
 *    0x02FF4000). Link.cpp saves them before a session and puts them back
 *    after it, so returning to the loader menu keeps working. */
#ifndef SMW_NET_LINK_SHARED_H
#define SMW_NET_LINK_SHARED_H

#include <stdint.h>

#define NET_SHARED_ADDR     0x02FFA000u
#define NET_SHARED_SIZE     0x2000u
#define NET_SHARED_MAGIC    0x4C574D53u /* "SMWL" */

#define NET_PXI_CHANNEL     25u         /* calico PxiChannel_User2 */

/* PXI words, ARM9 -> ARM7: command in bits 0..3, argument above. */
#define NET_CMD_ATTACH      1u  /* shared block is ready: start the radio thread */
#define NET_CMD_START       2u  /* argument: channel 1..13 */
#define NET_CMD_STOP        3u
#define NET_CMD_KICK        4u  /* the TX ring has new packets */
#define NET_CMD(cmd, arg)   (((uint32_t)(cmd) & 0xFu) | ((uint32_t)(arg) << 4))

/* NetShared.state, written by the ARM7. */
#define NET_LINK_ATTACHED   1u  /* thread running, radio off */
#define NET_LINK_RUNNING    2u  /* radio on */
#define NET_LINK_ERROR      3u

/* NetShared.error */
#define NET_ERR_CALIB       1u  /* no Mitsumi calibration data */
#define NET_ERR_CHANNEL     2u  /* channel not enabled by the firmware */

/* 24-byte 802.11 header + this fits the driver's 256-byte packet buffers. */
#define NET_MAX_PAYLOAD     232u

#define NET_TX_RING_SIZE    2048u
#define NET_RX_RING_SIZE    5888u

/* Records are 4-byte aligned: u16 payload length, u16 zero, then (RX only) the
 * sender's MAC and 2 bytes of padding, then the payload. A length of 0xFFFF
 * marks the unused tail before a wrap. */
#define NET_RING_WRAP       0xFFFFu
#define NET_RX_HDR_BYTES    12u
#define NET_TX_HDR_BYTES    4u

/* Locally administered, unicast: 02:"SMWDS". Not Smash64DS's. */
#define NET_BSSID_INIT      { 0x02, 0x53, 0x4D, 0x57, 0x44, 0x53 }

enum {
    NET_STAT_TX_SENT = 0,
    NET_STAT_TX_DROPPED,
    NET_STAT_TX_ERRORS,
    NET_STAT_TX_NO_BUFFER,
    NET_STAT_RX_FRAMES,
    NET_STAT_RX_RING_FULL,
    NET_STAT_RX_FOREIGN,
    NET_STAT_RX_RESYNC,
    NET_STAT_COUNT
};

typedef struct NetShared {
    uint32_t magic;               /* ARM9, before attach */
    volatile uint32_t state;      /* ARM7 */
    volatile uint32_t error;      /* ARM7 */
    volatile uint8_t mac[8];      /* ARM7, once running (6 used) */
    volatile uint32_t tx_head;    /* ARM9 produces */
    volatile uint32_t tx_tail;    /* ARM7 consumes */
    volatile uint32_t rx_head;    /* ARM7 produces */
    volatile uint32_t rx_tail;    /* ARM9 consumes */
    volatile uint32_t stats[NET_STAT_COUNT];
    uint8_t tx_ring[NET_TX_RING_SIZE];
    uint8_t rx_ring[NET_RX_RING_SIZE];
} NetShared;

#ifdef __cplusplus
static_assert(sizeof(NetShared) <= NET_SHARED_SIZE, "net shared block too large");
#else
_Static_assert(sizeof(NetShared) <= NET_SHARED_SIZE, "net shared block too large");
#endif

#define gNetShared ((NetShared *)NET_SHARED_ADDR)

#endif
