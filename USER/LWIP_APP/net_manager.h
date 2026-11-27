#ifndef NET_MANAGER_H
#define NET_MANAGER_H

#include "cmsis_os2.h"
#include "main.h"

/* ================= 事件定义 ================= */

/* 链路事件 */
#define NET_EVT_LINK_UP   (1U << 0)
#define NET_EVT_LINK_DOWN (1U << 1)

/* 配置更新（服务器下发） */
#define NET_EVT_CFG_UPDATED (1U << 2)

/* 数据接收事件（区分通道） */
#define NET_EVT_SERVER_RX           (1U << 3)
#define NET_EVT_CLIENT_RX           (1U << 4)

#define NET_EVT_SERVER_CONNECTED    (1U << 5)
#define NET_EVT_SERVER_DISCONNECTED (1U << 6)

#define NET_EVT_CLIENT_CONNECTED    (1U << 7)
#define NET_EVT_CLIENT_DISCONNECTED (1U << 8)

extern uint8_t F407_MAC[];

void PowerOnIpSet(void);
void PowerOnDevSet(void);

#endif