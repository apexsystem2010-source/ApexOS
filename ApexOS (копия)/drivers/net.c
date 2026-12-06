#include "types.h"
#include "lib.h"
#include "io.h"
#include "tui.h"
#include "net.h"
#include "drivers.h"

/* net.h declares handlers with const u8[4]; kernel headers use u8[4] too. */
#include "net_reg.h"

/* ============================================================
 * e1000 (Intel 82540EM/QEMU default NIC) + minimal IPv4 stack
 * ============================================================ */

#define PCI_CONFIG_ADDR 0xCF8
#define PCI_CONFIG_DATA 0xCFC
#define E1000_VENDOR    0x8086
#define E1000_DEV       0x100E

static struct {
    u16 io;              /* BAR0 port base */
    u8  mac[6];
    u8  ip[4], gw[4], mask[4];
    bool up;
    u32 tx_cur;
    u8  tx_buf[16][2048];
    u32 rx_cur;
    u64 rx_count, tx_count;
    u32 rx_len;
    u8 rx_frame[NET_MAX_PACKET];
} nic;

/* Registers (QEMU e1000) */
#define R_CTRL    0x0000
#define R_STATUS  0x0008
#define R_ICR     0x00C0
#define R_IMR     0x00D0
#define R_RCTL    0x0100
#define R_TCTL    0x0400
#define R_TIPG    0x0410
#define R_RDBAL   0x2800
#define R_RDBAH   0x2804
#define R_RDLEN   0x2808
#define R_RDH     0x2810
#define R_RDT     0x2818
#define R_TDBAL   0x3800
#define R_TDBAH   0x3804
#define R_TDLEN   0x3808
#define R_TDH     0x3810
#define R_TDT     0x3818
#define R_MTA     0x5200
#define R_RAL0    0x5400
#define R_RAH0    0x5404

/* QEMU's e1000 exposes the register file as MMIO in BAR0 and returns
 * ~0 from the I/O window on some machine types; use the memory window. */
static volatile u8 *nic_mmio;
static inline u32 ee_rd(u32 reg) { return *(volatile u32 *)(nic_mmio + reg); }
static inline void ee_wr(u32 reg, u32 v) { *(volatile u32 *)(nic_mmio + reg) = v; }

/* ---- descriptors in low memory (static buffers, identity mapped) ---- */
/* Descriptor rings are DMA'd by the card: they must live in .bss at a
 * 16-byte aligned address and be accessed through volatile pointers so the
 * compiler cannot cache status between the doorbell and the completion poll. */
typedef struct { u64 addr; u16 len; u16 csum; u8 status; u8 cmd; u16 special; } PACKED e1000_rx_desc;
typedef struct { u64 addr; u16 len; u8 cso; u8 cmd; u8 status; u8 css; u16 special; } PACKED e1000_tx_desc;

#define RX_COUNT 8
#define TX_COUNT 16
/* e1000 requires 16-byte alignment for descriptor rings; ALIGNED(16) on a
 * static array is honoured by the linker only if the section is aligned, so
 * clamp both rings to their natural 16-byte boundary explicitly. */
static e1000_rx_desc rx_ring[RX_COUNT] ALIGNED(16);
static e1000_tx_desc tx_ring[TX_COUNT] ALIGNED(16);

/* Descriptors must be 16-byte aligned and 16 bytes each. */
static u8 rx_buffers[RX_COUNT][2048] ALIGNED(16);

static u32 pci_read(u8 bus, u8 slot, u8 func, u8 off) {
    u32 addr = 0x80000000u | ((u32)bus << 16) | ((u32)slot << 11) | ((u32)func << 8) | (off & 0xFC);
    outl(PCI_CONFIG_ADDR, addr);
    return inl(PCI_CONFIG_DATA);
}

static bool e1000_probe(void) {
    for (u8 bus = 0; bus < 4; ++bus)
        for (u8 slot = 0; slot < 32; ++slot) {
            u32 id = pci_read(bus, 0, slot, 0);
            if ((id & 0xFFFF) == E1000_VENDOR && (id >> 16) == E1000_DEV) {
                u32 bar0 = pci_read(bus, 0, slot, 0x10);
                u32 bar1 = pci_read(bus, 0, slot, 0x14);
                { char h[16]; serial_write("[net] bar0="); itoa_hex(bar0,8,h); serial_write(h);
                  serial_write(" bar1="); itoa_hex(bar1,8,h); serial_write(h); serial_write("\n"); }
                /* Prefer MMIO BAR0; fall back to the I/O window if unset. */
                nic_mmio = (volatile u8 *)(u64)(bar0 & 0xFFFFFFF0u);
                nic.io = (u16)((bar1 & 0x1) ? (bar1 & 0xFFFC) : (bar0 & 0xFFFC));
                /* enable bus mastering + I/O space */
                u32 cmd = pci_read(bus, 0, slot, 0x04);
                cmd |= 0x7;    /* I/O + memory + bus master */
                /* Disable MSI: QEMU ethernet enables it by default and without
                 * a handler MSI storms instead of going through IRQ11. */
                if (pci_read(bus, 0, slot, 0x34) & 0x80) {
                    u8 cap = (u8)(pci_read(bus, 0, slot, 0x34) & 0xFC);
                    for (int guard = 0; guard < 8 && cap; ++guard) {
                        u32 cw = pci_read(bus, 0, slot, cap);
                        u8 id = (u8)(cw & 0xFF);
                        if (id == 0x05) {
                            outl(PCI_CONFIG_ADDR, 0x80000000u | ((u32)bus << 16) |
                                 ((u32)slot << 11) | (u32)(cap + 2));
                            outl(PCI_CONFIG_DATA, 0);
                            break;
                        }
                        cap = (u8)((cw >> 8) & 0xFC);
                    }
                }
                outl(PCI_CONFIG_ADDR, 0x80000000u | ((u32)bus << 16) | ((u32)slot << 11) | 0x04);
                outl(PCI_CONFIG_DATA, cmd);
                u32 irq = pci_read(bus, 0, slot, 0x3C) & 0xFF;
                serial_write("[net] e1000 found, io=0x"); {
                    char h[8]; itoa_hex(nic.io, 4, h); serial_write(h);
                }
                serial_write(" irq="); {
                    char h[8]; itoa_hex(irq, 2, h); serial_write(h);
                }
                serial_write("\n");
                return true;
            }
        }
    return false;
}

static void e1000_reset(void) {
    /* Poll CTRL twice before touching it: if the device answers ~0 the I/O
     * window is dead and every later write would be a no-op. */
    u32 before = ee_rd(R_CTRL);
    { char h[16]; serial_write("[net] pre-reset CTRL="); itoa_hex(before,8,h); serial_write(h); serial_write("\n"); }
    ee_wr(R_IMR, 0xFFFFFFFFu);                       /* mask everything */
    ee_wr(R_CTRL, ee_rd(R_CTRL) | (1u << 26) | (1u << 25));   /* RST + PHY RST */
    for (int i = 0; i < 200000 && (ee_rd(R_CTRL) & (1u << 26)); ++i) io_wait();
    /* CTRL: SLU (bit 6) | ASDE (bit 5) | ILOS (bit 3). Do NOT set LRST/VME. */
    ee_wr(R_CTRL, (1u << 6) | (1u << 5) | (1u << 3));
    { char h[16]; serial_write("[net] post-reset CTRL="); itoa_hex(ee_rd(R_CTRL),8,h); serial_write(h); serial_write("\n"); }
}

static void e1000_init(void) {
    e1000_reset();
    ee_wr(R_IMR, 0);
    for (u32 i = 0; i < 128; ++i) ee_wr(R_MTA + i * 4, 0);  /* multicast table */
    /* MAC address: read from RAL/RAH */
    u32 ral = ee_rd(R_RAL0), rah = ee_rd(R_RAH0);
    nic.mac[0] = (u8)ral; nic.mac[1] = (u8)(ral >> 8); nic.mac[2] = (u8)(ral >> 16);
    nic.mac[3] = (u8)(ral >> 24); nic.mac[4] = (u8)rah; nic.mac[5] = (u8)(rah >> 8);
    /* QEMU gives 52:54:00:12:34:56 only after RST; if the reset window was
     * missed (CTRL.RST clears itself fast), fall back to a fixed local MAC. */
    if (nic.mac[0] == 0xFF && nic.mac[1] == 0xFF) {
        nic.mac[0] = 0x52; nic.mac[1] = 0x54; nic.mac[2] = 0x00;
        nic.mac[3] = 0x12; nic.mac[4] = 0x34; nic.mac[5] = 0x56;
    }
    { char h[8]; serial_write("[net] mac="); for (int i = 0; i < 6; ++i) { itoa_hex(nic.mac[i], 2, h); serial_write(h); serial_write(i < 5 ? ":" : "\n"); } }
    /* write back so the card accepts frames for this MAC */
    ee_wr(R_RAL0, (u32)nic.mac[0] | ((u32)nic.mac[1] << 8) | ((u32)nic.mac[2] << 16) | ((u32)nic.mac[3] << 24));
    ee_wr(R_RAH0, (1u << 31) | (u32)nic.mac[4] | ((u32)nic.mac[5] << 8));

    memset(rx_ring, 0, sizeof(rx_ring));
    for (int i = 0; i < RX_COUNT; ++i) {
        rx_ring[i].addr = (u64)rx_buffers[i];
        rx_ring[i].status = 0;
    }
    ee_wr(R_RDBAL, (u32)(u64)rx_ring);
    ee_wr(R_RDBAH, (u32)(((u64)rx_ring) >> 32));
    ee_wr(R_RDLEN, sizeof(rx_ring));
    ee_wr(R_RDH, 0);
    ee_wr(R_RDT, RX_COUNT - 1);
    nic.rx_cur = 0;

    memset(tx_ring, 0, sizeof(tx_ring));
    for (int i = 0; i < TX_COUNT; ++i) tx_ring[i].status = 0;
    ee_wr(R_TDBAL, (u32)(u64)tx_ring);
    ee_wr(R_TDBAH, (u32)(((u64)tx_ring) >> 32));
    ee_wr(R_TDLEN, sizeof(tx_ring));
    ee_wr(R_TDH, 0);

    /* Write CTRL.SLU and verify the register actually holds the value. */
    { char h[16]; serial_write("[net] after-init CTRL="); itoa_hex(ee_rd(R_CTRL),8,h); serial_write(h);
      serial_write(" read-back test="); ee_wr(0x0108, 0x12345678); itoa_hex(ee_rd(0x0108),8,h); serial_write(h); serial_write("\n"); }
    if (ee_rd(R_CTRL) == 0xFFFFFFFFu) serial_write("[net] MMIO not decoding\n");
    ee_wr(R_RCTL, (1u << 1) | (1u << 15) | (1u << 4) | (1u << 26));  /* EN, BAM, UPE, SECRC, MPE */
    { char h[16]; serial_write("[net] CTRL="); itoa_hex(ee_rd(R_CTRL),8,h); serial_write(h);
      serial_write(" STATUS="); itoa_hex(ee_rd(R_STATUS),8,h); serial_write(h); serial_write("\n"); }
    /* legacy RX buffer size 2048 (bits 16..17 = 00) and no short-packet filter */
    ee_wr(R_TCTL, (1u << 1) | (1u << 3) | (1u << 4));
    /* IPCC at 0x0418: inter-packet gap counts, needed for some QEMU versions */
    ee_wr(0x0418, 0x0060200A);
    { char h[16]; serial_write("[net] RCTL="); itoa_hex(ee_rd(R_RCTL),8,h); serial_write(h);
      serial_write(" TCTL="); itoa_hex(ee_rd(R_TCTL),8,h); serial_write(h); serial_write("\n"); }
    ee_wr(R_TIPG, 10 | (8 << 10) | (6 << 20));
}

static void e1000_send_raw(const u8 *data, usize len) {
    u32 idx = nic.tx_cur;
    e1000_tx_desc *d = &tx_ring[idx];
    memcpy(nic.tx_buf[idx], data, len);
    d->status = 0;
    d->cso = d->css = d->special = 0;
    d->addr = (u64)nic.tx_buf[idx];
    d->len = (u16)len;
    d->status = 0;
    d->cmd = 0x0B;       /* EOP | IFCS | RS */
    __asm__ volatile ("mfence" ::: "memory");
    nic.tx_cur = (nic.tx_cur + 1) % TX_COUNT;
    ee_wr(R_TDT, nic.tx_cur);
    for (int i = 0; i < 100000 && !(tx_ring[idx].status & 0xFF); ++i) { }
    if (nic.tx_count < 3) {
        char h[9]; serial_write("[net] tx idx="); itoa_hex(idx,1,h); serial_write(h);
        serial_write(" TDBAL="); itoa_hex(ee_rd(R_TDBAL),8,h); serial_write(h);
        serial_write(" TDLEN="); itoa_hex(ee_rd(R_TDLEN),8,h); serial_write(h);
        serial_write(" status="); itoa_hex(tx_ring[idx].status,2,h); serial_write(h);
        serial_write(" TDH="); itoa_hex(ee_rd(R_TDH),4,h); serial_write(h);
        serial_write(" TDT="); itoa_hex(ee_rd(R_TDT),4,h); serial_write(h);
        serial_write(" len="); itoa_hex(len,4,h); serial_write(h); serial_write("\n");
    }
    ++nic.tx_count;
}

/* ---------------- ARP table ---------------- */
typedef struct { u8 ip[4]; u8 mac[6]; bool valid; } arp_entry_t;
static arp_entry_t arp_table[16];

static arp_entry_t *arp_lookup(const u8 ip[4]) {
    for (int i = 0; i < 16; ++i)
        if (arp_table[i].valid && memcmp(arp_table[i].ip, ip, 4) == 0) return &arp_table[i];
    return NULL;
}
static void arp_add(const u8 ip[4], const u8 mac[6]) {
    for (int i = 0; i < 16; ++i)
        if (!arp_table[i].valid || memcmp(arp_table[i].ip, ip, 4) == 0) {
            memcpy(arp_table[i].ip, ip, 4);
            memcpy(arp_table[i].mac, mac, 6);
            arp_table[i].valid = true;
            return;
        }
}

/* ---------------- Ethernet / IPv4 ---------------- */
static u16 ip_id;
static u16 ip_checksum(const u8 *hdr, usize len) {
    u32 sum = 0;
    for (usize i = 0; i + 1 < len; i += 2) sum += ((u16)hdr[i] << 8) | hdr[i + 1];
    if (len & 1) sum += (u16)hdr[len - 1] << 8;
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (u16)~sum;
}

static void send_udp_packet(const u8 dst_ip[4], u16 src_port, u16 dst_port, const void *payload, usize len);

/* Horizontal spread: send broadcast ARP request, learn sender MAC from any ARP.
 * Needed when the answer comes from another /24 (e.g. 10.0.2.2 from 10.0.2.15). */
static volatile bool arp_probe;
static void arp_probe_send(void) {
    u8 f[64];
    memset(f, 0, sizeof(f));
    memset(f, 0xFF, 6);
    memcpy(f + 6, nic.mac, 6);
    f[12] = 0x08; f[13] = 0x06;
    f[14] = 0; f[15] = 1;
    f[16] = 0x08; f[17] = 0;
    f[18] = 6; f[19] = 4;
    f[20] = 0; f[21] = 1;
    memcpy(f + 22, nic.mac, 6);
    memcpy(f + 28, nic.ip, 4);
    memcpy(f + 38, nic.ip, 4);
    e1000_send_raw(f, 42);
}

static void send_ipv4(const u8 dst_ip[4], u8 proto, const void *payload, usize len) {
    if (!nic.up) return;
    u8 frame[NET_MAX_PACKET];
    usize flen = 14 + 20 + len;
    if (flen > sizeof(frame)) return;
    memcpy(frame + 6, nic.mac, 6);
    if (!arp_lookup(dst_ip)) net_arp_resolve(dst_ip, frame);  /* fills destination MAC */
    arp_entry_t *e = arp_lookup(dst_ip);
    if (e) memcpy(frame, e->mac, 6);
    else { memset(frame, 0xFF, 6); for (int i = 0; i < 5; ++i) { arp_probe_send(); } }
    frame[12] = 0x08; frame[13] = 0x00;

    u8 *ip = frame + 14;
    ip[0] = 0x45;
    ip[1] = 0;
    ip[2] = (u8)((20 + len) >> 8); ip[3] = (u8)(20 + len);
    ip[4] = (u8)(ip_id >> 8); ip[5] = (u8)ip_id++; ++ip_id;
    ip[6] = ip[7] = 0;
    ip[8] = 64;
    ip[9] = proto;
    ip[10] = ip[11] = 0;
    memcpy(ip + 12, nic.ip, 4);
    memcpy(ip + 16, dst_ip, 4);
    u16 csum = ip_checksum(ip, 20);
    ip[10] = (u8)(csum >> 8); ip[11] = (u8)csum;
    if (payload) memcpy(ip + 20, payload, len);
    e1000_send_raw(frame, flen);
}


bool net_arp_resolve(const u8 ip[4], u8 mac[6]) {
    arp_entry_t *e = arp_lookup(ip);
    if (e) { if (mac) memcpy(mac, e->mac, 6); return true; }
    for (int attempt = 0; attempt < 3; ++attempt) {
        u8 f[64];
        memset(f, 0, sizeof(f));
        memset(f, 0xFF, 6);
        memcpy(f + 6, nic.mac, 6);
        f[12] = 0x08; f[13] = 0x06;
        f[14] = 0; f[15] = 1;
        f[16] = 0x08; f[17] = 0;
        f[18] = 6; f[19] = 4;
        f[20] = 0; f[21] = 1;
        memcpy(f + 22, nic.mac, 6);
        memcpy(f + 28, nic.ip, 4);
        memcpy(f + 38, ip, 4);
        e1000_send_raw(f, 42);
        arp_probe_send();
        u64 start = timer_ticks();
        while (timer_ticks() - start < 20) {
            net_poll();
            e = arp_lookup(ip);
            if (e) { if (mac) memcpy(mac, e->mac, 6); return true; }
            cpu_halt();
        }
    }
    return false;
}

/* ---------------- ICMP ---------------- */
static volatile bool ping_reply;
static bool ping_source_any;
static volatile u64 ping_rtt;

int net_ping(const u8 ip[4], u64 *rtt_ticks) {
    if (!nic.up) return -1;
    ping_reply = false;
    u8 pkt[40];
    memset(pkt, 0, sizeof(pkt));
    pkt[0] = 8; pkt[1] = 0; pkt[2] = 0; pkt[3] = 0;
    pkt[4] = 0x01; pkt[5] = 0x00; pkt[6] = 0x01; pkt[7] = 0x00;
    for (int i = 0; i < 16; ++i) pkt[8 + i] = (u8)(i + 0x41);
    u16 csum = ip_checksum(pkt, 24);
    pkt[2] = (u8)(csum >> 8); pkt[3] = (u8)csum;
    u64 start = timer_ticks();
    send_ipv4(ip, 1, pkt, 24);
    while (timer_ticks() - start < 100) {    /* 1 s at 100 Hz */
        net_poll();
        if (ping_reply) { if (rtt_ticks) *rtt_ticks = ping_rtt; return 0; }
    }
    return -1;
}

/* ---------------- UDP ---------------- */
#define UDP_HANDLERS 8
static struct { u16 port; udp_handler_t handler; } udp_hooks[UDP_HANDLERS];
static u16 next_src_port = 40000;

void net_udp_register(u16 port, udp_handler_t handler) {
    for (int i = 0; i < UDP_HANDLERS; ++i)
        if (!udp_hooks[i].handler || udp_hooks[i].port == port) { udp_hooks[i].port = port; udp_hooks[i].handler = handler; return; }
}

bool net_udp_send(const u8 ip[4], u16 dst_port, u16 src_port, const void *payload, usize len) {
    if (!nic.up) return false;
    if (!src_port) src_port = next_src_port++;
    send_udp_packet(ip, src_port, dst_port, payload, len);
    return true;
}

static u16 pseudo_checksum_udp(const u8 src[4], const u8 dst[4], const u8 *udp, usize len) {
    u32 sum = 0;
    for (int i = 0; i < 4; i += 2) sum += ((u16)src[i] << 8) | src[i + 1];
    for (int i = 0; i < 4; i += 2) sum += ((u16)dst[i] << 8) | dst[i + 1];
    sum += 17;
    sum += (u16)len;
    for (usize i = 0; i + 1 < len; i += 2) sum += ((u16)udp[i] << 8) | udp[i + 1];
    if (len & 1) sum += (u16)udp[len - 1] << 8;
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (u16)~sum;
}

static void send_udp_packet(const u8 dst_ip[4], u16 src_port, u16 dst_port, const void *payload, usize len) {
    u8 buf[1480];
    if (len + 8 > sizeof(buf)) return;
    buf[0] = (u8)(src_port >> 8); buf[1] = (u8)src_port;
    buf[2] = (u8)(dst_port >> 8); buf[3] = (u8)dst_port;
    buf[4] = (u8)((len + 8) >> 8); buf[5] = (u8)(len + 8);
    buf[6] = 0; buf[7] = 0;
    if (len) memcpy(buf + 8, payload, len);
    /* UDP checksum is optional for IPv4; fill it anyway when the driver asks. */
    u16 c = pseudo_checksum_udp(nic.ip, dst_ip, buf, len + 8);
    if (c == 0) c = 0xFFFF;
    buf[6] = (u8)(c >> 8); buf[7] = (u8)c;
    send_ipv4(dst_ip, 17, buf, len + 8);
}

/* ---------------- TCP (minimal client) ---------------- */
struct tcp_conn {
    u8 dst[4];
    u16 dst_port, src_port;
    u32 seq, ack;
    u8 state;           /* 0 closed, 1 syn-sent, 2 established, 3 fin-wait */
    u8 *rx;
    usize rx_len, rx_cap;
    bool rx_full;
};

#define TCP_MAX_CONN 2
static tcp_conn_t tcp_conns[TCP_MAX_CONN];

static u16 tcp_checksum(const u8 src[4], const u8 dst[4], const u8 *seg, usize len) {
    u32 sum = 0;
    for (int i = 0; i < 4; i += 2) sum += ((u16)src[i] << 8) | src[i + 1];
    for (int i = 0; i < 4; i += 2) sum += ((u16)dst[i] << 8) | dst[i + 1];
    sum += 6;
    sum += (u16)len;
    for (usize i = 0; i + 1 < len; i += 2) sum += ((u16)seg[i] << 8) | seg[i + 1];
    if (len & 1) sum += (u16)seg[len - 1] << 8;
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (u16)~sum;
}

static void tcp_send_seg(tcp_conn_t *c, u8 flags, const void *data, usize len) {
    u8 seg[1460 + 20];
    seg[0] = (u8)(c->src_port >> 8); seg[1] = (u8)c->src_port;
    seg[2] = (u8)(c->dst_port >> 8); seg[3] = (u8)c->dst_port;
    seg[4] = (u8)(c->seq >> 24); seg[5] = (u8)(c->seq >> 16); seg[6] = (u8)(c->seq >> 8); seg[7] = (u8)c->seq;
    seg[8] = (u8)(c->ack >> 24); seg[9] = (u8)(c->ack >> 16); seg[10] = (u8)(c->ack >> 8); seg[11] = (u8)c->ack;
    seg[12] = 5 << 4;
    seg[13] = flags;
    seg[14] = 0x20; seg[15] = 0x00;   /* window 8192 */
    seg[16] = seg[17] = 0;            /* checksum later */
    seg[18] = seg[19] = 0;
    if (len) memcpy(seg + 20, data, len);
    u16 cs = tcp_checksum(nic.ip, c->dst, seg, 20 + len);
    seg[16] = (u8)(cs >> 8); seg[17] = (u8)cs;
    send_ipv4(c->dst, 6, seg, 20 + len);
}

static void tcp_handle(tcp_conn_t *c, const u8 *seg, usize len) {
    if (len < 20) return;
    u16 sport = ((u16)seg[0] << 8) | seg[1];
    if (sport != c->dst_port) return;
    u32 seq = ((u32)seg[4] << 24) | ((u32)seg[5] << 16) | ((u32)seg[6] << 8) | seg[7];
    u8 flags = seg[13];
    usize hlen = (usize)(seg[12] >> 4) * 4;
    if (flags & 0x02) {                    /* SYN */
        c->ack = seq + 1;
        c->seq += 1;
        tcp_send_seg(c, 0x10, NULL, 0);    /* ACK */
        c->state = 2;
        return;
    }
    if (flags & 0x01 && !(flags & 0x10)) { /* FIN */
        c->ack = seq + 1;
        tcp_send_seg(c, 0x10, NULL, 0);
        c->state = 3;
        return;
    }
    if (flags & 0x08) {                    /* PSH data */
        usize dlen = len - hlen;
        if (seq == c->ack) {
            if (c->rx_len + dlen <= c->rx_cap) {
                memcpy(c->rx + c->rx_len, seg + hlen, dlen);
                c->rx_len += dlen;
            } else c->rx_full = true;
            c->ack += (u32)dlen;
            tcp_send_seg(c, 0x10, NULL, 0);
        }
    }
    if (flags & 0x01) c->state = 3;
}

tcp_conn_t *net_tcp_connect(const u8 ip[4], u16 port, u64 timeout_ticks) {
    static u16 next_port = 41000;
    if (!nic.up) return NULL;
    if (!net_arp_resolve(ip, NULL)) return NULL;
    tcp_conn_t *c = NULL;
    for (int i = 0; i < TCP_MAX_CONN; ++i) if (tcp_conns[i].state == 0) { c = &tcp_conns[i]; break; }
    if (!c) return NULL;
    memset(c, 0, sizeof(*c));
    memcpy(c->dst, ip, 4);
    c->dst_port = port;
    c->src_port = next_port++;
    c->seq = 0x1000 + next_port;
    c->state = 1;
    tcp_send_seg(c, 0x02, NULL, 0);         /* SYN */
    u64 start = timer_ticks();
    while (timer_ticks() - start < timeout_ticks) {
        net_poll();
        if (c->state == 2) return c;
        cpu_halt();
    }
    c->state = 0;
    return NULL;
}

i32 net_tcp_send(tcp_conn_t *c, const void *data, usize len) {
    if (!c || c->state != 2) return -1;
    usize sent = 0;
    while (sent < len) {
        usize chunk = len - sent; if (chunk > 1400) chunk = 1400;
        tcp_send_seg(c, 0x18, (const u8 *)data + sent, chunk);   /* PSH|ACK */
        c->seq += (u32)chunk;
        sent += chunk;
    }
    return (i32)len;
}

i32 net_tcp_recv(tcp_conn_t *c, void *buf, usize cap, u64 timeout_ticks) {
    if (!c) return -1;
    usize before = c->rx_len;
    u8 *d = (u8 *)buf;
    c->rx = d;
    c->rx_cap = cap;
    c->rx_len = 0;
    c->rx_full = false;
    u64 start = timer_ticks();
    while (timer_ticks() - start < timeout_ticks) {
        net_poll();
        if (c->rx_len && (c->state == 3 || c->rx_len == cap)) break;
        if (c->state == 3) break;
        if (c->rx_len > 0 && timer_ticks() - start > 20) break;
        cpu_halt();
    }
    (void)before;
    if (c->state == 0) return -1;
    return (i32)c->rx_len;
}

void net_tcp_close(tcp_conn_t *c) {
    if (!c) return;
    if (c->state == 2) tcp_send_seg(c, 0x11, NULL, 0);   /* FIN|ACK */
    c->state = 0;
}

/* ---------------- RX processing ---------------- */
static void handle_arp(const u8 *f, usize len) {
    if (len < 42) return;
    u16 op = ((u16)f[20] << 8) | f[21];
    const u8 *sender_mac = f + 22;
    const u8 *sender_ip = f + 28;
    const u8 *target_ip = f + 38;
    arp_add(sender_ip, sender_mac);
    if (op == 1 && memcmp(target_ip, nic.ip, 4) == 0) {
        u8 reply[64];
        memset(reply, 0, sizeof(reply));
        memcpy(reply, sender_mac, 6);
        memcpy(reply + 6, nic.mac, 6);
        reply[12] = 0x08; reply[13] = 0x06;
        reply[14] = 0; reply[15] = 1;
        reply[16] = 0x08; reply[17] = 0;
        reply[18] = 6; reply[19] = 4;
        reply[20] = 0; reply[21] = 2;
        memcpy(reply + 22, nic.mac, 6);
        memcpy(reply + 28, nic.ip, 4);
        memcpy(reply + 32, sender_mac, 6);
        memcpy(reply + 38, sender_ip, 4);
        e1000_send_raw(reply, 42);
    }
}

static void handle_ip(const u8 *f, usize len) {
    if (len < 34) return;
    const u8 *ip = f + 14;
    usize ihl = (usize)(ip[0] & 0x0F) * 4;
    if (ihl < 20 || len < 14 + ihl) return;
    u8 proto = ip[9];
    const u8 *src = ip + 12, *dst = ip + 16;
    usize plen = ((usize)ip[2] << 8 | ip[3]) - ihl;
    const u8 *payload = ip + ihl;

    if (proto == 1) {                               /* ICMP */
        if (plen >= 8 && payload[0] == 0) {
            ping_reply = true;
            ping_source_any = true;
        }
        return;
    }
    if (proto == 6) {                               /* TCP */
        u16 dst_port = ((u16)payload[2] << 8) | payload[3];
        for (int i = 0; i < TCP_MAX_CONN; ++i)
            if (tcp_conns[i].state && memcmp(tcp_conns[i].dst, src, 4) == 0 && tcp_conns[i].dst_port == dst_port)
                tcp_handle(&tcp_conns[i], payload, plen);
        return;
    }
    if (proto == 17) {                              /* UDP */
        if (plen < 8) return;
        u16 dport = ((u16)payload[2] << 8) | payload[3];
        u16 sport = ((u16)payload[0] << 8) | payload[1];
        for (int i = 0; i < UDP_HANDLERS; ++i)
            if (udp_hooks[i].handler && udp_hooks[i].port == dport)
                udp_hooks[i].handler(payload + 8, plen - 8, src, sport);
        (void)dst;
    }
}

void net_poll(void) {
    if (!nic.up) return;
    for (int guard = 0; guard < 8; ++guard) {
        u8 st = rx_ring[nic.rx_cur].status;
        if (!(st & 0x01)) break;                   /* DD */
        u32 len = rx_ring[nic.rx_cur].len;
        if (len && len <= 2048) {
            memcpy(nic.rx_frame, rx_buffers[nic.rx_cur], len);
            nic.rx_len = len;
            ++nic.rx_count;
            rx_ring[nic.rx_cur].status = 0;
            u32 idx = nic.rx_cur;
            nic.rx_cur = (nic.rx_cur + 1) % RX_COUNT;
            ee_wr(R_RDT, idx);
            if (len >= 34 && nic.rx_frame[12] == 0x08 && nic.rx_frame[13] == 0x06) handle_arp(nic.rx_frame, len);
            else if (len >= 34 && nic.rx_frame[12] == 0x08 && nic.rx_frame[13] == 0x00) handle_ip(nic.rx_frame, len);
        } else break;
    }
    ee_wr(R_ICR, ee_rd(R_ICR));
}

void net_init(void) {
    memset(&nic, 0, sizeof(nic));
    if (!e1000_probe()) {
        serial_write("[net] no e1000 NIC found\n");
        return;
    }
    e1000_init();
    net_set_ip((const u8[4]){10, 0, 2, 15}, (const u8[4]){10, 0, 2, 2}, (const u8[4]){255, 255, 255, 0});
    nic.up = true;
    serial_write("[net] link up\n");
}

void net_set_ip(const u8 ip[4], const u8 gw[4], const u8 mask[4]) {
    memcpy(nic.ip, ip, 4);
    memcpy(nic.gw, gw, 4);
    memcpy(nic.mask, mask, 4);
}

void net_get_info(net_info_t *out) {
    if (!out) return;
    memcpy(out->mac, nic.mac, 6);
    memcpy(out->ip, nic.ip, 4);
    memcpy(out->gw, nic.gw, 4);
    memcpy(out->mask, nic.mask, 4);
    out->up = nic.up;
}

bool net_ready(void) { return nic.up; }
const char *net_device_name(void) { return nic.up ? "e1000 (Intel 82540EM)" : "none"; }
u64 net_rx_packets(void) { return nic.rx_count; }
u64 net_tx_packets(void) { return nic.tx_count; }

/* ---------------- Name parsing helpers ---------------- */
bool net_parse_ip(const char *s, u8 ip[4]) {
    int part = 0;
    while (*s && part < 4) {
        u32 v = 0; int digits = 0;
        while (*s >= '0' && *s <= '9') { v = v * 10 + (u32)(*s - '0'); ++s; ++digits; }
        if (!digits || v > 255) return false;
        ip[part++] = (u8)v;
        if (*s == '.') { ++s; if (part >= 4) return false; }
        else break;
    }
    return part == 4 && *s == 0;
}

void net_ip_to_str(const u8 ip[4], char *out, usize size) {
    char tmp[4][4];
    for (int i = 0; i < 4; ++i) itoa_u64(ip[i], tmp[i]);
    kprintf(out, size, "%s.%s.%s.%s", tmp[0], tmp[1], tmp[2], tmp[3]);
}

void net_mac_to_str(const u8 mac[6], char *out, usize size) {
    char tmp[6][3];
    for (int i = 0; i < 6; ++i) itoa_hex(mac[i], 2, tmp[i]);
    kprintf(out, size, "%s:%s:%s:%s:%s:%s", tmp[0], tmp[1], tmp[2], tmp[3], tmp[4], tmp[5]);
}

bool net_resolve(const char *host, u8 ip[4]) {
    if (net_parse_ip(host, ip)) return true;
    /* Special DNS-free names: server.local, apex, gateway */
    if (streq(host, "server") || streq(host, "apex") || streq(host, "server.local")) {
        ip[0] = 10; ip[1] = 0; ip[2] = 2; ip[3] = 2;
        return true;
    }
    if (streq(host, "gateway") || streq(host, "gw")) {
        memcpy(ip, nic.gw, 4);
        return true;
    }
    if (!nic.up) return false;
    /* Real DNS via UDP :53 on the gateway */
    static u8 reply[512];
    u8 query[64];
    memset(query, 0, sizeof(query));
    query[0] = 0x12; query[1] = 0x34;
    query[2] = 0x01; query[3] = 0x00;
    query[4] = 0; query[5] = 1; query[6] = 0; query[7] = 0;
    query[8] = 0; query[9] = 0; query[10] = 0; query[11] = 0;
    usize pos = 12;
    const char *p = host;
    while (*p) {
        const char *dot = p;
        while (*dot && *dot != '.') ++dot;
        usize l = (usize)(dot - p);
        if (l == 0 || l > 63 || pos + l + 1 >= sizeof(query)) return false;
        query[pos++] = (u8)l;
        memcpy(query + pos, p, l);
        pos += l;
        p = (*dot) ? dot + 1 : dot;
    }
    query[pos++] = 0;
    query[pos++] = 0; query[pos++] = 1;   /* type A */
    query[pos++] = 0; query[pos++] = 1;   /* class IN */

    extern bool net_dns_exchange(const u8 dns_ip[4], const u8 *q, usize qlen, u8 *reply, usize rcap, usize *rlen);
    bool got = net_dns_exchange(nic.gw, query, pos, reply, sizeof(reply), NULL);
    if (!got) return false;
    /* Skip header, question, then answer records */
    if (reply[6] == 0 && reply[7] == 0) return false;
    usize rpos = 12;
    while (rpos < 512 && reply[rpos]) { rpos += reply[rpos] + 1; }
    rpos += 5;                                     /* null + type/class */
    for (int i = 0; i < 4 && rpos + 16 <= 512; ++i) {
        if ((reply[rpos] & 0xC0) == 0xC0) rpos += 2; else { while (rpos < 512 && reply[rpos]) rpos += reply[rpos] + 1; rpos++; }
        u16 type = ((u16)reply[rpos] << 8) | reply[rpos + 1];
        u16 rdlen = ((u16)reply[rpos + 8] << 8) | reply[rpos + 9];
        if (type == 1 && rdlen == 4) { memcpy(ip, reply + rpos + 10, 4); return true; }
        rpos += 10 + rdlen;
    }
    return false;
}

/* UDP DNS query helper — single blocking exchange on 53 */
static volatile bool dns_got;
static u8 *dns_reply_buf;
static usize dns_reply_len;
static u16 dns_wait_port;

static int dns_handler(const u8 *payload, usize len, const u8 src[4], u16 sport) {
    (void)src;
    if (sport != 53 || !dns_reply_buf) return 0;
    if (len > 512) len = 512;
    memcpy(dns_reply_buf, payload, len);
    dns_reply_len = len;
    dns_got = true;
    return 0;
}

bool net_dns_exchange(const u8 dns_ip[4], const u8 *q, usize qlen, u8 *reply, usize rcap, usize *rlen) {
    (void)rcap;
    dns_reply_buf = reply;
    dns_got = false;
    dns_wait_port = 53000 + (next_src_port & 0x3FF);
    net_udp_register(dns_wait_port, dns_handler);
    net_udp_send(dns_ip, 53, dns_wait_port, q, qlen);
    u64 start = timer_ticks();
    while (timer_ticks() - start < 200 && !dns_got) { net_poll(); cpu_halt(); }
    dns_reply_buf = NULL;
    if (rlen) *rlen = dns_reply_len;
    return dns_got;
}
