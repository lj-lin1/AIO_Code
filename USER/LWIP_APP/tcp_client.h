#pragma once

#include "main.h"
#include "cmsis_os2.h"
#include "RingBuffer.h"

extern osEventFlagsId_t g_clientEvent;

extern RingBuffer clientRecvBuf;

/* ================= �ӿ� ================= */
/* ��ʼ�� */
void TCP_Client_init(void);

/* ���� */
void TCP_Client_Task(void *argument);

/* ���ƽӿڣ�����client���ݸı䣩 */
void TCP_Client_RequestReconfig(void);

/**
 * @brief ���÷�������Ϣ������ģ����ã�
 */
void TCP_Client_SetServer(uint8_t ip1, uint8_t ip2, uint8_t ip3, uint8_t ip4, uint16_t port);

bool TCP_Client_Send(const uint8_t *buf, uint16_t len);