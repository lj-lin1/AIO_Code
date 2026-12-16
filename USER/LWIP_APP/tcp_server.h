#ifndef TCP_SERVER_H
#define TCP_SERVER_H

#include "lwip/api.h"
#include <stdbool.h>
#include <stdint.h>
#include "cmsis_os2.h"

typedef struct
{
    struct netconn *conn;
    uint32_t last_rx_time;
    uint32_t last_tx_time;
    bool connected;
} tcp_session_t;

extern osEventFlagsId_t g_serverEvent;

/* TCP Server interface */
void TCP_Server_Init(void);
void TCP_Server_DeInit(void);
bool Tcp_Ser_Send(const uint8_t *buf, uint16_t len);

/* Current session, single connection */
extern tcp_session_t *g_session;

void TcpMgr_Task(void *argument);

#endif
