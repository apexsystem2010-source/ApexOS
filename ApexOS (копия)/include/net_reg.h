#ifndef APEX_NET_REG_H
#define APEX_NET_REG_H
#include "types.h"

typedef int (*udp_handler_t)(const u8 *payload, usize len, const u8 src_ip[4], u16 src_port);
void net_udp_register(u16 port, udp_handler_t handler);
bool net_dns_exchange(const u8 dns_ip[4], const u8 *q, usize qlen, u8 *reply, usize rcap, usize *rlen);

#endif
