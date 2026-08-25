#ifndef TCP_SERVER_H
#define TCP_SERVER_H

#include "lwip/api.h"
#include <stdbool.h>
#include <stdint.h>

/*********************开发板ip及MAC定义*****************************/
typedef struct __attribute__((packed)) {
    uint8_t MAGIC[6];
    uint8_t IP[4];
    uint8_t NETMASK[4];
    uint8_t WG[4];
    uint16_t PORT;
    uint8_t MAC[6];
} NET_Parameter_t;

extern NET_Parameter_t net_param;

#define IMT407G_IP       net_param.IP[0], net_param.IP[1], net_param.IP[2], net_param.IP[3]                       // 开发板ip
#define IMT407G_NETMASK  net_param.NETMASK[0], net_param.NETMASK[1], net_param.NETMASK[2], net_param.NETMASK[3]   // 开发板子网掩码
#define IMT407G_WG       net_param.WG[0], net_param.WG[1], net_param.WG[2], net_param.WG[3]                       // 开发板子网关
#define IMT407G_MAC_ADDR net_param.MAC[0], net_param.MAC[1], net_param.MAC[3], net_param.MAC[4], net_param.MAC[5] // 开发板MAC地址
#define TCP_Server_PORT  net_param.PORT

/* 当前活动连接（单连接），NULL 表示无连接 */
extern struct netconn *g_conn;

/* TCP Server 接口 */
void  TCP_Server_Init(void);                              // 创建监听 netconn（幂等）
void  TCP_Server_Restart(void);                           // 关闭监听并重建
err_t TCP_Server_Accept(struct netconn **newconn);        // 阻塞带超时 accept
err_t TCP_Server_Serve(struct netconn *conn);             // 单次 recv：ERR_OK/ERR_TIMEOUT/ERR_CLSD
void  TCP_Server_SetActive(struct netconn *newconn);      // 接管新连接（加锁赋值 + 设置收发超时）
void  TCP_Server_CloseActive(void);                       // 关闭并删除当前活动连接
bool  Net_Send(const uint8_t *buf, uint16_t len);

void PowerOnIpSet(void);

#endif
