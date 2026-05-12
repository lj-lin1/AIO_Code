#include "tcp_client.h"
#include "RingBuffer.h"
#include "lwip/api.h"
#include "lwip/ip.h"
#include "lwip/tcp.h"
#include "net_manager.h"
#include "tcp_client_cmd.h"
#include <string.h>

/* ================= 外部资源 ================= */

RingBuffer clientRecvBuf;
extern osSemaphoreId_t clientRxSem;

/* ================= 事件 ================= */

osEventFlagsId_t g_clientEvent;

/* ================= netconn ================= */

static struct netconn *g_clientConn = NULL;
static uint8_t g_connecting_in_progress = 0; /* 防止重复调用 netconn_connect */

/* ================= 状态机 ================= */
static uint32_t g_stateTick = 0;

#define CONNECT_TIMEOUT_MS 5000 /* 连接超时 5秒 */
#define RECONNECT_INTERVAL_MS 1000

typedef enum
{
    CLIENT_STATE_IDLE,
    CLIENT_STATE_CONNECTING,
    CLIENT_STATE_CONNECTED,
    CLIENT_STATE_RECONNECT_WAIT
} client_state_t;

static client_state_t g_clientstate = CLIENT_STATE_IDLE;

/* ================= 配置 ================= */

static ip_addr_t g_server_ip = {0};
static uint16_t g_server_port = 0;

void TCP_Client_SetServer(uint8_t ip1, uint8_t ip2, uint8_t ip3, uint8_t ip4, uint16_t port)
{
    IP4_ADDR((ip4_addr_t *)&g_server_ip, ip1, ip2, ip3, ip4);
    g_server_port = port;
}

/* ================= 内部函数 ================= */

static void client_close(void)
{
    if (g_clientConn)
    {
        netconn_delete(g_clientConn);
        g_clientConn = NULL;
    }
}

void TCP_Client_init(void)
{
    client_close();
    g_clientConn = netconn_new(NETCONN_TCP);
    if (g_clientConn)
    {
        netconn_set_recvtimeout(g_clientConn, 100);
    }
    g_connecting_in_progress = 0; /* 重置连接标志 */
    g_clientstate = CLIENT_STATE_CONNECTING;
    g_stateTick = osKernelGetTickCount();
}

/* ================= API ================= */
void TCP_Client_RequestReconfig(void)
{
    osEventFlagsSet(g_clientEvent, NET_EVT_CFG_UPDATED);
}

/* ================= Tcp_Send ================= */

bool TCP_Client_Send(const uint8_t *buf, uint16_t len)
{
    if (!buf || len == 0)
        return false;
    if (!g_clientConn)
        return false;
    if (g_clientstate != CLIENT_STATE_CONNECTED)
        return false;

    err_t err = netconn_write(g_clientConn, buf, len, NETCONN_COPY);
    return (err == ERR_OK);
}

/* ================= 任务 ================= */

void TCP_Client_Task(void *argument)
{
    g_clientEvent = osEventFlagsNew(NULL);

    uint8_t oe_en = 0;

    for (;;)
    {
        uint32_t flags = osEventFlagsGet(g_clientEvent);

        /* ================= 链路断开 ================= */
        if (flags & NET_EVT_LINK_DOWN)
        {
            osEventFlagsClear(g_clientEvent, NET_EVT_LINK_DOWN);
            g_clientstate = CLIENT_STATE_IDLE;
            client_close();
            if (oe_en)
            {
                oe_en = 0;
                Close_OEH();
                Close_OCH();
            }
        }

        /* ================= 链路恢复 ================= */
        if (flags & NET_EVT_LINK_UP)
        {
            osEventFlagsClear(g_clientEvent, NET_EVT_LINK_UP);
            if (g_clientstate == CLIENT_STATE_IDLE)
            {
                TCP_Client_init();
            }
        }

        /* ================= 配置更新 ================= */
        if ((flags & NET_EVT_CFG_UPDATED) && g_clientstate != CLIENT_STATE_IDLE)
        {
            osEventFlagsClear(g_clientEvent, NET_EVT_CFG_UPDATED);
            client_close();
            g_clientstate = CLIENT_STATE_RECONNECT_WAIT;
            g_stateTick = osKernelGetTickCount();
        }

        /* ---------- 状态机 ---------- */
        switch (g_clientstate)
        {
        case CLIENT_STATE_CONNECTING:
            if (!g_clientConn)
            {
                g_clientstate = CLIENT_STATE_RECONNECT_WAIT;
                g_stateTick = osKernelGetTickCount();
                break;
            }

            /* 仅在第一次进入此状态时调用 netconn_connect */
            if (!g_connecting_in_progress)
            {
                ip_addr_t ip;
                memcpy(&ip, &g_server_ip, sizeof(ip_addr_t));

                err_t err = netconn_connect(g_clientConn, &ip, g_server_port);
                if (err == ERR_OK)
                {
                    g_clientstate = CLIENT_STATE_CONNECTED;
                    g_connecting_in_progress = 0;
                    osEventFlagsSet(g_clientEvent, NET_EVT_CLIENT_CONNECTED);
                    if (!oe_en)
                    {
                        oe_en = 1;
                        Open_OCH();
                        Open_OEH();
                    }
                }
                else if (err == ERR_INPROGRESS || err == ERR_WOULDBLOCK)
                {
                    /* 连接正在进行中，标记为进行中状态 */
                    g_connecting_in_progress = 1;
                }
                else
                {
                    /* 连接失败 */
                    netconn_delete(g_clientConn);
                    g_clientConn = NULL;
                    g_connecting_in_progress = 0;
                    g_clientstate = CLIENT_STATE_RECONNECT_WAIT;
                    g_stateTick = osKernelGetTickCount();
                }
            }

            /* 检查连接超时 */
            if (osKernelGetTickCount() - g_stateTick > CONNECT_TIMEOUT_MS)
            {
                netconn_delete(g_clientConn);
                g_clientConn = NULL;
                g_connecting_in_progress = 0;
                g_clientstate = CLIENT_STATE_RECONNECT_WAIT;
                g_stateTick = osKernelGetTickCount();
                if (oe_en)
                {
                    oe_en = 0;
                    Close_OEH();
                    Close_OCH();
                }
            }
            break;

        case CLIENT_STATE_CONNECTED:
            if (!g_clientConn)
            {
                g_clientstate = CLIENT_STATE_RECONNECT_WAIT;
                g_stateTick = osKernelGetTickCount();
                break;
            }

            {
                struct netbuf *buf = NULL;
                err_t err = netconn_recv(g_clientConn, &buf);
                if (err == ERR_OK && buf)
                {
                    /* 直接遍历 pbuf 链表，而不是使用 netbuf_next */
                    struct pbuf *p = buf->p;
                    while (p != NULL)
                    {
                        RB_PutByte_Bulk(&clientRecvBuf, (uint8_t *)p->payload, p->len);
                        p = p->next;
                    }
                    netbuf_delete(buf);

                    /* 通知数据处理任务 */
                    osSemaphoreRelease(clientRxSem);
                }
                else if (err != ERR_TIMEOUT)
                {
                    /* 连接断开或错误 */
                    client_close();
                    g_clientstate = CLIENT_STATE_RECONNECT_WAIT;
                    g_stateTick = osKernelGetTickCount();
                    osEventFlagsSet(g_clientEvent, NET_EVT_CLIENT_DISCONNECTED);
                }
                else
                {
                    /* 超时，无数据 */
                }
            }
            break;

        case CLIENT_STATE_RECONNECT_WAIT:
            if (osKernelGetTickCount() - g_stateTick > RECONNECT_INTERVAL_MS)
            {
                TCP_Client_init();
            }
            break;

        default:
            break;
        }

        osDelay(50);
    }
}
