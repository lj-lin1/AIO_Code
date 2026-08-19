/*
 * @note Motor.c 栏杆控制部分
 * @author 适配：威捷栏杆控制器（透明）
 */

#include "Motor.h"
#include "RS485.h"
#include "cmsis_os2.h"
#include "tcp_client_cmd.h"

osEventFlagsId_t MotorCtrl_Event;

osSemaphoreId_t MotorData_Semaphore;

osMessageQueueId_t MotorData_Queue;

typedef enum
{
    MoStatus_init, // 初始化
    MoStatus_same, // 状态对齐
    MoStatus_diff, // 状态不对齐
} MoCtrl_t;

// fd 00 01 03 fd fa
static const uint8_t ctrl_up[6] = {0xfd, 0x00, 0x01, 0x03, 0xfd, 0xfa};
// fd 00 01 05 fd fa
static const uint8_t ctrl_down[6] = {0xfd, 0x00, 0x01, 0x05, 0xfd, 0xfa};

static MoCtrl_t GetStatus(uint32_t flags)
{
    // fd 00 01 00 fd fa
    uint8_t sendbuf[6] = {0xfd, 0x00, 0x01, 0X00, 0Xfd, 0Xfa}; // 读取状态指令
    RS485_Send(sendbuf, sizeof(sendbuf));

    MoData_msg_t msg = {0};

    if (osMessageQueueGet(MotorData_Queue, &msg, NULL, 1000) == osOK)
    {
        if (flags == Motor_UP && msg.data == Motor_Status_UP)
            return MoStatus_same;
        else if (flags == Motor_DOWN && msg.data == Motor_Status_DOWN)
            return MoStatus_same;
        else
            return MoStatus_diff;
    }

    return MoStatus_init;
}

/*
 * @brief 获取栏杆机状态
 * @return 状态(落杆:0x00, 抬杆:0x01, 未知:0xff)
 * @note 用于网络层协议调用
 */
uint8_t MOGetStatus(void)
{
    MoCtrl_t cache = GetStatus(Motor_UP);
    if (cache == MoStatus_same)
        return true;
    else if (cache == MoStatus_diff)
        return false;
    else
        return 0xff;
}

static MoCtrl_t SetStatus(uint32_t flags)
{
    uint8_t sendbuf[32] = {0};
    if (flags == Motor_UP)
        memcpy(sendbuf, ctrl_up, sizeof(ctrl_up));
    else if (flags == Motor_DOWN)
        memcpy(sendbuf, ctrl_down, sizeof(ctrl_down));

    RS485_Send(sendbuf, 6);
    return MoStatus_init;
}

static void Comm_Response(uint32_t flags)
{
    if (flags == Motor_UP)
        motor_Response(Motor_Status_UP);
    else if (flags == Motor_DOWN)
        motor_Response(Motor_Status_DOWN);
}

/**
 * @brief 清空消息队列（逐个读取直到为空）
 * @param queue_id 队列句柄
 * @param buf      临时缓存（大小 >= 队列消息大小）
 * @param buf_size buf大小（用于安全检查，可选）
 * @return 实际清空的消息个数
 */
uint32_t OS_MessageQueueClear(osMessageQueueId_t queue_id, void *buf, uint32_t buf_size)
{
    if (queue_id == NULL || buf == NULL)
        return 0;

    uint32_t count = 0;

    /* 获取消息大小（用于防御性检查） */
    uint32_t msg_size = osMessageQueueGetMsgSize(queue_id);
    if (buf_size < msg_size)
        return 0;

    /* 非阻塞读取直到队列为空 */
    while (osMessageQueueGet(queue_id, buf, NULL, 0) == osOK)
    {
        count++;
    }

    return count;
}

void MotorCtrl_UP(void)
{
    osEventFlagsSet(MotorCtrl_Event, Motor_UP);
}

void MotorCtrl_DOWN(void)
{
    osEventFlagsSet(MotorCtrl_Event, Motor_DOWN);
}

void MotorCtrl_Task(void *argument)
{
    MotorCtrl_Event = osEventFlagsNew(NULL);
    MoCtrl_t status = MoStatus_init;
    uint8_t fixnum = 0; // 修正次数
    for (;;)
    {
        uint32_t flags = osEventFlagsWait(
            MotorCtrl_Event,
            Motor_UP | Motor_DOWN,
            osFlagsWaitAny,
            osWaitForever);

        status = MoStatus_init;
        for (;;)
        {
            osDelay(50);

            if (fixnum > 4)
            {
                fixnum = 0;
                break;
            }

            if (status == MoStatus_init)
            {
                fixnum++;
                status = GetStatus(flags);
                continue;
            }

            if (status == MoStatus_diff)
            {
                status = SetStatus(flags);
                continue;
            }

            if (status == MoStatus_same)
            {
                fixnum = 0;
                Comm_Response(flags);
                break;
            }
        }
    }
}

static void motor_getstatus(uint8_t *data)
{
    MoData_msg_t msg = {0};
    if (*data == 0x09)
    {
        msg.data = Motor_Status_UP;
        osMessageQueuePut(MotorData_Queue, &msg, 0, osWaitForever);
    }
    else if (*data == 0x0C)
    {
        msg.data = Motor_Status_DOWN;
        osMessageQueuePut(MotorData_Queue, &msg, 0, osWaitForever);
    }
}

static void MotorData_Handle(void)
{
    while (RB_GetAvailable(&RS485_BUFFER) >= 4)
    {
        osDelay(1);
        uint8_t addr = 0;

        /* 查找帧头 0xFD */
        if (!RB_PeekByte(&RS485_BUFFER, 0, &addr))
            break;

        if (addr != 0xFD)
        {
            /* 丢弃一个字节继续找 */
            RB_SkipBytes(&RS485_BUFFER, 1);
            continue;
        }

        /* 读取空闲字段 */
        uint8_t re = 0;
        if (!RB_PeekByte(&RS485_BUFFER, 1, &re))
            break;

        if (re != 0x00)
        {
            /* 丢弃一个字节继续找 */
            RB_SkipBytes(&RS485_BUFFER, 1);
            continue;
        }

        uint8_t pktLen = 0;
        pktLen = 6; // 固定长度

        /* 取出完整帧*/
        uint8_t frame[64] = {0};
        RB_PeekBlock(&RS485_BUFFER, 0, frame, pktLen);

        switch (frame[3])
        {
        case 0x09: {
            motor_getstatus(&frame[3]);
        }
        break;
        case 0x0C: {
            motor_getstatus(&frame[3]);
        }
        break;
        default:
            break;
        }

        /* 消费该帧 */
        RB_SkipBytes(&RS485_BUFFER, pktLen);
    }
}

void MotorData_Task(void *argument)
{
    MotorData_Semaphore = osSemaphoreNew(1, 0, NULL);
    MotorData_Queue = osMessageQueueNew(10, sizeof(MoData_msg_t), NULL);

    for (;;)
    {
        osSemaphoreAcquire(MotorData_Semaphore, osWaitForever);
        // 处理数据
        MotorData_Handle();

        osDelay(5);
    }
}