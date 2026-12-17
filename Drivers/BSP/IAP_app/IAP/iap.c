#include "iap.h"
#include "RingBuffer.h"
#include "cmsis_os2.h"
#include "config_info.h"
#include "crc.h"
#include "iap_cmd.h"
#include "iap_test_cmd.h"
#include "udp_app.h"

extern RingBuffer udpRecvBuf;
extern osMessageQueueId_t udpRxQueue;

/**
 * @brief 解析当前 UDP 数据包（只消费属于本包的 pkt_len 字节）
 *
 * @param peer    本包来源地址/端口
 * @param pkt_len 本包字节长度
 */
void UDP_IAP_CmdHandler(udp_peer_t *peer, uint16_t pkt_len)
{
    static uint8_t frame_buf[FRAME_MAX_LEN * 4] = {0};
    uint32_t remaining = pkt_len;

    while (remaining >= (FRAME_MIN_LEN * 4))
    {
        /* ---------- 帧头 ---------- */
        uint8_t head_buf[4];
        if (RB_PeekBlock(&udpRecvBuf, 0, head_buf, 4) != 4)
            break;

        uint32_t head =
            ((uint32_t)head_buf[0]) |
            ((uint32_t)head_buf[1] << 8) |
            ((uint32_t)head_buf[2] << 16) |
            ((uint32_t)head_buf[3] << 24);

        if (head != FRAME_HEAD)
        {
            RB_SkipBytes(&udpRecvBuf, 1);
            remaining--;
            continue;
        }

        /* ---------- 长度 ---------- */
        if (remaining < (FRAME_LEN_OFFSET + 1) * 4)
            break;

        uint8_t len_buf[4];
        RB_PeekBlock(&udpRecvBuf, FRAME_LEN_OFFSET * 4, len_buf, 4);

        uint32_t payload_len =
            ((uint32_t)len_buf[0]) |
            ((uint32_t)len_buf[1] << 8) |
            ((uint32_t)len_buf[2] << 16) |
            ((uint32_t)len_buf[3] << 24);

        if (payload_len > 256U)
        {
            RB_SkipBytes(&udpRecvBuf, 1);
            remaining--;
            continue;
        }

        uint32_t frame_len = (payload_len + FRAME_MIN_LEN) * 4;

        /* ---------- 本包内不完整/超长：丢弃本包剩余字节 ---------- */
        if (frame_len > sizeof(frame_buf) || frame_len > remaining)
            break;

        RB_PeekBlock(&udpRecvBuf, 0, frame_buf, frame_len);

        iap_frame_t *frame = (iap_frame_t *)frame_buf;

        /* ---------- CRC ---------- */
        uint32_t crc = HAL_CRC_Calculate(&hcrc,
                                         (uint32_t *)frame,
                                         frame->len + 4);

        if (crc != frame->data_crc[frame->len])
        {
            RB_SkipBytes(&udpRecvBuf, 1);
            remaining--;
            continue;
        }

        /* ---------- 消费本帧 ---------- */
        RB_SkipBytes(&udpRecvBuf, frame_len);
        remaining -= frame_len;

        /* ---------- CMD 分发（只处理 0x00004Bxx 上位机命令） ---------- */
        uint32_t cmd = frame->cmd;
        if ((cmd & 0xFFFFFF00U) != IAP_HOST_CMD_BASE)
            continue;

        uint8_t fn = (uint8_t)(cmd & 0xFFU);
        if (fn < IAP_CMD_TABLE_SIZE)
        {
            g_iap_cmd_table[fn](peer, frame);
        }
        else if (fn >= IAP_TEST_CMD_BASE &&
                 fn < (IAP_TEST_CMD_BASE + IAP_TEST_CMD_COUNT))
        {
            iap_test_cmd_dispatch(peer, frame);
        }
    }

    /* 消费本包剩余无效/不完整字节，保证与下一包边界对齐 */
    if (remaining > 0U)
    {
        RB_SkipBytes(&udpRecvBuf, (uint16_t)remaining);
    }
}

void Iap_Task(void *argument)
{
    osDelay(1000);

    for (;;)
    {
        udp_rx_item_t item;
        if (osMessageQueueGet(udpRxQueue, &item, NULL, osWaitForever) == osOK)
        {
            UDP_IAP_CmdHandler(&item.peer, item.len);
        }
        osDelay(5);
    }
}
