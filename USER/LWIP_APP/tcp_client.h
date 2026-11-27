#pragma once

#include "main.h"
#include "cmsis_os2.h"
#include "RingBuffer.h"

extern osEventFlagsId_t g_clientEvent;

extern RingBuffer clientRecvBuf;

/* ================= API ================= */
void TCP_Client_init(void);

void TCP_Client_Task(void *argument);

/* 解耦后，客户端的数据被修改了 */
void TCP_Client_RequestReconfig(void);

/**
 * @brief 主要解耦信息模块模板化的
 */
void TCP_Client_SetServer(uint8_t ip1, uint8_t ip2, uint8_t ip3, uint8_t ip4, uint16_t port);

bool TCP_Client_Send(const uint8_t *buf, uint16_t len);