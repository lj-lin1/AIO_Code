#pragma once

#include "main.h"

#include "lwip.h"
#include "cmsis_os2.h"
#include "RingBuffer.h"

typedef struct
{
    ip_addr_t addr;
    uint16_t port;
} udp_peer_t;

typedef struct
{
    udp_peer_t peer;
    uint16_t len;
} udp_rx_item_t;

#define UDP_PORT               (10011U)
#define UDP_RX_MAX_FRAME_LEN   (261U * 4U) // 协议单帧最大 261 word = 1044 Byte

bool UDP_Init(void);
bool UDP_Recv(udp_peer_t *peer, uint16_t *len);
bool UDP_Send(const ip_addr_t *ip, uint16_t port, const uint8_t *buf, uint16_t len);
bool UDP_SendBroadcast(uint16_t port, const uint8_t *buf, uint16_t len);
