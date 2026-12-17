/*
 * @note Motor.c 栏杆控制部分
 * @author 适配：斯奥克栏杆控制器（窄）
 *
 * 一条 RS485 总线 + 1~2 台同型号控制器（地址 0x01 / 0x02）同步控制。
 * 本卡实际控制几台由 SW1/SW2 拨码在上电时确定，见 Mo_DipUpdate()。
 *
 * 设计要点：
 *   1) 所控设备永远同向、同时控制，对外是一个"门组"，因此对外接口（MotorCtrl_UP/DOWN、
 *      MOGetStatus、motor_Response、三个 RTOS 句柄）全部保持不变，cmd.c 无需改动。
 *   2) 总线是半双工共享资源：同一时刻只允许一笔事务在飞（Mo_BusMutex + 总线令牌），
 *      否则会出现两个驱动器同时驱动 A/B 线的总线争用，收发器可能发热、数据必错。
 *   3) 0x06 控制帧从站会回一帧"回显"（告知已收到，不代表执行完）。该回显内容不用，
 *      但它物理占用总线，必须等它走完才能发下一帧 —— 这就是总线令牌存在的理由。
 *   4) 同步性靠"两台写指令在同一轮调度内先后单播发出"来保证，两台收到指令的
 *      时间差 ≈ 一帧(8.3ms) + 回显(8.3ms) + 静默，即 21~25ms，远小于栏杆机
 *      秒级的机械动作时间，机械上表现为同时动作。
 */

#include "Motor.h"
#include "RS485.h"
#include "cmd.h"
#include "cmsis_os2.h"

/* ================= RTOS 对象（对外符号保持不变） ================= */

osEventFlagsId_t MotorCtrl_Event;

osSemaphoreId_t MotorData_Semaphore;

osMessageQueueId_t MotorData_Queue;

/* 总线互斥：保证同一时刻总线上只有一笔事务 */
static osMutexId_t Mo_BusMutex;

/* ================= 实测可调参数 ================= */

uint16_t Mo_BusSilenceMs = MO_BUS_SILENCE_MS_DEF;
uint16_t Mo_ReplyTimeoutMs = MO_REPLY_TIMEOUT_MS_DEF;

/* ================= Modbus 定义 ================= */

#define MO_FUNC_READ  0x03U /* 读保持寄存器 */
#define MO_FUNC_WRITE 0x06U /* 写单个寄存器 */

#define MO_REG_UP     0x0890U /* 抬杆控制寄存器 */
#define MO_REG_DOWN   0x0891U /* 落杆控制寄存器 */
#define MO_REG_STATUS 0x0A07U /* 状态寄存器：数据 0x06=抬杆到位, 0x08=落杆到位 */

#define MO_REQ_LEN    8U /* 0x03 / 0x06 请求帧长度 */
#define MO_RD_RSP_LEN 7U /* 0x03 应答 [ID][03][AH][AL][DATA][CL][CH] */
#define MO_WR_RSP_LEN 8U /* 0x06 回显，与请求逐字节相同 */

/* ================= 设备上下文 ================= */

typedef struct
{
    uint8_t    addr;   /* 从站地址 */
    MoStatus_t last;   /* 最近一次读回的状态（0 = 未知） */
    uint8_t    online; /* 最近一笔事务是否成功 */
} MoDevCtx_t;

static MoDevCtx_t Mo_Dev[MO_DEV_MAX];

/* 从站地址表：改设备数量/地址只动这里 */
static const uint8_t Mo_DevAddrTable[MO_DEV_MAX] = {MO_DEV1_ADDR, MO_DEV2_ADDR};

/* ================= SW1/SW2 拨码：决定本卡控制几台 =================
 * 引脚 PE7/PE8，上拉输入。按实测约定："SW=1" = HAL_GPIO_ReadPin 读到高电平。
 *   SW1=1, SW2=1 -> 1 台
 *   SW1=0, SW2=1 -> 2 台
 *   其它组合     -> 按 1 台处理（安全侧：避免去轮询一台不存在的设备，
 *                   否则 MOGetStatus 会一直返回 0xff）
 * 上电初始化时读一次；拨码是静态配置，运行中不重复采样。
 */
volatile uint8_t Mo_DipSw1 = 0U;   /* 最近一次读到的 SW1 电平（调试器可观察） */
volatile uint8_t Mo_DipSw2 = 0U;   /* 最近一次读到的 SW2 电平 */
volatile uint8_t Mo_DevCount = 1U; /* 实际控制的设备台数：1 或 2 */

static void Mo_DipUpdate(void)
{
    Mo_DipSw1 = (HAL_GPIO_ReadPin(SW1_GPIO_Port, SW1_Pin) == GPIO_PIN_SET) ? 1U : 0U;
    Mo_DipSw2 = (HAL_GPIO_ReadPin(SW2_GPIO_Port, SW2_Pin) == GPIO_PIN_SET) ? 1U : 0U;

    /* 只有完全匹配才生效，其余一律按"单设备"处理 */
    if ((Mo_DipSw1 == 0U) && (Mo_DipSw2 == 1U))
        Mo_DevCount = 2U;
    else
        Mo_DevCount = 1U;

    /* 防御：台数不得超过设备表容量（防止调试器改写或以后加设备时漏改） */
    if (Mo_DevCount > MO_DEV_MAX)
        Mo_DevCount = MO_DEV_MAX;
}

/* ================= 事务（同一时刻只有一笔在飞） ================= */

typedef struct
{
    uint8_t addr;      /* 期望的回复来源地址 */
    uint8_t func;      /* 期望的功能码 */
    uint8_t expectLen; /* 期望的回复帧长 */
    uint8_t discard;   /* 1=回复内容丢弃（0x06 回显），0=投递到邮箱 */
    uint8_t active;    /* 事务是否在飞 */
} MoPending_t;

static MoPending_t Mo_Pending;

/* 总线可再次使用的时刻（tick）。
 * 策略是"悲观置位 + 乐观修正"：
 *   - 发完一帧后先置为 now + Mo_ReplyTimeoutMs，在回显到达之前挡住总线；
 *   - 解析器一旦收完一帧（说明线上已安静），立刻缩短为 now + Mo_BusSilenceMs。 */
static volatile uint32_t Mo_BusFreeAt;

/* ================= 初始化 ================= */

/**
 * @brief 幂等创建本模块的 RTOS 对象（可在任意任务上下文、任意顺序调用）
 * @note  之所以不用 freertos.c 里的初始化顺序，是为了让 freertos.c 保持零改动，
 *        同时避免 cmd.c 在任务跑起来之前就 osEventFlagsSet 到 NULL 句柄。
 */
void Mo_EnsureInit(void)
{
    static uint8_t inited = 0U;
    uint8_t i;

    if (inited)
        return;

    taskENTER_CRITICAL();

    if (!inited)
    {
        if (MotorCtrl_Event == NULL)
            MotorCtrl_Event = osEventFlagsNew(NULL);

        if (MotorData_Semaphore == NULL)
            MotorData_Semaphore = osSemaphoreNew(1U, 0U, NULL);

        if (MotorData_Queue == NULL)
            MotorData_Queue = osMessageQueueNew(10U, sizeof(MoData_msg_t), NULL);

        if (Mo_BusMutex == NULL)
            Mo_BusMutex = osMutexNew(NULL);

        /* 上电读一次 SW1/SW2，确定本卡控制 1 台还是 2 台 */
        Mo_DipUpdate();

        for (i = 0U; i < MO_DEV_MAX; i++)
        {
            Mo_Dev[i].addr = Mo_DevAddrTable[i];
            Mo_Dev[i].last = (MoStatus_t)0;
            Mo_Dev[i].online = 0U;
        }

        Mo_Pending.active = 0U;
        Mo_BusFreeAt = 0U;

        inited = 1U;
    }

    taskEXIT_CRITICAL();
}

/* ================= CRC 与帧构造 ================= */

uint16_t Modbus_CRC16(const uint8_t *data, uint16_t len)
{
    uint16_t crc = 0xFFFF;

    for (uint16_t i = 0; i < len; i++)
    {
        crc ^= data[i]; // 与当前字节异或

        for (uint8_t j = 0; j < 8; j++)
        {
            if (crc & 0x0001)
                crc = (crc >> 1) ^ 0xA001; // 多项式 0xA001
            else
                crc >>= 1;
        }
    }

    return crc; // 注意：返回值（高字节在前的表示）
}

/**
 * @brief 构造 0x03 读寄存器请求帧
 * @note  例：addr=0x01, reg=0x0A07, num=1 -> 01 03 0A 07 00 01 36 13
 * @return 帧长
 */
static uint16_t Mo_BuildRead(uint8_t addr, uint16_t reg, uint16_t num, uint8_t *out)
{
    uint16_t crc;

    out[0] = addr;
    out[1] = MO_FUNC_READ;
    out[2] = (uint8_t)(reg >> 8);
    out[3] = (uint8_t)(reg & 0xFFU);
    out[4] = (uint8_t)(num >> 8);
    out[5] = (uint8_t)(num & 0xFFU);

    crc = Modbus_CRC16(out, 6U);
    out[6] = (uint8_t)(crc & 0xFFU); /* 校验低位在前 */
    out[7] = (uint8_t)(crc >> 8);

    return MO_REQ_LEN;
}

/**
 * @brief 构造 0x06 写单个寄存器请求帧
 * @note  例：addr=0x01, reg=0x0890, val=1 -> 01 06 08 90 00 01 4A 47
 * @return 帧长
 */
static uint16_t Mo_BuildWrite(uint8_t addr, uint16_t reg, uint16_t val, uint8_t *out)
{
    uint16_t crc;

    out[0] = addr;
    out[1] = MO_FUNC_WRITE;
    out[2] = (uint8_t)(reg >> 8);
    out[3] = (uint8_t)(reg & 0xFFU);
    out[4] = (uint8_t)(val >> 8);
    out[5] = (uint8_t)(val & 0xFFU);

    crc = Modbus_CRC16(out, 6U);
    out[6] = (uint8_t)(crc & 0xFFU);
    out[7] = (uint8_t)(crc >> 8);

    return MO_REQ_LEN;
}

/* ================= 事务层 ================= */

/**
 * @brief 一笔 Modbus 事务：发一帧，按"地址 + 功能码"匹配回复（或超时）
 * @param addr      目标从站地址
 * @param func      功能码
 * @param req       请求帧
 * @param reqLen    请求帧长度
 * @param expectLen 期望的回复帧长（供解析器切帧）
 * @param discard   1=回复内容丢弃（0x06 回显），0=投递到 MotorData_Queue
 * @param out       读回的数据（discard=0 且成功时有效）
 * @return 0 成功，-1 失败
 */
static int Mo_Transact(uint8_t addr, uint8_t func,
                       const uint8_t *req, uint16_t reqLen,
                       uint8_t expectLen, uint8_t discard,
                       MoStatus_t *out)
{
    MoData_msg_t msg = {0};
    int ret = -1;

    Mo_EnsureInit();

    if (Mo_BusMutex == NULL)
        return -1;

    /* 同一时刻总线上只允许一笔事务 */
    if (osMutexAcquire(Mo_BusMutex, osWaitForever) != osOK)
        return -1;

    /* ① 等总线令牌：上一帧的回显/应答彻底走完 + 静默之后，才允许发下一帧。
          这里用轮询而不是 osDelayUntil，因为解析器收到回复后会把 Mo_BusFreeAt 提前。 */
    while ((int32_t)(Mo_BusFreeAt - osKernelGetTickCount()) > 0)
        osDelay(1U);

    /* ② 清掉上一笔的残留回复 */
    OS_MessageQueueClear(MotorData_Queue, &msg, sizeof(msg));

    /* ③ 登记事务，解析器据此做归属匹配 */
    Mo_Pending.addr = addr;
    Mo_Pending.func = func;
    Mo_Pending.expectLen = expectLen;
    Mo_Pending.discard = discard;
    Mo_Pending.active = 1U;

    /* ④ 发帧（RS485_Send 内部等到 TC、DE 放线之后才返回） */
    RS485_Send((uint8_t *)req, reqLen);

    /* ⑤ 悲观置位：回显没到之前先挡住总线，避免"抢发"造成总线争用。
          解析器收到帧后会把它缩短为 now + Mo_BusSilenceMs。 */
    Mo_BusFreeAt = osKernelGetTickCount() + pdMS_TO_TICKS(Mo_ReplyTimeoutMs);

    if (discard == 0U)
    {
        /* 读事务：必须拿到回复 */
        if (osMessageQueueGet(MotorData_Queue, &msg, NULL,
                              pdMS_TO_TICKS(Mo_ReplyTimeoutMs)) == osOK)
        {
            if (out != NULL)
                *out = msg.data;
            ret = 0;
        }
    }
    else
    {
        /* 写事务：回显内容不用，总线纪律交给 ⑤ + 解析器的乐观修正 */
        ret = 0;
    }

    Mo_Pending.active = 0U;

    osMutexRelease(Mo_BusMutex);

    return ret;
}

/* ================= 设备级读写（带归属） ================= */

/* 回复数据字节 -> 状态；0x00 表示未知 */
static MoStatus_t Mo_StatusFromData(uint8_t data)
{
    if (data == 0x06U)
        return Motor_Status_UP;

    if (data == 0x08U)
        return Motor_Status_DOWN;

    return (MoStatus_t)0;
}

static uint8_t Mo_IsKnownAddr(uint8_t addr)
{
    uint8_t i;

    /* 按"表容量"遍历而不是 Mo_DevCount：两种地址的回复都能被按帧长正确切分消费，
       不至于因为"当前只控 1 台"就把 0x02 的帧按字节重同步而错帧。 */
    for (i = 0U; i < MO_DEV_MAX; i++)
    {
        if (Mo_Dev[i].addr == addr)
            return 1U;
    }

    return 0U;
}

/**
 * @brief 读一台设备的状态（刷新 Mo_Dev[idx].last / online）
 * @return 0 成功，-1 通信失败
 */
static int Mo_ReadStatus(uint8_t idx)
{
    uint8_t req[MO_REQ_LEN];
    MoStatus_t st = (MoStatus_t)0;

    Mo_BuildRead(Mo_Dev[idx].addr, MO_REG_STATUS, 1U, req);

    if (Mo_Transact(Mo_Dev[idx].addr, MO_FUNC_READ,
                    req, MO_REQ_LEN, MO_RD_RSP_LEN, 0U, &st) == 0)
    {
        Mo_Dev[idx].last = st;
        Mo_Dev[idx].online = 1U;
        return 0;
    }

    Mo_Dev[idx].online = 0U;
    return -1;
}

/**
 * @brief 给一台设备下发控制指令（抬/落）
 * @note  0x06 的回显帧只表示"收到了"，不代表执行完，所以内容丢弃；
 *        但它必须被解析器消费掉并用来释放总线令牌，否则会积压、顶偏后面的解析。
 */
static void Mo_WriteStatus(uint8_t idx, uint32_t flags)
{
    uint8_t req[MO_REQ_LEN];
    uint16_t reg = (flags == Motor_UP) ? MO_REG_UP : MO_REG_DOWN;

    Mo_BuildWrite(Mo_Dev[idx].addr, reg, 0x0001U, req);

    (void)Mo_Transact(Mo_Dev[idx].addr, MO_FUNC_WRITE,
                      req, MO_REQ_LEN, MO_WR_RSP_LEN, 1U, NULL);
}

/* 本卡所控设备是否都到位 */
static uint8_t Mo_AllAtTarget(uint32_t flags)
{
    MoStatus_t want = (flags == Motor_UP) ? Motor_Status_UP : Motor_Status_DOWN;
    uint8_t i;

    for (i = 0U; i < Mo_DevCount; i++)
    {
        if (Mo_Dev[i].last != want)
            return 0U;
    }

    return 1U;
}

static void Comm_Response(uint32_t flags)
{
    if (flags == Motor_UP)
        motor_Response(Motor_Status_UP);
    else if (flags == Motor_DOWN)
        motor_Response(Motor_Status_DOWN);
}

/* ================= 对外接口（签名保持不变） ================= */

/**
 * @brief 清空消息队列（逐个读取直到为空）
 * @param queue_id 队列句柄
 * @param buf      临时缓存（可选；不够大时自动使用内置 scratch）
 * @param buf_size buf大小（用于安全检查，可选）
 * @return 实际清空的消息个数
 * @note  历史调用点（cmd.c）有的传 sizeof(MoStatus_t)，小于队列消息大小。
 *        这里退化为内置 scratch，保证那些调用不会被"静默跳过"。
 */
uint32_t OS_MessageQueueClear(osMessageQueueId_t queue_id, void *buf, uint32_t buf_size)
{
    uint8_t scratch[32];
    uint32_t count = 0;
    uint32_t msg_size;
    void *p;

    if (queue_id == NULL)
        return 0;

    msg_size = osMessageQueueGetMsgSize(queue_id);
    if ((msg_size == 0U) || (msg_size > sizeof(scratch)))
        return 0;

    p = (void *)scratch;
    if ((buf != NULL) && (buf_size >= msg_size))
        p = buf;

    /* 非阻塞读取直到队列为空 */
    while (osMessageQueueGet(queue_id, p, NULL, 0U) == osOK)
    {
        count++;
    }

    return count;
}

/*
 * @brief 获取栏杆机（门组）状态
 * @return 状态(所控设备都落杆:0x00, 都抬杆:0x01, 不一致或通信失败:0xff)
 * @note 用于网络层协议调用，签名与语义口径保持不变
 */
uint8_t MOGetStatus(void)
{
    uint8_t all_up = 1U;
    uint8_t all_down = 1U;
    uint8_t i;

    Mo_EnsureInit();

    for (i = 0U; i < Mo_DevCount; i++)
    {
        if (Mo_ReadStatus(i) != 0)
            return 0xff; /* 有设备通不上 */

        if (Mo_Dev[i].last != Motor_Status_UP)
            all_up = 0U;

        if (Mo_Dev[i].last != Motor_Status_DOWN)
            all_down = 0U;
    }

    if (all_up)
        return 1U;

    if (all_down)
        return 0U;

    return 0xff; /* 两台状态不一致 */
}

void MotorCtrl_UP(void)
{
    Mo_EnsureInit();
    osEventFlagsSet(MotorCtrl_Event, Motor_UP);
}

void MotorCtrl_DOWN(void)
{
    Mo_EnsureInit();
    osEventFlagsSet(MotorCtrl_Event, Motor_DOWN);
}

/* ================= 组状态机（唯一的事务发起者） ================= */

void MotorCtrl_Task(void *argument)
{
    uint32_t target = 0U;
    uint8_t retry = 0U;

    (void)argument;

    Mo_EnsureInit();

    for (;;)
    {
        uint32_t flags;

        /* 固定周期醒来：动作执行期间若来了新指令，直接改用新目标 */
        flags = osEventFlagsWait(MotorCtrl_Event,
                                 Motor_UP | Motor_DOWN,
                                 osFlagsWaitAny,
                                 pdMS_TO_TICKS(MO_TICK_MS));

        /* 注意：超时时 osEventFlagsWait 返回 osErrorTimeout(0xFFFFFFFE)，
           其低 5 位里就含 Motor_DOWN 的位，因此必须先过滤错误码再取位。 */
        if (((flags & osFlagsError) == 0U) &&
            ((flags & (Motor_UP | Motor_DOWN)) != 0U))
        {
            /* 两个方向位在同一周期内都被置位时（上位机 20ms 内连发两条相反指令），
               按"落杆"这一安全侧处理，上位机随后会重发。 */
            if ((flags & Motor_DOWN) != 0U)
                target = Motor_DOWN;
            else
                target = Motor_UP;

            retry = 0U;

            for (uint8_t i = 0U; i < Mo_DevCount; i++)
                Mo_Dev[i].last = (MoStatus_t)0;
        }

        if (target == 0U)
            continue;

        /* ── 阶段1：同一轮里读本卡所控设备，以"全部到位"为完成条件 ── */
        {
            uint8_t ok = 1U;
            uint8_t i;

            for (i = 0U; i < Mo_DevCount; i++)
            {
                if (Mo_ReadStatus(i) != 0)
                    ok = 0U;
            }

            if (ok && Mo_AllAtTarget(target))
            {
                Comm_Response(target);
                target = 0U;
                retry = 0U;
                continue;
            }
        }

        /* ── 阶段2：同一轮里顺序单播写本卡所控设备 ──
              两台写指令之间只隔"一帧 + 回显 + 静默"（9600 下约 21~25ms），
              这就是"机械动作同步"的保证来源；中途绝不插入读事务。
              因为 0x06 的回显占用总线，这里不能"背靠背连发"，否则会出现
              两驱动器同时驱动总线的争用，第二台的指令必然 CRC 错。
              单设备模式下 Mo_DevCount==1，本阶段只有一帧。 */
        {
            uint8_t i;

            for (i = 0U; i < Mo_DevCount; i++)
            {
                Mo_WriteStatus(i, target);
            }
        }

        /* ── 阶段3：修正次数用尽则放弃上报（与原有 fixnum>4 的行为一致：
              失败不调 motor_Response，上位机按超时处理） ── */
        retry++;
        if (retry > MO_RETRY_MAX)
        {
            target = 0U;
            retry = 0U;
        }
    }
}

/* ================= 解析任务（字节 → 帧 → 事务匹配） ================= */

static void MotorData_Handle(void)
{
    uint8_t frame[16];

    /* 每次至少要有"地址 + 功能码"两个字节才能判断帧长 */
    while (RB_GetAvailable(&RS485_BUFFER) >= 2U)
    {
        uint8_t addr = 0;
        uint8_t func = 0;
        uint8_t pktLen = 0;
        uint16_t crc;
        uint16_t recvCrc;

        if (!RB_PeekByte(&RS485_BUFFER, 0U, &addr))
            break;

        if (!RB_PeekByte(&RS485_BUFFER, 1U, &func))
            break;

        /* 只认本总线上的两台从站，其它字节逐个丢弃做重同步 */
        if (!Mo_IsKnownAddr(addr))
        {
            RB_SkipBytes(&RS485_BUFFER, 1U);
            continue;
        }

        if (func == MO_FUNC_READ)
        {
            pktLen = MO_RD_RSP_LEN;
        }
        else if (func == MO_FUNC_WRITE)
        {
            pktLen = MO_WR_RSP_LEN;
        }
        else if ((func == (MO_FUNC_READ | 0x80U)) ||
                 (func == (MO_FUNC_WRITE | 0x80U)))
        {
            pktLen = 5U; /* 异常应答 [ID][FUNC|80][异常码][CL][CH] */
        }
        else
        {
            RB_SkipBytes(&RS485_BUFFER, 1U);
            continue;
        }

        /* 帧还不完整，等下一批字节 */
        if (RB_GetAvailable(&RS485_BUFFER) < pktLen)
            break;

        if (RB_PeekBlock(&RS485_BUFFER, 0U, frame, pktLen) < pktLen)
            break;

        /* 校验：低位在前 */
        crc = Modbus_CRC16(frame, (uint16_t)(pktLen - 2U));
        recvCrc = (uint16_t)(((uint16_t)frame[pktLen - 1U] << 8) | frame[pktLen - 2U]);
        if (recvCrc != crc)
        {
            RB_SkipBytes(&RS485_BUFFER, 1U);
            continue;
        }

        /* 整帧消费掉 —— 包括 0x06 的回显帧：内容不用，但必须摘掉，
           否则 8 字节残料会积压在环形缓冲里，把后面 0x03 的解析顶偏。 */
        RB_SkipBytes(&RS485_BUFFER, pktLen);

        /* 线上刚安静下来：乐观地把总线令牌提前（这是"偏差能压到 21ms"的关键） */
        Mo_BusFreeAt = osKernelGetTickCount() + pdMS_TO_TICKS(Mo_BusSilenceMs);

        /* ---- 事务归属匹配：地址 + 功能码 + 帧长都要对上，才认这是本笔事务的回复 ---- */
        if (Mo_Pending.active && (frame[0] == Mo_Pending.addr))
        {
            if ((frame[1] == Mo_Pending.func) && (pktLen == Mo_Pending.expectLen))
            {
                Mo_Pending.active = 0U;

                if ((Mo_Pending.discard == 0U) && (func == MO_FUNC_READ))
                {
                    MoData_msg_t msg;

                    msg.addr = frame[0];
                    msg.data = Mo_StatusFromData(frame[4]);

                    /* 数据未知也照投，让事务立刻结束，不要白等一个超时 */
                    osMessageQueuePut(MotorData_Queue, &msg, 0U, 0U);
                }
            }
            else if (frame[1] == (uint8_t)(Mo_Pending.func | 0x80U))
            {
                /* 从站异常应答：内容无意义，直接结束本笔事务 */
                Mo_Pending.active = 0U;

                if (Mo_Pending.discard == 0U)
                {
                    MoData_msg_t msg;

                    msg.addr = frame[0];
                    msg.data = (MoStatus_t)0;
                    osMessageQueuePut(MotorData_Queue, &msg, 0U, 0U);
                }
            }
        }
    }
}

void MotorData_Task(void *argument)
{
    (void)argument;

    Mo_EnsureInit();

    for (;;)
    {
        /* 由 RS485_Task 在收到一帧突发后唤醒；无数据时阻塞，不空转 */
        osSemaphoreAcquire(MotorData_Semaphore, osWaitForever);
        MotorData_Handle();
    }
}
