#include "tcp_server.h"
#include "RingBuffer.h"
#include "cmsis_os2.h"
#include "iap_cmd.h"
#include "lwip/api.h"
#include "lwip/netbuf.h"
#include "lwip/tcp.h"
#include "stm32f4xx.h"
#include "w25qxx.h"
#include <string.h>

#define TCP_RECV_POLL_MS    200  // recv 轮询超时

#define TCP_KEEPIDLE_DEFAULT 60000  // 60s 无数据开始探测
#define TCP_KEEPINTVL_DEFAULT 10000 // 每10s发一次探测
#define TCP_KEEPCNT_DEFAULT 5       // 最多5次

NET_Parameter_t net_param = {
    .IP = {0},
    .NETMASK = {0},
    .WG = {0},
    .PORT = 10028,
    .MAC = {0},
};

/* 接收缓存 */
RingBuffer netRecvBuf = {0};

/* 当前活动连接（单连接） */
struct netconn *g_conn = NULL;
static struct netconn *g_listen = NULL;
static osMutexId_t g_conn_mutex = NULL;

extern osSemaphoreId_t netRxSem;

/* ================= Server Init ================= */
void TCP_Server_Init(void)
{
    if (g_listen)
        return;

    if (g_conn_mutex == NULL)
        g_conn_mutex = osMutexNew(NULL);

    g_listen = netconn_new(NETCONN_TCP);
    if (!g_listen)
        return;

    if (netconn_bind(g_listen, IP_ADDR_ANY, TCP_Server_PORT) != ERR_OK)
    {
        netconn_delete(g_listen);
        g_listen = NULL;
        return;
    }

    netconn_listen(g_listen);
    netconn_set_nonblocking(g_listen, 1); // accept 非阻塞，便于与 recv 交替轮询
}

static void netconn_close_and_delete(struct netconn *conn)
{
    if (!conn)
        return;

    netconn_close(conn);
    while (netconn_delete(conn) != ERR_OK)
        osDelay(10);
}

void TCP_Server_Restart(void)
{
    netconn_close_and_delete(g_listen);
    g_listen = NULL;
    TCP_Server_Init();
}

/* ================= Accept ================= */
err_t TCP_Server_Accept(struct netconn **newconn)
{
    if (!g_listen)
        return ERR_ARG;

    return netconn_accept(g_listen, newconn); // 非阻塞：无连接返回 ERR_WOULDBLOCK
}

/* ================= Recv ================= */
err_t TCP_Server_Serve(struct netconn *conn)
{
    struct netbuf *buf = NULL;
    err_t err = netconn_recv(conn, &buf);

    if (err != ERR_OK)
        return err; // ERR_TIMEOUT / ERR_CLSD / ERR_*

    for (struct pbuf *q = buf->p; q != NULL; q = q->next)
        RB_PutByte_Bulk(&netRecvBuf, (uint8_t *)q->payload, q->len);

    netbuf_delete(buf);

    osSemaphoreRelease(netRxSem); // 通知 TcpParse_Task
    return ERR_OK;
}

/* ================= 接管新连接 ================= */
void TCP_Server_SetActive(struct netconn *newconn)
{
    if (g_conn_mutex)
        osMutexAcquire(g_conn_mutex, osWaitForever);
    g_conn = newconn;
    if (g_conn_mutex)
        osMutexRelease(g_conn_mutex);

    netconn_set_recvtimeout(newconn, TCP_RECV_POLL_MS);

    /* 开启 KeepAlive（netconn 无直接接口，需访问底层 tcp_pcb） */
    if (newconn->pcb.tcp != NULL)
    {
        newconn->pcb.tcp->so_options |= SOF_KEEPALIVE;
        newconn->pcb.tcp->keep_idle = TCP_KEEPIDLE_DEFAULT;
        newconn->pcb.tcp->keep_intvl = TCP_KEEPINTVL_DEFAULT;
        newconn->pcb.tcp->keep_cnt = TCP_KEEPCNT_DEFAULT;
    }
}

/* ================= 关闭当前活动连接 ================= */
void TCP_Server_CloseActive(void)
{
    if (g_conn_mutex)
        osMutexAcquire(g_conn_mutex, osWaitForever);

    struct netconn *conn = g_conn;
    g_conn = NULL;
    netconn_close_and_delete(conn);

    if (g_conn_mutex)
        osMutexRelease(g_conn_mutex);
}

/* ================= Net_Send ================= */
bool Net_Send(const uint8_t *buf, uint16_t len)
{
    err_t err = ERR_ARG;

    if (!buf || len == 0)
        return false;

    if (g_conn_mutex)
        osMutexAcquire(g_conn_mutex, osWaitForever);

    struct netconn *conn = g_conn;
    if (conn)
        err = netconn_write(conn, buf, len, NETCONN_COPY);

    if (g_conn_mutex)
        osMutexRelease(g_conn_mutex);

    return (err == ERR_OK);
}

void PowerOnIpSet(void)
{
    uint32_t sn0 = 0;
    NET_Parameter_t net_param_tmp = {0};
    uint8_t IP_CHECK_MSG[6] = "setip";
    sn0 = *(__IO uint32_t *)(0x1FFF7A10); // 获取STM32的唯一ID的前24位作为MAC地址后三字节
    // MAC地址设置(高三字节固定为:2.0.0,低三字节用STM32唯一ID)
    net_param.MAC[0] = 0xD0; // 高三字节(IEEE称之为组织唯一ID,OUI)地址固定为:2.0.0
    net_param.MAC[1] = 0xE0; // 高三位是苹果电脑的MAC地址
    net_param.MAC[2] = 0x40;
    net_param.MAC[3] = (sn0 >> 16) & 0XFF; // 低三字节用STM32的唯一ID
    net_param.MAC[4] = (sn0 >> 8) & 0XFFF;
    net_param.MAC[5] = sn0 & 0XFF;

    // 更改为flash
    W25Q256_Read(W25QXXIPADDR, (uint8_t *)&net_param_tmp, sizeof(NET_Parameter_t));

    if (memcmp(net_param_tmp.MAGIC, IP_CHECK_MSG, 5) == 0)
    {
        Git_info_To_mainAPP(&net_param_tmp);
        memcpy(&net_param, &net_param_tmp, sizeof(NET_Parameter_t));
    }
    else
    {
        Git_info_To_mainAPP(&net_param);
        memcpy(&net_param.MAGIC, IP_CHECK_MSG, 6);
        W25Q256_WriteAutoErase(W25QXXIPADDR, (uint8_t *)&net_param, sizeof(NET_Parameter_t));
    }
}
