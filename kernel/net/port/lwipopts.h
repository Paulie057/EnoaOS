// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
#pragma once
#define LWIP_NETIF_LOOPBACK 1
#define LWIP_HAVE_LOOPIF 1
#define NO_SYS 1
#define SYS_LIGHTWEIGHT_PROT 0
#define LWIP_SOCKET 0
#define LWIP_NETCONN 0
#define LWIP_IPV6 0
#define LWIP_DHCP 1
#define LWIP_DNS 1
#define LWIP_STATS 0
#define LWIP_RAW 1
#define MEM_ALIGNMENT 8
#define MEM_SIZE (256 * 1024)
#define TCP_MSS 1460
// polled NICs: a larger window keeps more data in flight per poll interval
#define TCP_WND (32 * TCP_MSS)
#define TCP_SND_BUF (16 * TCP_MSS)
#define TCP_SND_QUEUELEN (4 * TCP_SND_BUF / TCP_MSS)
#define MEMP_NUM_TCP_SEG TCP_SND_QUEUELEN
#define PBUF_POOL_SIZE 64
#define LWIP_CHKSUM_ALGORITHM 1
