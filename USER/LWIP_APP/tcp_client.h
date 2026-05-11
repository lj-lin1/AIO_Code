#pragma once

#include "main.h"
#include "cmsis_os2.h"
#include "RingBuffer.h"

extern osEventFlagsId_t g_clientEvent;

extern RingBuffer clientRecvBuf;

/* ================= 接口 ================= */
/* 初始化 */
void TCP_Client_init(void);

/* 任务 */
void TCP_Client_Task(void *argument);

/* 控制接口（用于client数据改变） */
void TCP_Client_RequestReconfig(void);

/**
 * @brief 设置服务器信息（配置模块调用）
 */
void TCP_Client_SetServer(uint8_t ip1, uint8_t ip2, uint8_t ip3, uint8_t ip4, uint16_t port);

bool TCP_Client_Send(const uint8_t *buf, uint16_t len);

void TCP_Client_Task(void *argument);