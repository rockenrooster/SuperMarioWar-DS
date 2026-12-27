/* The ARM7 half of the local wireless link (src/net/LinkShared.h has the
 * design), from the owner's Smash64DS_Port. Unlike there it is linked straight
 * into our ARM7: net7Init() only registers a PXI handler, the ARM9's ATTACH
 * starts the thread, START powers the radio, so offline play never touches it.
 *
 * One thread owns the radio: START brings calico's Mitsumi driver up, STOP
 * shuts it down, KICK drains the TX ring. Received frames are read on the
 * driver's own thread by our RX drain (net7_mwl_rx.c, which replaces calico's)
 * and copied into the RX ring. */
#include <calico.h>
#include <calico/dev/mwl.h>
#include <calico/dev/netbuf.h>
#include <calico/dev/wlan.h>
#include <string.h>

#include "LinkShared.h"
#include "net7.h"

/* Calico 1.2.0 internals (source/nds/netbuf.c, source/dev/mwl/common.h). The
 * driver takes data frames only while the station is associated
 * (MwlState.status == Class3); there is no access point here, so the radio
 * thread sets that state itself once the driver is started. */
#include "calico_mwl_common.h"
extern void _netbufPrvInitPools(void *start, const u16 *tx_counts, const u16 *rx_counts);

#define NET7_MAIL_SLOTS 16u
static Thread s_net7Thread;
static Mailbox s_net7Mailbox;
static u32 s_net7MailSlots[NET7_MAIL_SLOTS];
alignas(8) static u8 s_net7Stack[2048];
static u8 s_net7Mac[6];
static volatile bool s_net7RadioOn;
static bool s_net7TxBlocked;
static const u8 kNet7Bssid[6] = NET_BSSID_INIT;

/* Packet buffers: the driver's subpools are 128/256/512/1024/2048 bytes.
 * Frames are at most 24 + NET_MAX_PAYLOAD = 256 bytes. Only TX uses the
 * pool: the RX drain reads into its own static buffer and never allocates. */
static const u16 kNet7TxCounts[5] = { 0, 6, 0, 0, 0 };
static const u16 kNet7RxCounts[5] = { 0, 0, 0, 0, 0 };
#define NET7_POOL_BYTES (6u * (sizeof(NetBuf) + 256u))
alignas(4) static u8 s_net7PoolMem[NET7_POOL_BYTES];

static inline void net7Barrier(void)
{
    __asm__ volatile("" ::: "memory");
}

static inline void net7Stat(u32 index)
{
    gNetShared->stats[index]++;
}

/* --- RX: driver thread -> ring -> ARM9 ---------------------------------- */

static bool net7RxPush(const u8 *src, const u8 *data, u32 len)
{
    NetShared *sh = gNetShared;
    const u32 size = NET_RX_RING_SIZE;
    const u32 need = (NET_RX_HDR_BYTES + len + 3u) & ~3u;
    u32 head = sh->rx_head;
    const u32 tail = sh->rx_tail;
    u32 at = head;

    if (head >= tail)
    {
        if ((size - head) > need || ((size - head) == need && tail != 0u))
        {
            at = head;
        }
        else if (tail > need)
        {
            *(volatile u16 *)&sh->rx_ring[head] = NET_RING_WRAP;
            at = 0u;
        }
        else
        {
            return false;
        }
    }
    else if ((tail - head) <= need)
    {
        return false;
    }
    {
        u8 *rec = &sh->rx_ring[at];
        rec[0] = (u8)len;
        rec[1] = (u8)(len >> 8);
        rec[2] = 0u;
        rec[3] = 0u;
        memcpy(rec + 4, src, 6);
        rec[10] = 0u;
        rec[11] = 0u;
        memcpy(rec + NET_RX_HDR_BYTES, data, len);
    }
    net7Barrier();
    head = at + need;
    sh->rx_head = (head == size) ? 0u : head;
    return true;
}

/* One received data frame (802.11 header + payload), from the RX drain on the
 * driver's thread: a game frame from another console goes into the ring. */
void net7RxFrame(const void *frame, u32 len)
{
    const WlanMacHdr *hdr = (const WlanMacHdr *)frame;

    if (len > sizeof(WlanMacHdr) && len <= sizeof(WlanMacHdr) + NET_MAX_PAYLOAD &&
        hdr->fc.type == WlanFrameType_Data && hdr->fc.from_ds && !hdr->fc.to_ds &&
        memcmp(hdr->tx_addr, kNet7Bssid, 6) == 0 &&
        memcmp(hdr->xtra_addr, s_net7Mac, 6) != 0)
    {
        if (net7RxPush(hdr->xtra_addr, (const u8 *)(hdr + 1), len - sizeof(WlanMacHdr)))
            net7Stat(NET_STAT_RX_FRAMES);
        else
            net7Stat(NET_STAT_RX_RING_FULL);
    }
    else
    {
        net7Stat(NET_STAT_RX_FOREIGN);
    }
}

/* Any other frame the MAC passed (another station's management traffic, a
 * beacon, a control frame): skipped unread. */
void net7RxSkipped(void)
{
    net7Stat(NET_STAT_RX_FOREIGN);
}

/* The drain met a cursor or length that is not a frame and skipped to the
 * write cursor (net7_mwl_rx.c). */
void net7RxResync(void)
{
    net7Stat(NET_STAT_RX_RESYNC);
}

/* --- TX: ARM9 ring -> driver ------------------------------------------- */

static void net7TxDone(void *arg, MwlTxEvent evt, MwlDataTxHdr *hdr)
{
    (void)arg;
    (void)hdr;
    switch (evt)
    {
    case MwlTxEvent_Done:
        net7Stat(NET_STAT_TX_SENT);
        break;
    case MwlTxEvent_Error:
        net7Stat(NET_STAT_TX_ERRORS);
        break;
    case MwlTxEvent_Dropped:
        net7Stat(NET_STAT_TX_DROPPED);
        break;
    default:
        return;
    }
    /* A buffer came back: resume a drain that ran out of them. */
    if (s_net7TxBlocked)
    {
        s_net7TxBlocked = false;
        mailboxTrySend(&s_net7Mailbox, NET_CMD(NET_CMD_KICK, 0));
    }
}

static void net7TxDrain(void)
{
    NetShared *sh = gNetShared;
    u32 tail = sh->tx_tail;

    while (s_net7RadioOn && tail != sh->tx_head)
    {
        const u8 *rec = &sh->tx_ring[tail];
        const u32 len = (u32)rec[0] | ((u32)rec[1] << 8);
        NetBuf *nb;
        WlanMacHdr *hdr;

        if (len == NET_RING_WRAP)
        {
            tail = 0u;
            sh->tx_tail = tail;
            continue;
        }
        if (len == 0u || len > NET_MAX_PAYLOAD)
        {
            /* Corrupt ring: drop everything queued. */
            net7Stat(NET_STAT_TX_DROPPED);
            sh->tx_tail = sh->tx_head;
            return;
        }
        nb = netbufAlloc(sizeof(WlanMacHdr), len, NetBufPool_Tx);
        if (nb == NULL)
        {
            net7Stat(NET_STAT_TX_NO_BUFFER);
            s_net7TxBlocked = true;
            return;
        }
        memcpy(netbufGet(nb), rec + NET_TX_HDR_BYTES, len);
        hdr = netbufPushHeaderType(nb, WlanMacHdr);
        memset(hdr, 0, sizeof(*hdr));
        hdr->fc.type = WlanFrameType_Data;
        hdr->fc.from_ds = 1;
        memset(hdr->rx_addr, 0xFF, 6);
        memcpy(hdr->tx_addr, kNet7Bssid, 6);
        memcpy(hdr->xtra_addr, s_net7Mac, 6);
        mwlDevTx(0, nb, net7TxDone, NULL);

        tail += (NET_TX_HDR_BYTES + len + 3u) & ~3u;
        if (tail >= NET_TX_RING_SIZE)
            tail = 0u;
        net7Barrier();
        sh->tx_tail = tail;
    }
}

/* --- Radio lifecycle ----------------------------------------------------- */

static void net7RadioStart(u32 channel)
{
    NetShared *sh = gNetShared;
    MwlMlmeCallbacks *cb;
    ArmIrqState st;

    if (s_net7RadioOn)
        return;
    if (!mwlCalibLoad())
    {
        sh->error = NET_ERR_CALIB;
        sh->state = NET_LINK_ERROR;
        return;
    }
    if (channel < 1u || channel > 13u ||
        !(mwlGetCalibData()->enabled_ch_mask & (1u << channel)))
    {
        sh->error = NET_ERR_CHANNEL;
        sh->state = NET_LINK_ERROR;
        return;
    }
    memcpy(s_net7Mac, mwlGetCalibData()->mac_addr, 6);
    memcpy((void *)sh->mac, s_net7Mac, 6);

    /* As calico's ntrwifiInit: a DSi in DSi mode has two radios. The lid
     * policy belongs to the ARM9 (src/net/Link.cpp). */
    if (systemIsTwlMode())
        gpioSetWlModule(GpioWlModule_Mitsumi);
    pmSetPowerLed(PmLedMode_BlinkFast);
    pmPowerOn(POWCNT_WL_MITSUMI);
    REG_EXMEMCNT2 = 0x30;

    mwlDevWakeUp();
    mwlDevReset();
    mwlDevSetMode(MwlMode_Infra);
    mwlDevSetChannel(channel);
    mwlDevSetBssid(kNet7Bssid);
    cb = mwlMlmeGetCallbacks();
    memset(cb, 0, sizeof(*cb));
    mwlDevStart();

    st = armIrqLockByPsr();
    s_mwlState.status = MwlStatus_Class3;
    armIrqUnlockByPsr(st);

    s_net7RadioOn = true;
    s_net7TxBlocked = false;
    sh->error = 0u;
    sh->state = NET_LINK_RUNNING;
    net7TxDrain();
}

static void net7RadioStop(void)
{
    NetShared *sh = gNetShared;

    if (!s_net7RadioOn)
        return;
    mwlDevStop();
    mwlDevShutdown();
    pmPowerOff(POWCNT_WL_MITSUMI);
    pmSetPowerLed(PmLedMode_Steady);
    s_net7RadioOn = false;
    sh->tx_tail = sh->tx_head;
    sh->state = NET_LINK_ATTACHED;
}

static int net7Thread(void *arg)
{
    (void)arg;
    _netbufPrvInitPools(s_net7PoolMem, kNet7TxCounts, kNet7RxCounts);
    gNetShared->state = NET_LINK_ATTACHED;
    for (;;)
    {
        const u32 word = mailboxRecv(&s_net7Mailbox);
        const u32 arg_bits = word >> 4;

        switch (word & 0xFu)
        {
        case NET_CMD_START:
            net7RadioStart(arg_bits);
            break;
        case NET_CMD_STOP:
            net7RadioStop();
            break;
        case NET_CMD_KICK:
            net7TxDrain();
            break;
        default:
            break;
        }
    }
    return 0;
}

/* --- Entry points --------------------------------------------------------- */

/* IRQ context. */
static void net7PxiHandler(void *user, u32 word)
{
    static bool attached;

    (void)user;
    if ((word & 0xFu) != NET_CMD_ATTACH)
    {
        if (attached)
            mailboxTrySend(&s_net7Mailbox, word);
        return;
    }
    if (gNetShared->magic != NET_SHARED_MAGIC)
        return;
    if (attached)
    {
        /* A later session: the ARM9 cleared the shared block. */
        if (!s_net7RadioOn)
            gNetShared->state = NET_LINK_ATTACHED;
        return;
    }
    attached = true;
    mailboxPrepare(&s_net7Mailbox, s_net7MailSlots, NET7_MAIL_SLOTS);
    threadPrepare(&s_net7Thread, net7Thread, NULL,
                  &s_net7Stack[sizeof(s_net7Stack)], 0x12);
    threadStart(&s_net7Thread);
}

/* The program is exiting (L+R+START+SELECT, or either CPU left main): the
 * radio must be off before the next program runs. Thread context. */
static void net7PmEvent(void *user, PmEvent event)
{
    unsigned i;

    (void)user;
    if (event != PmEvent_OnReset || !s_net7RadioOn)
        return;
    mailboxTrySend(&s_net7Mailbox, NET_CMD(NET_CMD_STOP, 0));
    for (i = 0u; i < 50u && s_net7RadioOn; i++)
        threadSleep(10000);
}

void net7Init(void)
{
    static PmEventCookie cookie;

    pmAddEventHandler(&cookie, net7PmEvent, NULL);
    pxiSetHandler((PxiChannel)NET_PXI_CHANNEL, net7PxiHandler, NULL);
}
