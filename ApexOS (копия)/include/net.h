#ifndef APEX_NET_H
#define APEX_NET_H
#include "types.h"

#define NET_MAX_PACKET 1600

typedef struct {
    u8 mac[6];
    u8 ip[4];
    u8 gw[4];
    u8 mask[4];
    bool up;
} net_info_t;

typedef struct {
    u16 src_port;
    u16 dst_port;
} udp_info_t;

typedef int (*udp_handler_t)(const u8 *payload, usize len, const u8 src_ip[4], u16 src_port);

void net_init(void);
void net_poll(void);
void net_get_info(net_info_t *out);
void net_set_ip(const u8 ip[4], const u8 gw[4], const u8 mask[4]);
bool net_ready(void);
const char *net_device_name(void);
u64 net_rx_packets(void);
u64 net_tx_packets(void);

/* ARP resolve, returns true on reply (blocking, up to ~1 s). */
bool net_arp_resolve(const u8 ip[4], u8 mac[6]);

/* Ping: returns 0 on echo reply, -1 timeout. RTT in ticks. */
int net_ping(const u8 ip[4], u64 *rtt_ticks);

/* UDP */
bool net_udp_send(const u8 ip[4], u16 dst_port, u16 src_port, const void *payload, usize len);
void net_udp_register(u16 port, udp_handler_t handler);

/* Very small TCP client: connect, send, receive until close or timeout. */
typedef struct tcp_conn tcp_conn_t;
tcp_conn_t *net_tcp_connect(const u8 ip[4], u16 port, u64 timeout_ticks);
i32 net_tcp_send(tcp_conn_t *c, const void *data, usize len);
i32 net_tcp_recv(tcp_conn_t *c, void *buf, usize cap, u64 timeout_ticks);
void net_tcp_close(tcp_conn_t *c);

/* DNS: resolve a hostname in "a.b.c" form or NNN.NNN.NNN.NNN */
bool net_resolve(const char *host, u8 ip[4]);

/* Parse dotted quad. */
bool net_parse_ip(const char *s, u8 ip[4]);
void net_ip_to_str(const u8 ip[4], char *out, usize size);
void net_mac_to_str(const u8 mac[6], char *out, usize size);

#endif
