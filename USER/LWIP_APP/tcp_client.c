#include "tcp_client.h"
#include "RingBuffer.h"
#include "lwip/tcp.h"
#include "lwip/tcpip.h"
#include "net_manager.h"
#include "tcp_client_cmd.h"
#include <string.h>

/* ================= 外部资源 ================= */

RingBuffer clientRecvBuf;
extern osSemaphoreId_t clientRxSem;

/* ================= 事件 ================= */

osEventFlagsId_t g_clientEvent;

/* ================= PCB ================= */

static struct tcp_pcb *g_clientPcb = NULL;

/* ================= 状态机 ================= */
static uint32_t g_stateTick = 0;

#define CONNECT_TIMEOUT_MS 3000
#define RECONNECT_INTERVAL_MS 500

typedef enum
{
    CLIENT_STATE_IDLE,
    CLIENT_STATE_CONNECTING,
    CLIENT_STATE_CONNECTED,
    CLIENT_STATE_RECONNECT_WAIT
} client_state_t;

static client_state_t g_clientstate = CLIENT_STATE_CONNECTING;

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
    if (g_clientPcb)
    {
        tcp_arg(g_clientPcb, NULL);
        tcp_recv(g_clientPcb, NULL);
        tcp_err(g_clientPcb, NULL);

        tcp_close(g_clientPcb);
        g_clientPcb = NULL;
    }
}

static err_t client_recv_cb(void *arg, struct tcp_pcb *pcb,
                            struct pbuf *p, err_t err)
{
    if (!p)
    {
        client_close();
        /* 连接关闭 */
        osEventFlagsSet(g_clientEvent, NET_EVT_CLIENT_DISCONNECTED); // 通知状态变化
        return ERR_OK;
    }

    /* 写入独立缓冲区 */
    RB_PutByte_Bulk(&clientRecvBuf, (uint8_t *)p->payload, p->len);

    /* 通知数据处理任务 */
    osEventFlagsSet(g_clientEvent, NET_EVT_CLIENT_RX); // 通知状态变化

    tcp_recved(pcb, p->len);
    pbuf_free(p);

    return ERR_OK;
}

static void client_err_cb(void *arg, err_t err)
{
    client_close();
    osEventFlagsSet(g_clientEvent, NET_EVT_CLIENT_DISCONNECTED); // 通知状态变化
}

static err_t client_connected_cb(void *arg, struct tcp_pcb *pcb, err_t err)
{
    if (err == ERR_OK)
    {
        pcb->so_options |= SOF_KEEPALIVE;
        pcb->keep_idle = 60000;  // 60s
        pcb->keep_intvl = 10000; // 10s
        pcb->keep_cnt = 5;

        tcp_recv(pcb, client_recv_cb);
        tcp_err(pcb, client_err_cb);

        osEventFlagsSet(g_clientEvent, NET_EVT_CLIENT_CONNECTED); // 通知状态变化

        g_clientstate = CLIENT_STATE_CONNECTED;
    }
    else
    {
        osEventFlagsSet(g_clientEvent, NET_EVT_CLIENT_DISCONNECTED); // 通知状态变化
    }
    return ERR_OK;
}

void TCP_Client_init(void)
{
    g_clientPcb = tcp_new();
    if (!g_clientPcb)
        return;

    ip_addr_t ip;
    memcpy(&ip, &g_server_ip, sizeof(ip_addr_t));

    tcp_arg(g_clientPcb, NULL);
    tcp_err(g_clientPcb, client_err_cb);

    tcp_connect(g_clientPcb, &ip, g_server_port, client_connected_cb);
}

/* ================= API ================= */
void TCP_Client_RequestReconfig(void)
{
    osEventFlagsSet(g_clientEvent, NET_EVT_CFG_UPDATED);
}

/* ================= Tcp_Send ================= */
typedef struct
{
    struct tcp_pcb *pcb;
    uint8_t *data;
    uint16_t len;
} client_send_ctx_t;

static void client_send_async_cb(void *arg)
{
    client_send_ctx_t *ctx = (client_send_ctx_t *)arg;

    if (!ctx)
        return;

    do
    {
        if (!ctx->pcb)
            break;

        if (ctx->pcb != g_clientPcb)
            break;

        if (ctx->pcb->state != ESTABLISHED)
            break;

        /*
         * 小包实时发送：
         * 禁用Nagle减少延迟
         */
        tcp_nagle_disable(ctx->pcb);

        err_t err = tcp_write(
            ctx->pcb,
            ctx->data,
            ctx->len,
            TCP_WRITE_FLAG_COPY);

        if (err != ERR_OK)
        {
            /*
             * ERR_MEM:
             * sndbuf不足
             * tcp队列满
             */
            break;
        }

        tcp_output(ctx->pcb);

    } while (0);

    free(ctx->data);
    free(ctx);
}

bool TCP_Client_Send(const uint8_t *buf, uint16_t len)
{
    if (!buf || len == 0)
        return false;

    if (!g_clientPcb)
        return false;

    if (g_clientPcb->state != ESTABLISHED)
        return false;

    client_send_ctx_t *ctx = malloc(sizeof(client_send_ctx_t));
    if (!ctx)
        return false;

    memset(ctx, 0, sizeof(client_send_ctx_t));

    ctx->data = malloc(len);
    if (!ctx->data)
    {
        free(ctx);
        return false;
    }

    memcpy(ctx->data, buf, len);

    ctx->len = len;
    ctx->pcb = g_clientPcb;

    /*
     * 切换到tcpip线程发送
     */
    if (tcpip_callback(client_send_async_cb, ctx) != ERR_OK)
    {
        free(ctx->data);
        free(ctx);
        return false;
    }

    return true;
}

/* ================= 任务 ================= */

void TCP_Client_Task(void *argument)
{
    g_clientEvent = osEventFlagsNew(NULL);

    uint8_t oe_en = 0;

    for (;;)
    {
        uint32_t flags = osEventFlagsWait(
            g_clientEvent,
            NET_EVT_LINK_UP |
                NET_EVT_LINK_DOWN |
                NET_EVT_CLIENT_RX |
                NET_EVT_CLIENT_DISCONNECTED |
                NET_EVT_CFG_UPDATED,
            osFlagsWaitAny,
            100);

        if ((flags & osFlagsError) == 0)
        {
            /* ================= 链路断开 ================= */
            if (flags & NET_EVT_LINK_DOWN)
            {
                g_clientstate = CLIENT_STATE_IDLE;
                client_close();
            }

            /* ================= 链路恢复 ================= */
            if (flags & NET_EVT_LINK_UP)
            {
                if (g_clientstate == CLIENT_STATE_IDLE)
                {
                    TCP_Client_init();
                    g_clientstate = CLIENT_STATE_CONNECTING;
                    g_stateTick = osKernelGetTickCount();
                }
            }

            if (flags & NET_EVT_CLIENT_DISCONNECTED)
            {
                client_close();
                g_stateTick = osKernelGetTickCount();
                g_clientstate = CLIENT_STATE_CONNECTING;
            }

            if (flags & NET_EVT_CFG_UPDATED)
            {
                client_close();
                g_stateTick = osKernelGetTickCount();
                g_clientstate = CLIENT_STATE_RECONNECT_WAIT;
            }

            if (flags & NET_EVT_CLIENT_RX)
            {
                if (g_clientstate == CLIENT_STATE_CONNECTED)
                {
                    osSemaphoreRelease(clientRxSem);
                }
            }
        }

        /* ---------- 状态机 ---------- */
        switch (g_clientstate)
        {
        case CLIENT_STATE_CONNECTING:
            if (osKernelGetTickCount() - g_stateTick > CONNECT_TIMEOUT_MS)
            {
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
            /* 掉线检测 */
            if (!g_clientPcb || g_clientPcb->state != ESTABLISHED)
            {
                client_close();
                g_clientstate = CLIENT_STATE_RECONNECT_WAIT;
                g_stateTick = osKernelGetTickCount();
            }
            else
            {
                if (!oe_en)
                {
                    oe_en = 1;
                    Open_OEH();
                }
            }
            break;

        case CLIENT_STATE_RECONNECT_WAIT:
            if (osKernelGetTickCount() - g_stateTick > RECONNECT_INTERVAL_MS)
            {
                client_close();
                TCP_Client_init();

                g_clientstate = CLIENT_STATE_CONNECTING;
                g_stateTick = osKernelGetTickCount();
            }
            break;

        default:
            break;
        }

        osDelay(50);
    }
}