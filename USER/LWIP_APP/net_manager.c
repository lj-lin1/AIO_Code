#include "net_manager.h"
#include "RingBuffer.h"
#include "lwip/netif.h"
#include "tcp_server.h"

osEventFlagsId_t g_netEvent;
net_state_t g_netState = NET_STATE_LINK_DOWN;

extern RingBuffer netRecvBuf;
extern struct netif gnetif;

static bool netif_link_up(void)
{
    return netif_is_link_up(&gnetif) != 0;
}

void TCP_Manager_Task(void *argument)
{
    g_netEvent = osEventFlagsNew(NULL);
    TCP_Server_Init();

    for (;;)
    {
        struct netconn *newconn = NULL;

        /* 1. 检查是否有新连接（accept 非阻塞） */
        err_t err = TCP_Server_Accept(&newconn);
        if (err == ERR_OK)
        {
            /* 新连接建立：踢掉旧连接，接管新连接 */
            TCP_Server_CloseActive();
            TCP_Server_SetActive(newconn);
            g_netState = NET_STATE_CONNECTED;
            continue;
        }
        if (err != ERR_WOULDBLOCK)
        {
            /* 监听连接异常：重建监听 */
            TCP_Server_Restart();
            osDelay(100);
            continue;
        }

        /* 2. 无新连接：服务当前活动连接（单次 recv，超时用于轮询链路） */
        if (g_conn)
        {
            err = TCP_Server_Serve(g_conn);
            if (err == ERR_OK)
                continue;

            if (err == ERR_TIMEOUT)
            {
                if (!netif_link_up())
                {
                    TCP_Server_CloseActive();
                    RB_SkipBytes(&netRecvBuf, RB_GetAvailable(&netRecvBuf));
                    g_netState = NET_STATE_LINK_DOWN;
                }
                continue;
            }

            /* 连接关闭/错误 */
            TCP_Server_CloseActive();
            RB_SkipBytes(&netRecvBuf, RB_GetAvailable(&netRecvBuf));
            g_netState = netif_link_up() ? NET_STATE_WAIT_ACCEPT : NET_STATE_LINK_DOWN;
            continue;
        }

        /* 3. 空闲：轮询链路状态 */
        if (netif_link_up() && g_netState == NET_STATE_LINK_DOWN)
            g_netState = NET_STATE_WAIT_ACCEPT;
        osDelay(10);
    }
}
