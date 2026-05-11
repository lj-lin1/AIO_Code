#include "tcp_server.h"
#include "RingBuffer.h"
#include "cmsis_os2.h"
#include "lwip/tcpip.h"
#include "net_manager.h"
#include "stm32f4xx.h"
#include "w25qxx.h"
#include <string.h>

#define TCP_KEEPIDLE_DEFAULT 60000  // 60s 无数据开始探测
#define TCP_KEEPINTVL_DEFAULT 10000 // 每10s发一次探测
#define TCP_KEEPCNT_DEFAULT 5       // 最多5次

/* 接收缓存 */
RingBuffer serverRecvBuf = {0};

typedef enum
{
    SERVER_STATE_IDLE,
    SERVER_STATE_LISTEN,
    SERVER_STATE_CONNECTED
} server_state_t;
server_state_t g_serverState = SERVER_STATE_LISTEN;

extern osSemaphoreId_t serverRxSem;

extern uint32_t g_ms_tick;
osEventFlagsId_t g_serverEvent;

/* 当前会话 */
tcp_session_t *g_session = NULL;

void TcpMgr_OnConnected(void)
{
    g_serverState = SERVER_STATE_CONNECTED;
}

/* ================= recv 回调 ================= */
static err_t tcp_server_recv(void *arg,
                             struct tcp_pcb *pcb,
                             struct pbuf *p,
                             err_t err)
{
    tcp_session_t *s = (tcp_session_t *)arg;

    /* 对端正常关闭 */
    if (p == NULL)
    {
        tcp_arg(pcb, NULL);
        tcp_recv(pcb, NULL);
        tcp_err(pcb, NULL);
        tcp_close(pcb);
        g_session = NULL;
        free(s);

        osEventFlagsSet(g_serverEvent, NET_EVT_SERVER_DISCONNECTED);
        return ERR_OK;
    }

    s->last_rx_time = g_ms_tick;

    for (struct pbuf *q = p; q; q = q->next)
    {
        RB_PutByte_Bulk(&serverRecvBuf,
                        (uint8_t *)q->payload,
                        q->len);
    }

    tcp_recved(pcb, p->tot_len);
    pbuf_free(p);

    osEventFlagsSet(g_serverEvent, NET_EVT_SERVER_RX);
    return ERR_OK;
}

/* ================= err 回调（唯一释放点） ================= */
static void tcp_server_err(void *arg, err_t err)
{
    tcp_session_t *s = (tcp_session_t *)arg;

    if (s && s == g_session)
    {
        free(s);
        g_session = NULL;
    }

    g_session = NULL;

    /* 通知 NetManager 回到监听态 */
    osEventFlagsSet(g_serverEvent, NET_EVT_SERVER_DISCONNECTED);
}

/* ================= accept 回调 ================= */

static void tcp_server_kill_session(void)
{
    if (g_session && g_session->pcb)
    {
        /* 此函数仅在 tcpip 线程回调(accept/recv)中被调用，
         * 此时已持有 tcpip core lock，无需再次加锁 */
        tcp_arg(g_session->pcb, NULL);
        tcp_recv(g_session->pcb, NULL);
        tcp_err(g_session->pcb, NULL);

        tcp_abort(g_session->pcb);

        free(g_session);
        g_session = NULL;

        osEventFlagsSet(g_serverEvent, NET_EVT_SERVER_DISCONNECTED);
    }
}
static err_t tcp_server_accept(void *arg,
                               struct tcp_pcb *pcb,
                               err_t err)
{
    /* 只允许一个连接 */
    if (g_session)
    {
        tcp_server_kill_session();
        return ERR_ABRT;
    }

    tcp_session_t *s = malloc(sizeof(tcp_session_t));
    if (!s)
        return ERR_MEM;

    memset(s, 0, sizeof(*s));
    s->pcb = pcb;
    s->connected = true;
    s->last_rx_time = g_ms_tick;
    s->last_tx_time = g_ms_tick;

    g_session = s;

    tcp_arg(pcb, s);
    tcp_recv(pcb, tcp_server_recv);
    tcp_err(pcb, tcp_server_err);

    /* 开启KeepAlive */
    pcb->so_options |= SOF_KEEPALIVE;

    pcb->keep_idle = TCP_KEEPIDLE_DEFAULT;   // 60s
    pcb->keep_intvl = TCP_KEEPINTVL_DEFAULT; // 10s
    pcb->keep_cnt = TCP_KEEPCNT_DEFAULT;

    TcpMgr_OnConnected();
    return ERR_OK;
}

/* ================= Server Init ================= */
void TCP_Server_Init(void)
{
    LOCK_TCPIP_CORE();
    struct tcp_pcb *pcb = tcp_new();
    if (!pcb)
    {
        UNLOCK_TCPIP_CORE();
        return;
    }

    if (tcp_bind(pcb, IP_ADDR_ANY, AIO_Parameter.AIOPort[0] << 8 | AIO_Parameter.AIOPort[1]) != ERR_OK)
    {
        tcp_close(pcb);
        UNLOCK_TCPIP_CORE();
        return;
    }

    pcb = tcp_listen_with_backlog(pcb, 1);
    tcp_accept(pcb, tcp_server_accept);
    UNLOCK_TCPIP_CORE();
}

void TCP_Server_DeInit(void)
{
    if (g_session && g_session->pcb)
    {
        LOCK_TCPIP_CORE();
        tcp_close(g_session->pcb);
        UNLOCK_TCPIP_CORE();
    }
}

/* ================= Tcp_Send ================= */

typedef struct
{
    struct tcp_pcb *pcb;
    uint8_t *data;
    uint16_t len;
} net_send_ctx_t;

static void tcp_ser_send_cb(void *arg)
{
    net_send_ctx_t *ctx = (net_send_ctx_t *)arg;

    if (ctx && ctx->pcb &&
        g_session &&
        g_session->pcb == ctx->pcb &&
        g_session->connected)
    {
        tcp_nagle_disable(ctx->pcb);
        if (tcp_write(ctx->pcb,
                      ctx->data,
                      ctx->len,
                      TCP_WRITE_FLAG_COPY) == ERR_OK)
        {
            tcp_output(ctx->pcb);
        }
    }

    if (ctx)
    {
        free(ctx->data);
        free(ctx);
    }
}

bool Tcp_Ser_Send(const uint8_t *buf, uint16_t len)
{
    if (!buf || len == 0)
        return false;

    net_send_ctx_t *ctx = malloc(sizeof(net_send_ctx_t));
    if (!ctx)
        return false;

    ctx->data = malloc(len);
    if (!ctx->data)
    {
        free(ctx);
        return false;
    }

    memcpy(ctx->data, buf, len);
    ctx->len = len;

    /* 在锁保护下读取 g_session 和 pcb 指针，防止与 recv/err 回调竞态 */
    LOCK_TCPIP_CORE();
    if (!g_session || !g_session->connected || !g_session->pcb)
    {
        UNLOCK_TCPIP_CORE();
        free(ctx->data);
        free(ctx);
        return false;
    }
    ctx->pcb = g_session->pcb;
    UNLOCK_TCPIP_CORE();

    if (tcpip_callback(tcp_ser_send_cb, ctx) != ERR_OK)
    {
        free(ctx->data);
        free(ctx);
        return false;
    }

    return true;
}

void TcpMgr_Task(void *argument)
{
    g_serverEvent = osEventFlagsNew(NULL);

    for (;;)
    {
        uint32_t flags = osEventFlagsWait(
            g_serverEvent,
            NET_EVT_LINK_UP |
                NET_EVT_LINK_DOWN |
                NET_EVT_SERVER_RX |
                NET_EVT_SERVER_DISCONNECTED,
            osFlagsWaitAny,
            osWaitForever);

        /* ================= 链路断开 ================= */
        if (flags & NET_EVT_LINK_DOWN)
        {
            g_serverState = SERVER_STATE_IDLE;

            TCP_Server_DeInit();
        }

        /* ================= 链路恢复 ================= */
        if (flags & NET_EVT_LINK_UP)
        {
            if (g_serverState == SERVER_STATE_IDLE)
            {
                TCP_Server_Init();
                g_serverState = SERVER_STATE_LISTEN;
            }
        }

        /* ================= Server被动断开 ================= */
        if (flags & NET_EVT_SERVER_DISCONNECTED)
        {
            if (g_serverState == SERVER_STATE_CONNECTED)
                g_serverState = SERVER_STATE_LISTEN;
        }

        /* ================= Server数据 ================= */
        if (flags & NET_EVT_SERVER_RX)
        {
            if (g_serverState == SERVER_STATE_CONNECTED)
                osSemaphoreRelease(serverRxSem);
        }

        osDelay(5);
    }
}