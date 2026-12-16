/**
 ******************************************************************************
 * @file    tcp_server_cmd.c
 * @brief   协议命令处理与设备控制
 * @brief   协议:部标协议（服务端部分）
 *
 * 功能说明：
 *  0A. IP参数配置
 *  0B. 设备参数配置
 *  0D. 设备重启
 *  1D. IP参数采集
 *  1D. 设备参数采集
 *
 ******************************************************************************
 */

#include "tcp_server_cmd.h"
#include "RS232.h"
#include "RingBuffer.h"
#include "cmsis_os2.h"
#include "display.h"
#include "flash.h"
#include "iap_cmd.h"
#include "render.h"
#include "rtc.h"
#include "string.h"
#include "tcp_client.h"
#include "tcp_server.h"
#include "voice.h"
#include "w25qxx.h"

extern volatile uint8_t light_level;      // 亮度等级
const char product_info[] = {"V1.0.0.0"}; // 产品信息

extern RingBuffer serverRecvBuf; // 网络接收缓冲区

osSemaphoreId_t serverRxSem;

typedef void (*TcpSer_Cmd)(uint8_t *, uint16_t);

/* ================================================================================= */
static uint8_t SEQ = 0x00;
static uint8_t GetSeq(void)
{
    return SEQ;
}

static void SetSeq(uint8_t seq)
{
    seq = SEQ;
}

#define CRC_POLYNOM 0x8408
// init_crc 为计算crc 初始值，根据协议，该值为FFFFH
static uint16_t Calc_Crc16(uint16_t init_crc, uint8_t *crc_data, uint16_t len)
{
    uint16_t crc = init_crc, cnt, k;
    for (cnt = 0; cnt < len; cnt++)
    { // loop data length
        crc ^= crc_data[cnt];
        for (k = 0; k < 8; k++)
        { // every bit data
            if (crc & 0x1)
            {
                crc = (crc >> 1) ^ CRC_POLYNOM;
            }
            else
            {
                crc = (crc >> 1);
            }
        }
    }
    crc = (~crc) & 0xFFFF;
    return (uint16_t)crc;
}

static void S_Cmd_Send(uint8_t *buf, uint16_t len)
{
    static uint8_t send_buf[256] = {0};
    memset(send_buf, 0, sizeof(send_buf));
    memcpy(send_buf + sizeof(LEIS_CMD_t), buf, len);

    LEIS_CMD_t *send_data = (LEIS_CMD_t *)send_buf;
    send_data->STX[0] = 0xFF;
    send_data->STX[1] = 0xFF;
    send_data->VER = 0x00;
    send_data->SEQ = GetSeq();
    send_data->LEN = htonl(len);

    uint16_t crc = htons(Calc_Crc16(0xFFFF, &send_data->VER, len + sizeof(LEIS_CMD_t) - sizeof(send_data->STX)));
    memcpy(&send_data->DATA_CRC[len], &crc, 2);

    Tcp_Ser_Send((uint8_t *)send_data, len + sizeof(LEIS_CMD_t) + 2);
}

static void Cmd_00H_Test(uint8_t *inbuf, uint16_t len)
{
}

/**
 * @brief  IP参数设置
 *
 * @param  inbuf: 接收到的数据
 * @param  len: 接收到的数据长度
 */
static void Cmd_0AH_Handler(uint8_t *inbuf, uint16_t len)
{
    Cmd_0AH_t *data = (Cmd_0AH_t *)inbuf;

    RTC_SetUnixTime(ntohl(data->uinxtime));

    Cmd_A0H_t send_data = {0};
    send_data.cmd = 0xA0;
    send_data.uinxtime = ntohl(data->uinxtime);
    memcpy(send_data.LaneHex, data->aio_para.LaneHex, sizeof(send_data.LaneHex));
    memcpy(send_data.CertificationInfo, data->aio_para.Certificationinfo, sizeof(send_data.CertificationInfo));
    send_data.ErrorCode = 0XFF;

    uint8_t reserved[2] = {0};
    if ((memcmp(data->aio_para.Reserved1, reserved, 2) == 0) && (memcmp(data->aio_para.Reserved2, reserved, 2) == 0))
    {
        memcpy(&AIO_Parameter, &data->aio_para, sizeof(AIO_Parameter_t));
        send_data.ErrorCode = 0X00;

        Git_mianAPP_To_info(&AIO_Parameter);

        W25Q256_WriteAutoErase(W25QXXIPADDR, (uint8_t *)&AIO_Parameter, sizeof(AIO_Parameter_t));

        TCP_Client_SetServer(data->aio_para.ServerIP1[0], data->aio_para.ServerIP1[1], data->aio_para.ServerIP1[2],
                             data->aio_para.ServerIP1[3], data->aio_para.ServerPort1[0] << 8 | data->aio_para.ServerPort1[1]);

        TCP_Client_RequestReconfig();
    }

    S_Cmd_Send((uint8_t *)&send_data, sizeof(Cmd_A0H_t));
}

/**
 * @brief  设备参数设置
 *
 * @param  inbuf: 接收到的数据
 * @param  len: 接收到的数据长度
 */
static void Cmd_0BH_Handler(uint8_t *inbuf, uint16_t len)
{
    Cmd_0BH_t *data = (Cmd_0BH_t *)inbuf;

    Cmd_B0H_t send_data = {0};
    send_data.cmd = 0xB0;
    send_data.uinxtime = ntohl(data->uinxtime);
    memcpy(send_data.LaneHex, data->LaneHex, sizeof(send_data.LaneHex));
    memcpy(send_data.CertificationInfo, data->CertificationInfo, sizeof(send_data.CertificationInfo));
    send_data.ErrorCode = 0X00;

    uint16_t index = 0;
    for (uint8_t i = 0; i < data->DeviceNum; i++)
    {
        switch (data->Dev[index])
        {
        case 0XE4: {
            AIO_Device.Dev[E4].DeviceType = 0xE4;
            AIO_Device.Dev[E4].DeviceIndex = data->Dev[index + 1];
            AIO_Device.Dev[E4].UserData.FiterTime = data->Dev[index + 2];
            index += 13;
        }
        break;
        case 0XE6: {
            AIO_Device.Dev[E6].DeviceType = 0xE6;
            AIO_Device.Dev[E6].DeviceIndex = data->Dev[index + 1];
            AIO_Device.Dev[E6].UserData.FontLine = data->Dev[index + 2];
            index += 13;
        }
        break;
        case 0XE7: {
            AIO_Device.Dev[E7].DeviceType = 0xE7;
            AIO_Device.Dev[E7].DeviceIndex = data->Dev[index + 1];
            index += 4;
        }
        break;
        case 0XE8: {
            AIO_Device.Dev[E8].DeviceType = 0xE8;
            AIO_Device.Dev[E8].DeviceIndex = data->Dev[index + 1];
            index += 4;
        }
        break;

        case 0XF4: {
            AIO_Device.Dev[F4].DeviceType = 0xF4;
            AIO_Device.Dev[F4].DeviceIndex = data->Dev[index + 1];
            index += 12;
        }
        break;

        default:
            send_data.ErrorCode = 0XFF;
            break;
        }
    }

    W25Q256_WriteAutoErase(W25QXXDEVICE, (uint8_t *)&AIO_Device, sizeof(AIO_Device_t));

    S_Cmd_Send((uint8_t *)&send_data, sizeof(Cmd_B0H_t));
}

/**
 * @brief  设备重启
 *
 * @param  inbuf: 接收到的数据
 * @param  len: 接收到的数据长度
 */
static void Cmd_0DH_Handler(uint8_t *inbuf, uint16_t len)
{
    Cmd_0DH_t *data = (Cmd_0DH_t *)inbuf;

    Cmd_D0H_t send_data = {0};
    send_data.cmd = 0xD0;
    send_data.uinxtime = ntohl(data->uinxtime);
    memcpy(send_data.LaneHex, data->LaneHex, sizeof(send_data.LaneHex));
    memcpy(send_data.CertificationInfo, data->CertificationInfo, sizeof(send_data.CertificationInfo));
    send_data.ErrorCode = 0XFF;

    if (memcmp(data->LaneHex, AIO_Parameter.LaneHex, 2) == 0 && memcmp(data->CertificationInfo, AIO_Parameter.Certificationinfo, 2) == 0)
    {
        send_data.ErrorCode = 0X00;
        S_Cmd_Send((uint8_t *)&send_data, sizeof(Cmd_D0H_t));
        osDelay(200);
        NVIC_SystemReset();
    }
    else
    {
        S_Cmd_Send((uint8_t *)&send_data, sizeof(Cmd_D0H_t));
    }
}

/**
 * @brief  IP信息采集
 *
 * @param  inbuf: 接收到的数据
 * @param  len: 接收到的数据长度
 */
static void Cmd_1DH_Handler(uint8_t *inbuf, uint16_t len)
{
    Cmd_1DH_t *data = (Cmd_1DH_t *)inbuf;

    Cmd_D1H_t send_data = {0};
    send_data.cmd = 0xD1;
    send_data.uinxtime = ntohl(data->uinxtime);

    send_data.ErrorCode = 0X00;
    memcpy(send_data.LaneHex, AIO_Parameter.LaneHex, sizeof(send_data.LaneHex) + sizeof(send_data.Certificationinfo) + sizeof(send_data.Reserved1));
    memcpy(send_data.ServerIP1, AIO_Parameter.ServerIP1, sizeof(AIO_Parameter_t) - (sizeof(send_data.LaneHex) + sizeof(send_data.Certificationinfo) + sizeof(send_data.Reserved1)));

    S_Cmd_Send((uint8_t *)&send_data, sizeof(Cmd_D1H_t));
}

/**
 * @brief  设备信息采集
 *
 * @param  inbuf: 接收到的数据
 * @param  len: 接收到的数据长度
 */
static void Cmd_1EH_Handler(uint8_t *inbuf, uint16_t len)
{
    Cmd_1EH_t *data = (Cmd_1EH_t *)inbuf;

    static uint8_t dev_f[256] = {0};
    memset(dev_f, 0, sizeof(dev_f));

    Cmd_E1H_t *send_data = (Cmd_E1H_t *)dev_f;
    send_data->cmd = 0xE1;
    send_data->uinxtime = ntohl(data->uinxtime);
    memcpy(send_data->LaneHex, data->LaneHex, sizeof(send_data->LaneHex));
    memcpy(send_data->CertificationInfo, data->CertificationInfo, sizeof(send_data->CertificationInfo));
    send_data->DeviceNum = AIO_Device.DevNum;

    memcpy(&send_data->Dev[0], &AIO_Device.Dev[E4], sizeof(device_t));
    memcpy(&send_data->Dev[sizeof(device_t)], &AIO_Device.Dev[E6], sizeof(device_t));
    memcpy(&send_data->Dev[sizeof(device_t) * 2], &AIO_Device.Dev[E7], 4);
    memcpy(&send_data->Dev[sizeof(device_t) * 2 + 4], &AIO_Device.Dev[E8], 4);
    memcpy(&send_data->Dev[sizeof(device_t) * 2 + 8], &AIO_Device.Dev[F4], 4);

    S_Cmd_Send((uint8_t *)send_data, sizeof(Cmd_E1H_t) + sizeof(device_t) * 3 + 12);
}

static uint8_t getCmdNo(uint8_t cmd)
{
    if (cmd == 0x0A)
        return 1;
    else if (cmd == 0x0B)
        return 2;
    else if (cmd == 0x0D)
        return 3;
    else if (cmd == 0x1D)
        return 4;
    else if (cmd == 0x1E)
        return 5;
    else
        return 0;
}

static TcpSer_Cmd cmd_functions[] = {
    Cmd_00H_Test,
    Cmd_0AH_Handler,
    Cmd_0BH_Handler,
    Cmd_0DH_Handler,
    Cmd_1DH_Handler,
    Cmd_1EH_Handler,
};

static void TCP_CMD_Parse(void)
{
    while (RB_GetAvailable(&serverRecvBuf) >= 10)
    {
        LEIS_CMD_t temp_f = {0};
        RB_PeekBlock(&serverRecvBuf, 0, (uint8_t *)&temp_f, sizeof(LEIS_CMD_t));

        if (temp_f.STX[0] != 0xFF || temp_f.STX[1] != 0xFF)
        {
            RB_SkipBytes(&serverRecvBuf, 1);
            continue;
        }

        SetSeq(temp_f.SEQ);

        uint16_t d_len = ntohl(temp_f.LEN);
        uint16_t f_len = sizeof(LEIS_CMD_t) + d_len + 2;

        static uint8_t rebuf[512] = {0};
        memset(rebuf, 0, sizeof(rebuf));

        if (RB_GetAvailable(&serverRecvBuf) < f_len)
            continue;

        RB_PeekBlock(&serverRecvBuf, 0, rebuf, f_len);

        LEIS_CMD_t *data = (LEIS_CMD_t *)rebuf;

        uint16_t crc = Calc_Crc16(0XFFFF, &data->VER, f_len - 4);
        uint16_t f_crc = data->DATA_CRC[d_len] << 8 | data->DATA_CRC[d_len + 1];
        if (crc != f_crc)
        {
            RB_SkipBytes(&serverRecvBuf, 1);
            continue;
        }

        uint8_t cmd_no = getCmdNo(data->DATA_CRC[0]);
        if (cmd_no == 0)
        {
            RB_SkipBytes(&serverRecvBuf, 1);
            continue;
        }
        cmd_functions[cmd_no](&data->DATA_CRC[0], d_len);

        RB_SkipBytes(&serverRecvBuf, f_len);
    }
}

void TcpParse_Task(void *argument)
{
    osDelay(1000);
    serverRxSem = osSemaphoreNew(1, 0, NULL);

    for (;;)
    {
        // 等待新数据
        osSemaphoreAcquire(serverRxSem, osWaitForever);

        // 尽可能多解析
        TCP_CMD_Parse();
        osDelay(5);
    }
}