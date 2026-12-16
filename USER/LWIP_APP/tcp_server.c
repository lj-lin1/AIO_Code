#include "tcp_server.h"
#include "RingBuffer.h"
#include "cmsis_os2.h"
#include "lwip/ip.h"
#include "lwip/tcp.h"
#include "net_manager.h"
#include <string.h>

#define TCP_KEEPIDLE_DEFAULT 60000
#define TCP_KEEPINTVL_DEFAULT 10000
#define TCP_KEEPCNT_DEFAULT 5

RingBuffer serverRecvBuf = {0};

typedef enum
{
    SERVER_STATE_IDLE,
    SERVER_STATE_LISTEN,
    SERVER_STATE_CONNECTED
} server_state_t;
server_state_t g_serverState = SERVER_STATE_IDLE;

extern osSemaphoreId_t serverRxSem;
extern uint32_t g_ms_tick;
osEventFlagsId_t g_serverEvent;

static struct netconn *g_listenConn = NULL;
static struct netconn *g_sessionConn = NULL;
tcp_session_t *g_session = NULL;
static uint8_t g_accepting_in_progress = 0; /* 防止重复调用 netconn_accept */

void TCP_Server_Init(void)
{
    uint16_t port = AIO_Parameter.AIOPort[0] << 8 | AIO_Parameter.AIOPort[1];

    g_listenConn = netconn_new(NETCONN_TCP);
    if (!g_listenConn)
        return;

    if (netconn_bind(g_listenConn, IP_ADDR_ANY, port) != ERR_OK)
    {
        netconn_delete(g_listenConn);
        g_listenConn = NULL;
        return;
    }

    netconn_set_recvtimeout(g_listenConn, 100);

    if (netconn_listen(g_listenConn) != ERR_OK)
    {
        netconn_delete(g_listenConn);
        g_listenConn = NULL;
        return;
    }

    g_serverState = SERVER_STATE_LISTEN;
}

void TCP_Server_DeInit(void)
{
    if (g_sessionConn)
    {
        netconn_delete(g_sessionConn);
        g_sessionConn = NULL;
    }
    if (g_session)
    {
        free(g_session);
        g_session = NULL;
    }
    if (g_listenConn)
    {
        netconn_delete(g_listenConn);
        g_listenConn = NULL;
    }
    g_accepting_in_progress = 0;
    g_serverState = SERVER_STATE_IDLE;
}

bool Tcp_Ser_Send(const uint8_t *buf, uint16_t len)
{
    if (!buf || len == 0)
        return false;
    if (!g_sessionConn)
        return false;
    if (!g_session || !g_session->connected)
        return false;

    err_t err = netconn_write(g_sessionConn, buf, len, NETCONN_COPY);
    return (err == ERR_OK);
}

void TcpMgr_Task(void *argument)
{
    osDelay(500);
    g_serverEvent = osEventFlagsNew(NULL);

    for (;;)
    {
        uint32_t flags = osEventFlagsGet(g_serverEvent);

        /* Link down */
        if (flags & NET_EVT_LINK_DOWN)
        {
            osEventFlagsClear(g_serverEvent, NET_EVT_LINK_DOWN);
            TCP_Server_DeInit();
            g_serverState = SERVER_STATE_IDLE;
        }

        /* Link up */
        if (flags & NET_EVT_LINK_UP)
        {
            osEventFlagsClear(g_serverEvent, NET_EVT_LINK_UP);
            if (g_serverState == SERVER_STATE_IDLE)
                TCP_Server_Init();
        }

        switch (g_serverState)
        {
        case SERVER_STATE_LISTEN:
            if (!g_listenConn)
                break;

            struct netconn *newconn = NULL;
            err_t err = netconn_accept(g_listenConn, &newconn);
            if (err == ERR_OK && newconn)
            {
                /* 清理旧连接 */
                if (g_sessionConn)
                {
                    netconn_delete(g_sessionConn);
                    g_sessionConn = NULL;
                }
                if (g_session)
                {
                    free(g_session);
                    g_session = NULL;
                }

                g_sessionConn = newconn;
                netconn_set_recvtimeout(g_sessionConn, 100);

                /* 创建会话信息 */
                tcp_session_t *s = malloc(sizeof(tcp_session_t));
                if (s)
                {
                    memset(s, 0, sizeof(*s));
                    s->conn = g_sessionConn;
                    s->connected = true;
                    s->last_rx_time = g_ms_tick;
                    s->last_tx_time = g_ms_tick;
                    g_session = s;

                    g_serverState = SERVER_STATE_CONNECTED;
                    osEventFlagsSet(g_serverEvent, NET_EVT_SERVER_CONNECTED);
                }
                else
                {
                    /* malloc 失败，删除连接 */
                    netconn_delete(g_sessionConn);
                    g_sessionConn = NULL;
                }
            }
            else if (err != ERR_TIMEOUT)
            {
                /* 非超时错误，可能是严重问题 */
                g_serverState = SERVER_STATE_IDLE;
                TCP_Server_DeInit();
                TCP_Server_Init();
            }
            break;

        case SERVER_STATE_CONNECTED:
            if (!g_sessionConn)
            {
                g_serverState = SERVER_STATE_LISTEN;
                osEventFlagsSet(g_serverEvent, NET_EVT_SERVER_DISCONNECTED);
                break;
            }

            {
                struct netbuf *buf = NULL;
                err_t err = netconn_recv(g_sessionConn, &buf);
                if (err == ERR_OK && buf)
                {
                    if (g_session)
                        g_session->last_rx_time = g_ms_tick;

                    /* 直接遍历 pbuf 链表，而不是使用 netbuf_next */
                    struct pbuf *p = buf->p;
                    while (p != NULL)
                    {
                        RB_PutByte_Bulk(&serverRecvBuf, (uint8_t *)p->payload, p->len);
                        p = p->next;
                    }
                    netbuf_delete(buf);

                    osSemaphoreRelease(serverRxSem);
                }
                else if (err != ERR_TIMEOUT)
                {
                    /* Connection closed or error */
                    netconn_delete(g_sessionConn);
                    g_sessionConn = NULL;
                    if (g_session)
                    {
                        free(g_session);
                        g_session = NULL;
                    }
                    g_serverState = SERVER_STATE_LISTEN;
                    osEventFlagsSet(g_serverEvent, NET_EVT_SERVER_DISCONNECTED);
                }
            }
            break;

        default:
            break;
        }

        osDelay(5);
    }
}
