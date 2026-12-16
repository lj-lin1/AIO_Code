#include "tcp_client_cmd.h"
#include "Motor.h"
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
#include "tcp_server_cmd.h"
#include "voice.h"
#include "w25qxx.h"

osSemaphoreId_t clientRxSem;

osEventFlagsId_t _0EH_evnet;
osEventFlagsId_t _0CH_evnet;

static volatile uint8_t c0_flag = 0;     // 用于检测服务端是否关闭
static volatile uint8_t c0_err_cont = 0; // 用于检测服务端是否关闭
#define C0_ERR_MAX 3

typedef void (*TcpCli_Cmd)(uint8_t *, uint16_t);

enum
{
    Start_task = 0x01,
    Close_task = 0x01 << 1,
};

static uint8_t SEQ = 0x00;
static uint8_t GetSeq(void)
{
    if (SEQ > 0x09)
        SEQ = 0x01;
    return SEQ++ * 16;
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

static void C_Cmd_Send(uint8_t *buf, uint16_t len)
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

    TCP_Client_Send((uint8_t *)send_data, len + sizeof(LEIS_CMD_t) + 2);
}

/**************  0CH：上报  *************/
osThreadId_t Cmd_0CH_TaskHandle;
const osThreadAttr_t Cmd_0CH_Task_attributes = {
    .name = "Cmd_0CH_TasksTask",
    .stack_size = 256 * 4,
    .priority = (osPriority_t)osPriorityRealtime,
};

void Open_OCH(void)
{
    osEventFlagsSet(_0CH_evnet, Start_task);
}
void Close_OCH(void)
{
    osEventFlagsSet(_0CH_evnet, Close_task);
}

void Cmd_0CH_Task(void *argument)
{
    static Cmd_0CH_t send_f = {0};

    _0CH_evnet = osEventFlagsNew(NULL);

    uint32_t flags = 0;
    for (;;)
    {
        osEventFlagsWait(_0CH_evnet, Start_task, osFlagsWaitAny, osWaitForever);
        c0_err_cont = 0;
        for (;;)
        {
            memset(&send_f, 0, sizeof(Cmd_0CH_t));
            send_f.cmd = 0x0C;
            send_f.uinxtime = htonl(RTC_GetUnixTime());
            memcpy(send_f.LaneHex, AIO_Parameter.LaneHex, sizeof(send_f.LaneHex));
            memcpy(send_f.CertificationInfo, AIO_Parameter.Certificationinfo, sizeof(send_f.CertificationInfo));
            send_f.RunningTime = htonl((HAL_GetTick() / 1000) & 0xFFFFFFFF);
            send_f.RunningStatus = 0x00; // 0x00 正常 0x01 异常
            send_f.ConnectStatus = 0x00; // 0x00 正常 0x01 异常
            send_f.DeviceNum = AIO_DEVICE_NUM;

            send_f.Dev[E4].devtype = AIO_Device.Dev[E4].DeviceType;
            send_f.Dev[E4].devindex = AIO_Device.Dev[E4].DeviceIndex;
            send_f.Dev[E4].devstatus = 0x00;
            send_f.Dev[E4].devnowstatus = 0x00;

            send_f.Dev[E6].devtype = AIO_Device.Dev[E6].DeviceType;
            send_f.Dev[E6].devindex = AIO_Device.Dev[E6].DeviceIndex;
            send_f.Dev[E6].devstatus = 0x00;
            send_f.Dev[E6].devnowstatus = 0x01; // 开启

            send_f.Dev[E7].devtype = AIO_Device.Dev[E7].DeviceType;
            send_f.Dev[E7].devindex = AIO_Device.Dev[E7].DeviceIndex;
            send_f.Dev[E7].devstatus = 0x00;
            send_f.Dev[E7].devnowstatus = PDin(14);

            send_f.Dev[E8].devtype = AIO_Device.Dev[E8].DeviceType;
            send_f.Dev[E8].devindex = AIO_Device.Dev[E8].DeviceIndex;
            send_f.Dev[E8].devstatus = 0x00;
            send_f.Dev[E8].devnowstatus = PDin(15);

            send_f.Dev[F4].devtype = AIO_Device.Dev[F4].DeviceType;
            send_f.Dev[F4].devindex = AIO_Device.Dev[F4].DeviceIndex;
            send_f.Dev[F4].devstatus = 0x00;
            send_f.Dev[F4].devnowstatus = 0x00;

            c0_flag = 0;
            C_Cmd_Send((uint8_t *)&send_f, sizeof(Cmd_0CH_t));

            flags = osEventFlagsWait(_0CH_evnet, Close_task, osFlagsWaitAny, 4500);

            if (flags == Close_task)
                break;

            if (flags == osFlagsErrorTimeout)
            {
                if (c0_flag == 0)
                {
                    if (++c0_err_cont >= C0_ERR_MAX)
                    {
                        c0_err_cont = 0;
                        TCP_Client_RequestReconfig();
                    }
                }
                else
                {
                    c0_err_cont = 0;
                }
                continue;
            }
            osDelay(100);
        }
        osDelay(200);
    }
}

/**************  0EH：设备验证  *************/
osThreadId_t Cmd_0EH_TaskHandle;
const osThreadAttr_t Cmd_0EH_Task_attributes = {
    .name = "Cmd_0EH_TasksTask",
    .stack_size = 256 * 4,
    .priority = (osPriority_t)osPriorityRealtime1,
};

void Open_OEH(void)
{
    osEventFlagsSet(_0EH_evnet, Start_task);
}
void Close_OEH(void)
{
    osEventFlagsSet(_0EH_evnet, Close_task);
}

void Cmd_0EH_Task(void *argument)
{
    static Cmd_0EH_t send_f = {0};

    _0EH_evnet = osEventFlagsNew(NULL);

    uint32_t flags = 0;
    for (;;)
    {
        osEventFlagsWait(_0EH_evnet, Start_task, osFlagsWaitAny, osWaitForever);
        for (;;)
        {
            memset(&send_f, 0, sizeof(Cmd_0EH_t));
            send_f.cmd = 0x0E;
            send_f.uinxtime = htonl(RTC_GetUnixTime());
            memcpy(send_f.LaneHex, AIO_Parameter.LaneHex, sizeof(send_f.LaneHex));
            memcpy(send_f.CertificationInfo, AIO_Parameter.Certificationinfo, sizeof(send_f.CertificationInfo));
            send_f.DeviceNum = AIO_DEVICE_NUM;

            send_f.Dev[E4][0] = AIO_Device.Dev[E4].DeviceType;
            send_f.Dev[E4][1] = AIO_Device.Dev[E4].DeviceIndex;

            send_f.Dev[E6][0] = AIO_Device.Dev[E6].DeviceType;
            send_f.Dev[E6][1] = AIO_Device.Dev[E6].DeviceIndex;

            send_f.Dev[E7][0] = AIO_Device.Dev[E7].DeviceType;
            send_f.Dev[E7][1] = AIO_Device.Dev[E7].DeviceIndex;

            send_f.Dev[E8][0] = AIO_Device.Dev[E8].DeviceType;
            send_f.Dev[E8][1] = AIO_Device.Dev[E8].DeviceIndex;

            send_f.Dev[F4][0] = AIO_Device.Dev[F4].DeviceType;
            send_f.Dev[F4][1] = AIO_Device.Dev[F4].DeviceIndex;

            C_Cmd_Send((uint8_t *)&send_f, sizeof(Cmd_0EH_t));

            flags = osEventFlagsWait(_0EH_evnet, Close_task, osFlagsWaitAny, 2500);

            if (flags == Close_task)
                break;

            if (flags == osFlagsErrorTimeout)
            {
                continue;
            }
            osDelay(100);
        }
        osDelay(500);
    }
}

/**************  接收数据解析  *************/
static void Cmd_00H_Test(uint8_t *inbuf, uint16_t len)
{
}

/* C0:上报回复 */
static void Cmd_C0H_Handle(uint8_t *inbuf, uint16_t len)
{
    c0_flag = 1;
}

/* E0:设备验证回复 */
static void Cmd_E0H_Handle(uint8_t *inbuf, uint16_t len)
{
    Cmd_E0H_t *data = (Cmd_E0H_t *)inbuf;

    if (memcmp(data->LaneHex, AIO_Parameter.LaneHex, sizeof(data->LaneHex)) == 0 && memcmp(data->CertificationInfo, AIO_Parameter.Certificationinfo, sizeof(data->CertificationInfo)) == 0)
    {
        if (data->ErrorCode == 0x00) // 成功
        {
            Open_OCH();
            Close_OEH();
        }
    }
}

/* 1A:设备初始化 */
static void Cmd_1AH_Handle(uint8_t *inbuf, uint16_t len)
{
    Cmd_1AH_t *data = (Cmd_1AH_t *)inbuf;

    static uint8_t temp_f[256] = {0};
    memset(&temp_f, 0, sizeof(temp_f));
    Cmd_A1H_t *send_f = (Cmd_A1H_t *)temp_f;

    send_f->cmd = 0xA1;
    send_f->uinxtime = RTC_GetUnixTime();
    memcpy(send_f->LaneHex, AIO_Parameter.LaneHex, sizeof(send_f->LaneHex));
    memcpy(send_f->CertificationInfo, AIO_Parameter.Certificationinfo, sizeof(send_f->CertificationInfo));
    send_f->DeviceNum = data->DeviceNum;

    uint16_t index = 0;
    for (uint8_t i = 0; i < data->DeviceNum; i++)
    {
        switch (data->Dev[index])
        {
        case E4: { // 栏杆机
            MotorCtrl_UP();
            send_f->Dev[i].devtype = AIO_Device.Dev[E4].DeviceType;
            send_f->Dev[i].devindex = AIO_Device.Dev[E4].DeviceIndex;
            send_f->Dev[i].devstatus = 0x00; // 0x00:成功,其他:失败
            index += 5;
        }
        break;
        case E6: { // 信息显示屏
            RenderString(0, 0, (uint8_t *)"显示屏初始化成功", strlen("显示屏初始化成功"), green, font_20, font_ht, true);
            send_f->Dev[i].devtype = AIO_Device.Dev[E4].DeviceType;
            send_f->Dev[i].devindex = AIO_Device.Dev[E4].DeviceIndex;
            send_f->Dev[i].devstatus = 0x00; // 0x00:成功,其他:失败
            index += 5;
        }
        break;
        case E7: { // 通信信号灯
            LAMP = 1;
            send_f->Dev[i].devtype = AIO_Device.Dev[E4].DeviceType;
            send_f->Dev[i].devindex = AIO_Device.Dev[E4].DeviceIndex;
            send_f->Dev[i].devstatus = 0x00; // 0x00:成功,其他:失败
            index += 5;
        }
        break;
        case E8: { // 报警器
            HS = 0;
            send_f->Dev[i].devtype = AIO_Device.Dev[E4].DeviceType;
            send_f->Dev[i].devindex = AIO_Device.Dev[E4].DeviceIndex;
            send_f->Dev[i].devstatus = 0x00; // 0x00:成功,其他:失败
            index += 5;
        }
        break;
        case F4: { // 语音播报
            Voice_Send((uint8_t *)"语音播报初始化成功", strlen("语音播报初始化成功"));
            send_f->Dev[i].devtype = AIO_Device.Dev[E4].DeviceType;
            send_f->Dev[i].devindex = AIO_Device.Dev[E4].DeviceIndex;
            send_f->Dev[i].devstatus = 0x00; // 0x00:成功,其他:失败
            index += 5;
        }
        break;

        default:
            break;
        }
    }
    C_Cmd_Send((uint8_t *)send_f, sizeof(Cmd_A1H_t) + send_f->DeviceNum * 10);
}

/* 1B:设备控制请求 */

// 控制成功上报(由栏杆机控制任务调用)
void motor_Response(MoStatus_t status)
{
    static uint8_t temp_f[256] = {0};
    memset(&temp_f, 0, sizeof(temp_f));
    Cmd_B1H_t *send_f = (Cmd_B1H_t *)temp_f;
    send_f->cmd = 0xB1;
    send_f->uinxtime = __builtin_bswap64(RTC_GetUnixTimeMs());
    memcpy(send_f->LaneHex, AIO_Parameter.LaneHex, sizeof(send_f->LaneHex));
    memcpy(send_f->CertificationInfo, AIO_Parameter.Certificationinfo, sizeof(send_f->CertificationInfo));
    send_f->DeviceNum = 1;

    _E4_02H_t *data = (_E4_02H_t *)&send_f->Ctrl[0];
    data->len = sizeof(_E4_02H_t) - sizeof(data->len);
    data->devtype = AIO_Device.Dev[E4].DeviceType;
    data->devindex = AIO_Device.Dev[E4].DeviceIndex;
    data->devfunc = 0x02;

    if (status == Motor_Status_UP)
    {
        data->barstatus = 0x01; // 0x01:抬杆到位
    }
    else if (status == Motor_Status_DOWN)
    {
        data->barstatus = 0x00; // 0x00:落杆到位
    }

    C_Cmd_Send((uint8_t *)send_f, sizeof(Cmd_B1H_t) + sizeof(_E4_02H_t));
}

// 栏杆机控制
static void _E4H_01H_Handle(uint8_t *inbuf, uint16_t len)
{
    _E4_01H_t *data = (_E4_01H_t *)inbuf;

    MoData_msg_t msg = {0};
    OS_MessageQueueClear(MotorData_Queue, &msg, sizeof(MoData_msg_t));

    if (data->warmstatus == 0x01)
    {
        MotorCtrl_UP();
    }
    else if (data->warmstatus == 0x00)
    {
        MotorCtrl_DOWN();
    }
}

// 栏杆机状态上报回复处理
static void _E4H_20H_Handle(uint8_t *inbuf, uint16_t len)
{
}
// 显示屏控制
static void _E6H_01H_Handle(uint8_t *inbuf, uint16_t len)
{
    _E6_01H_t *data = (_E6_01H_t *)inbuf;

    DispColor_t color = white;
    if (data->fontcolor == 0x00)
        color = white;
    else
        color = (DispColor_t)data->fontcolor;

    if (color == red)
        color = green;
    else if (color == green) // 部标协议中红色和绿色是反的
        color = red;

    FontSize_t font_s = (FontSize_t)data->fontsize;

    if (data->fontsize == 0x00 && data->fontline == 0x00)
        font_s = AutoFontSelect(data->text, ntohs(data->len) - sizeof(_E6_01H_t) + sizeof(data->len));
    else
        font_s = (FontSize_t)data->fontsize - 1;

    fontSize = font_s;
    fontColor = color;

    uint32_t row_offset = 0;
    switch (font_s)
    {
    case font_14:
        row_offset = font14;
        break;
    case font_16:
        row_offset = font16;
        break;
    case font_20:
        row_offset = font20;
        break;
    case font_24:
        row_offset = font24;
        break;
    case font_32:
        row_offset = font32;
        break;
    default:
        row_offset = font14;
        break;
    }

    if (data->fontline == 0x00) // 全屏显示
    {
        RenderString(0, 0, data->text, ntohs(data->len) - sizeof(_E6_01H_t) + sizeof(data->len), color, font_s, font_ht, true);
    }
    else // 局部显示
    {
        RenderString(0, row_offset * (data->fontline - 1), data->text, ntohs(data->len) - sizeof(_E6_01H_t) + sizeof(data->len), color, font_s, font_ht, false);
    }
}
// 显示屏清屏
static void _E6H_02H_Handle(uint8_t *inbuf, uint16_t len)
{
    _E6_02H_t *data = (_E6_02H_t *)inbuf;

    if (data->clartype == 0x00)
        Disp_Fill(black, 0);
    else if (data->clartype == 0x01)
        Disp_Fill(red, 0);
    else if (data->clartype == 0x02)
        Disp_Fill(green, 0);
    else if (data->clartype == 0x03)
        Disp_Fill(yellow, 0);
    else if (data->clartype == 0x04)
        Disp_Fill(blue, 0);
    else if (data->clartype == 0x05)
        Disp_Fill(purple, 0);
    else if (data->clartype == 0x06)
        Disp_Fill(cyan, 0);
    else if (data->clartype == 0x07)
        Disp_Fill(white, 0);
    else
        Disp_Fill(black, 0);
}
// 通行信号灯控制
static void _E7H_01H_Handle(uint8_t *inbuf, uint16_t len)
{
    _E7_01H_t *data = (_E7_01H_t *)inbuf;

    if (data->color == 0x01) // 绿
    {
        LAMP = 1;
    }
    else if (data->color == 0x02) // 红
    {
        LAMP = 0;
    }
}
// 报警器控制
static void _E8H_01H_Handle(uint8_t *inbuf, uint16_t len)
{
    _E8_01H_t *data = (_E8_01H_t *)inbuf;

    if (data->status == 0x01) // 开启
    {
        HS = 1;
    }
    else if (data->status == 0x00) // 关闭
    {
        HS = 0;
    }
}
// 语音播报控制
static void _F4H_01H_Handle(uint8_t *inbuf, uint16_t len)
{
    _F4_01H_t *data = (_F4_01H_t *)inbuf;

    Voice_Send(data->text, ntohs(data->textlen));
}

static void Cmd_1BH_Handle(uint8_t *inbuf, uint16_t len)
{
    Cmd_1BH_t *data = (Cmd_1BH_t *)inbuf;

    static uint8_t temp_f[256] = {0};
    memset(&temp_f, 0, sizeof(temp_f));
    Cmd_B1H_t *send_f = (Cmd_B1H_t *)temp_f;

    send_f->cmd = 0xB1;
    send_f->uinxtime = __builtin_bswap64(RTC_GetUnixTimeMs());
    memcpy(send_f->LaneHex, AIO_Parameter.LaneHex, sizeof(send_f->LaneHex));
    memcpy(send_f->CertificationInfo, AIO_Parameter.Certificationinfo, sizeof(send_f->CertificationInfo));
    send_f->DeviceNum = data->DeviceNum;

    uint16_t index = 0;
    uint16_t index_f = 0;
    for (uint8_t i = 0; i < data->DeviceNum; i++)
    {
        switch (data->Ctrl[index + 2])
        {
        case 0xE4: { // 栏杆机
            if (data->Ctrl[index + 4] == 0x01)
            {
                _E4_10H_t *temp_f = (_E4_10H_t *)&send_f->Ctrl[index_f];
                temp_f->len = sizeof(_E4_10H_t);
                temp_f->devtype = AIO_Device.Dev[E4].DeviceType;
                temp_f->devindex = AIO_Device.Dev[E4].DeviceIndex;
                temp_f->devfunc = 0x01;
                temp_f->uinxtime1 = __builtin_bswap64(RTC_GetUnixTimeMs());

                if (data->Ctrl[index + 3] == AIO_Device.Dev[E4].DeviceIndex) // 校验设备序号
                {
                    temp_f->ctlstatus = 0x00; // 0x00:成功,01:失败
                    _E4H_01H_Handle(&data->Ctrl[index], sizeof(_E4_01H_t));
                }
                else
                    temp_f->ctlstatus = 0x01; // 0x00:成功,01:失败

                index += sizeof(_E4_01H_t);

                temp_f->uinxtime2 = __builtin_bswap64(RTC_GetUnixTimeMs());
                index_f += sizeof(_E4_10H_t);
            }
            else if (data->Ctrl[index + 4] == 0x02)
            {
                _E4H_20H_Handle(&data->Ctrl[index], sizeof(_E4_20H_t));
                index += sizeof(_E4_20H_t);
            }
        }
        break;
        case 0XE6: { // 信息显示屏
            if (data->Ctrl[index + 4] == 0x01)
            {
                _E6_10H_t *temp_f = (_E6_10H_t *)&send_f->Ctrl[index_f];
                temp_f->len = sizeof(_E6_10H_t);
                temp_f->devtype = AIO_Device.Dev[E6].DeviceType;
                temp_f->devindex = AIO_Device.Dev[E6].DeviceIndex;
                temp_f->devfunc = 0x01;

                static _E6_01H_t temp;
                memset(&temp, 0, sizeof(_E6_01H_t));
                if (data->Ctrl[index + 3] == AIO_Device.Dev[E6].DeviceIndex) // 校验设备序号
                {
                    temp_f->ctlstatus = 0x00; // 0x00:成功,其他:失败

                    memcpy(&temp, &data->Ctrl[index], sizeof(_E6_01H_t));
                    _E6H_01H_Handle(&data->Ctrl[index], sizeof(_E6_01H_t) + ntohs(temp.len));
                }
                else
                    temp_f->ctlstatus = 0x01;

                index += sizeof(temp.len) + ntohs(temp.len);
                index_f += sizeof(_E6_10H_t);
            }
            else if (data->Ctrl[index + 4] == 0x02)
            {
                _E6_20H_t *temp_f = (_E6_20H_t *)&send_f->Ctrl[index_f];
                temp_f->len = sizeof(_E6_20H_t);
                temp_f->devtype = AIO_Device.Dev[E6].DeviceType;
                temp_f->devindex = AIO_Device.Dev[E6].DeviceIndex;
                temp_f->devfunc = 0x02;

                if (data->Ctrl[index + 3] == AIO_Device.Dev[E6].DeviceIndex) // 校验设备序号
                {
                    temp_f->ctlstatus = 0x00; // 0x00:成功,其他:失败
                    _E6H_02H_Handle(&data->Ctrl[index], sizeof(_E6_02H_t));
                }
                else
                    temp_f->ctlstatus = 0x01; // 0x00:成功,其他:失败

                index += sizeof(_E6_02H_t);
                index_f += sizeof(_E6_20H_t);
            }
        }
        break;
        case 0XE7: { // 通行信号灯
            if (data->Ctrl[index + 4] == 0x01)
            {
                _E7_10H_t *temp_f = (_E7_10H_t *)&send_f->Ctrl[index_f];
                temp_f->len = sizeof(_E7_10H_t);
                temp_f->devtype = AIO_Device.Dev[E7].DeviceType;
                temp_f->devindex = AIO_Device.Dev[E7].DeviceIndex;
                temp_f->devfunc = 0x01;

                if (data->Ctrl[index + 3] == AIO_Device.Dev[E7].DeviceIndex) // 校验设备序号
                {
                    temp_f->ctlstatus = 0x00; // 0x00:成功,01:失败
                    _E7H_01H_Handle(&data->Ctrl[index], sizeof(_E7_01H_t));
                }
                else
                    temp_f->ctlstatus = 0x01; // 0x00:成功,01:失败

                index += sizeof(_E7_01H_t);
                index_f += sizeof(_E7_10H_t);
            }
        }
        break;
        case 0XE8: { // 报警器
            if (data->Ctrl[index + 4] == 0x01)
            {
                _E8_10H_t *temp_f = (_E8_10H_t *)&send_f->Ctrl[index_f];
                temp_f->len = sizeof(_E8_10H_t);
                temp_f->devtype = AIO_Device.Dev[E8].DeviceType;
                temp_f->devindex = AIO_Device.Dev[E8].DeviceIndex;
                temp_f->devfunc = 0x01;

                if (data->Ctrl[index + 3] == AIO_Device.Dev[E8].DeviceIndex) // 校验设备序号
                {
                    temp_f->ctlstatus = 0x00; // 0x00:成功,01:失败
                    _E8H_01H_Handle(&data->Ctrl[index], sizeof(_E8_01H_t));
                }
                else
                    temp_f->ctlstatus = 0x01; // 0x00:成功,01:失败

                index += sizeof(_E8_01H_t);
                index_f += sizeof(_E8_10H_t);
            }
        }
        break;
        case 0XF4: { // 语音播报
            if (data->Ctrl[index + 4] == 0x01)
            {
                _F4_10H_t *temp_f = (_F4_10H_t *)&send_f->Ctrl[index_f];
                temp_f->len = sizeof(_F4_10H_t);
                temp_f->devtype = AIO_Device.Dev[F4].DeviceType;
                temp_f->devindex = AIO_Device.Dev[F4].DeviceIndex;
                temp_f->devfunc = 0x01;

                static _F4_01H_t temp;
                memset(&temp, 0, sizeof(_F4_01H_t));
                if (data->Ctrl[index + 3] == AIO_Device.Dev[F4].DeviceIndex) // 校验设备序号
                {
                    temp_f->ctlstatus = 0x00; // 0x00:成功,01:失败

                    memcpy(&temp, &data->Ctrl[index], sizeof(_F4_01H_t));
                    _F4H_01H_Handle(&data->Ctrl[index], sizeof(_F4_01H_t) + ntohs(temp.len));
                }
                else
                    temp_f->ctlstatus = 0x01; // 0x00:成功,01:失败

                index += sizeof(temp.len) + ntohs(temp.len);
                index_f += sizeof(_F4_10H_t);
            }
        }
        break;
        default:
            break;
        }
    }

    C_Cmd_Send((uint8_t *)send_f, sizeof(Cmd_B1H_t) + index_f);
}

/*==============================================================================*/
static uint8_t getCmdNo(uint8_t cmd)
{
    if (cmd == 0xC0)
        return 1;
    else if (cmd == 0xE0)
        return 2;
    else if (cmd == 0x1A)
        return 3;
    else if (cmd == 0x1B)
        return 4;
    else
        return 0;
}

static TcpCli_Cmd cmd_functions[] = {
    Cmd_00H_Test,
    Cmd_C0H_Handle,
    Cmd_E0H_Handle,
    Cmd_1AH_Handle,
    Cmd_1BH_Handle,
};

static void TCP_CMD_Parse(void)
{
    while (RB_GetAvailable(&clientRecvBuf) >= 10)
    {
        LEIS_CMD_t temp_f = {0};
        RB_PeekBlock(&clientRecvBuf, 0, (uint8_t *)&temp_f, sizeof(LEIS_CMD_t));

        if (temp_f.STX[0] != 0xFF || temp_f.STX[1] != 0xFF)
        {
            RB_SkipBytes(&clientRecvBuf, 1);
            continue;
        }

        SetSeq(temp_f.SEQ);

        uint16_t d_len = ntohl(temp_f.LEN);
        uint16_t f_len = sizeof(LEIS_CMD_t) + d_len + 2;

        static uint8_t rebuf[512] = {0};
        memset(rebuf, 0, sizeof(rebuf));

        if (RB_GetAvailable(&clientRecvBuf) < f_len)
            continue;

        RB_PeekBlock(&clientRecvBuf, 0, rebuf, f_len);

        LEIS_CMD_t *data = (LEIS_CMD_t *)rebuf;

        uint16_t crc = Calc_Crc16(0XFFFF, &data->VER, f_len - 4);
        uint16_t f_crc = data->DATA_CRC[d_len] << 8 | data->DATA_CRC[d_len + 1];
        if (crc != f_crc)
        {
            RB_SkipBytes(&clientRecvBuf, 1);
            continue;
        }

        uint8_t cmd_no = getCmdNo(data->DATA_CRC[0]);
        if (cmd_no == 0)
        {
            RB_SkipBytes(&clientRecvBuf, 1);
            continue;
        }
        cmd_functions[cmd_no](&data->DATA_CRC[0], d_len);

        RB_SkipBytes(&clientRecvBuf, f_len);
    }
}

void ClientParse_Task(void *argument)
{
    clientRxSem = osSemaphoreNew(1, 0, NULL);

    Cmd_0CH_TaskHandle = osThreadNew(Cmd_0CH_Task, NULL, &Cmd_0CH_Task_attributes);
    Cmd_0EH_TaskHandle = osThreadNew(Cmd_0EH_Task, NULL, &Cmd_0EH_Task_attributes);

    for (;;)
    {
        // 等待新数据
        osSemaphoreAcquire(clientRxSem, osWaitForever);

        // 尽可能多解析
        TCP_CMD_Parse();

        osDelay(5);
    }
}