#pragma once

#include "main.h"
#include "cmsis_os2.h"

typedef enum {
    Motor_UP   = UINT32_C(0x01), // 抬杆
    Motor_DOWN = UINT32_C(0x10), // 落杆
} MoEvent_t;

typedef enum {
    Motor_Status_UP   = UINT32_C(0x01), // 抬杆
    Motor_Status_DOWN = UINT32_C(0x02), // 落杆
} MoStatus_t;

typedef struct
{
    uint8_t addr;    // 回复来源设备地址（多机归属匹配用）
    MoStatus_t data; // 电机状态
} MoData_msg_t;

/* ================= 设备（栏杆机）配置 =================
 * 本卡实际控制几台由 SW1/SW2 拨码决定（引脚 PE7/PE8，上拉输入）：
 *   SW1=1, SW2=1 -> 1 台
 *   SW1=0, SW2=1 -> 2 台
 *   其它组合     -> 按 1 台处理（安全侧）
 * 这里"SW=1"指 HAL_GPIO_ReadPin 读到高电平。
 *
 * MO_DEV_MAX 是设备表容量，实际台数见运行时变量 Mo_DevCount。
 * 两台永远同向、同时控制，对外表现为一个"门组"，所以对外接口不带设备号。
 */
#define MO_DEV_MAX   2
#define MO_DEV1_ADDR 0x01
#define MO_DEV2_ADDR 0x02

/* 实际控制的设备台数（1 或 2），由 SW1/SW2 在上电初始化时确定 */
extern volatile uint8_t Mo_DevCount;

/* ================= 时序参数（实测可调） =================
 * Mo_BusSilenceMs   : 一帧收完之后的静默间隔，实测后调小可压缩两台的动作偏差
 * Mo_ReplyTimeoutMs : 单笔事务等待回复的上限，按实测回显延迟的 3~5 倍取值
 */
#define MO_BUS_SILENCE_MS_DEF   20U  /* ms */
#define MO_REPLY_TIMEOUT_MS_DEF 100U /* ms */
#define MO_RETRY_MAX            4U   /* 单个目标状态的修正次数上限（沿用原 fixnum>4） */
#define MO_TICK_MS              20U  /* 组状态机调度周期 ms */

extern uint16_t Mo_BusSilenceMs;
extern uint16_t Mo_ReplyTimeoutMs;

extern osEventFlagsId_t MotorCtrl_Event;

extern osSemaphoreId_t MotorData_Semaphore;

extern osMessageQueueId_t MotorData_Queue;

void Mo_EnsureInit(void);

uint32_t OS_MessageQueueClear(osMessageQueueId_t queue_id, void *buf, uint32_t buf_size);
uint8_t MOGetStatus(void);

void MotorCtrl_UP(void);
void MotorCtrl_DOWN(void);
