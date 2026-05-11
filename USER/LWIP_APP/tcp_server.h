#ifndef TCP_SERVER_H
#define TCP_SERVER_H

#include "lwip/tcp.h"
#include <stdbool.h>
#include <stdint.h>
#include "cmsis_os2.h"

typedef struct
{
    struct tcp_pcb *pcb;
    uint32_t last_rx_time;
    uint32_t last_tx_time;
    bool connected;
} tcp_session_t;

extern osEventFlagsId_t g_serverEvent;

/* TCP Server 接口 */
void TCP_Server_Init(void);
void TCP_Server_DeInit(void);
bool Tcp_Ser_Send(const uint8_t *buf, uint16_t len);

/* 当前会话（只读） */
extern tcp_session_t *g_session;

void TcpMgr_Task(void *argument);

#endif