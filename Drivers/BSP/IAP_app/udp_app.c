#include "udp_app.h"
#include "RingBuffer.h"
#include "cmsis_os2.h"
#include "lwip/api.h"
#include "lwip/ip_addr.h"
#include "lwip/netbuf.h"
#include <string.h>

/* ================= 变量 ================= */
osMessageQueueId_t udpRxQueue;
RingBuffer udpRecvBuf = {0};

/* UDP netconn */
static struct netconn *g_udp_conn = NULL;

/* ================= 初始化 ================= */
bool UDP_Init(void)
{
    if (g_udp_conn != NULL)
    {
        netconn_delete(g_udp_conn);
        g_udp_conn = NULL;
    }

    g_udp_conn = netconn_new(NETCONN_UDP);
    if (!g_udp_conn)
        return false;

    if (netconn_bind(g_udp_conn, IP_ADDR_ANY, UDP_PORT) != ERR_OK)
    {
        netconn_delete(g_udp_conn);
        g_udp_conn = NULL;
        return false;
    }

    netconn_set_recvtimeout(g_udp_conn, 100);

    return true;
}

/* ================= 接收一包 ================= */
bool UDP_Recv(udp_peer_t *peer, uint16_t *len)
{
    if (!g_udp_conn || !peer || !len)
        return false;

    struct netbuf *buf = NULL;
    err_t err = netconn_recv(g_udp_conn, &buf);
    if (err != ERR_OK || !buf)
    {
        if (buf)
            netbuf_delete(buf);
        return false;
    }

    if (buf->p == NULL)
    {
        netbuf_delete(buf);
        return false;
    }

    uint16_t total_len = netbuf_len(buf);
    if (total_len == 0U || total_len > UDP_RX_MAX_FRAME_LEN ||
        RB_GetFreeSpace(&udpRecvBuf) < total_len)
    {
        // 超长或缓冲区不足：整包丢弃，避免写入半包导致后续错位
        netbuf_delete(buf);
        return false;
    }

    ip_addr_copy(peer->addr, *netbuf_fromaddr(buf));
    peer->port = netbuf_fromport(buf);
    *len = total_len;

    for (struct pbuf *p = buf->p; p != NULL; p = p->next)
    {
        RB_PutByte_Bulk(&udpRecvBuf, (uint8_t *)p->payload, p->len);
    }

    netbuf_delete(buf);
    return true;
}

/* ================= 发送 ================= */
static bool udp_send_to(const ip_addr_t *ip, uint16_t port,
                        const uint8_t *buf, uint16_t len)
{
    if (!g_udp_conn || !ip || !buf || len == 0)
        return false;

    struct netbuf *nb = netbuf_new();
    if (!nb)
        return false;

    void *payload = netbuf_alloc(nb, len);
    if (!payload)
    {
        netbuf_delete(nb);
        return false;
    }

    memcpy(payload, buf, len);

    err_t err = netconn_sendto(g_udp_conn, nb, ip, port);
    netbuf_delete(nb);

    return (err == ERR_OK);
}

bool UDP_Send(const ip_addr_t *ip, uint16_t port,
              const uint8_t *buf, uint16_t len)
{
    return udp_send_to(ip, port, buf, len);
}

bool UDP_SendBroadcast(uint16_t port,
                       const uint8_t *buf, uint16_t len)
{
    ip_addr_t broadcast_ip;
    ip_addr_set_ip4_u32(&broadcast_ip, PP_HTONL(0xFFFFFFFF));

    return udp_send_to(&broadcast_ip, port, buf, len);
}
