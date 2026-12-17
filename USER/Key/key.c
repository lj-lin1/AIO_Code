#include "key.h"
#include "cmd.h"
#include "config_info.h"
#include "display.h"
#include "freertos_os2.h"
#include "gpio.h"
#include "render.h"
#include "w25qxx.h"

static const uint8_t testDisBuf[][240] = {
    "重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重",
    "庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆",
    "创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创",
    "迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪",
    "科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科",
    "技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技",
    "屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏",
    "幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕",
    "测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测",
    "试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试",
    "                                                                                                                                                                                                            ",
};

#define KEY_DEBOUNCE_MS 20      /* 按键去抖动时间 */
#define KEY_LONG_PRESS_MS 3000U /* 按住 ≥3s 判长按 */

typedef enum
{
    KEY_STATE_IDLE = 0,
    KEY_STATE_PRESS,
    KEY_STATE_TEST,
    KEY_STATE_LIGHT,
} Key_State_t;

Key_Info_t key_info = {0};
Key_State_t s_state = KEY_STATE_IDLE;

uint8_t s_release_seen = 0;  // 读到高电平标志
uint32_t s_release_tick = 0; // 读到高电平时间
uint8_t key_ctrl_flag = 0;   // 区分两种模式
uint8_t key_test_count = 0;  // 测试计数
uint8_t key_light_count = 1; // 亮度计数
uint8_t loop_test_flag = 0;  // 循环测试标志

typedef enum
{
    FACTORY_STATE_IDLE = 0,
    FACTORY_STATE_COLOR,
    FACTORY_STATE_AGING,
} Factory_State_t;

static Factory_State_t s_factory_state = FACTORY_STATE_IDLE;
static volatile uint8_t s_factory_key_pending = 0;

osThreadId_t Loop_Test_TaskHandle = NULL;
const osThreadAttr_t Loop_Test_attr = {
    .name = "Loop_Test",
    .stack_size = 128 * 4,
    .priority = osPriorityLow,
};

void Loop_Test_Task(void *argument)
{
    uint32_t testDisPlayCnt = 0;
    DispColor_t tempColor = red;
    FontSize_t tempSize = font_14;
    FontType_t tempType = font_fs;
    uint8_t lamp_true = 0;

    for (;;)
    {
        for (;;)
        {
            if (!loop_test_flag)
                break;

            RenderString(0, 0, (uint8_t *)testDisBuf[testDisPlayCnt], 240, tempColor, tempSize, tempType, true, align_left);
            testDisPlayCnt++;
            if (testDisPlayCnt >= 11)
            {
                tempColor++;
                tempSize++;
                tempType++;
                if (tempSize > font_32)
                {
                    LAMP = ~lamp_true;
                    tempSize = font_14;
                }
                if (tempColor > white)
                {
                    tempColor = red;
                }
                if (tempType > font_ht)
                {
                    tempType = font_st;
                }
                testDisPlayCnt = 0;
            }
            osDelay(1000);
        }
        osDelay(10);
    }
}

static void Key_RenderProgramCode(void)
{
    FactoryCfg_t cfg;
    Load_Factory_Info(&cfg);

    char code[CONFIG_FACTORY_CODE_LEN + 1U] = {0};
    memcpy(code, cfg.program_code, CONFIG_FACTORY_CODE_LEN);
    RenderString(0, 0, (uint8_t *)code, CONFIG_FACTORY_CODE_LEN, white, font_16, font_fs, true, align_left);
}

static void Key_FactoryClearIdle(void)
{
    loop_test_flag = 0;
    key_test_count = 0;
    s_factory_state = FACTORY_STATE_IDLE;
    Disp_Fill(black, 0);
}

void Key_TestHandler(void)
{
    if (key_test_count == 1)
        Disp_Fill(red, 0);
    else if (key_test_count == 2)
        Disp_Fill(green, 0);
    else if (key_test_count == 3)
        Disp_Fill(yellow, 0);
    else if (key_test_count == 4)
        Disp_Fill(blue, 0);
    else if (key_test_count == 5)
        Disp_Fill(purple, 0);
    else if (key_test_count == 6)
        Disp_Fill(cyan, 0);
    else if (key_test_count == 7)
        Disp_Fill(white, 0);
    else if (key_test_count == 8)
        Key_RenderProgramCode();
    else if (key_test_count == 9)
    {
        loop_test_flag = 1;
    }
    else
    {
        loop_test_flag = 0;
        Disp_Fill(red, 0);
        key_test_count = 1;
    }
}

static void Key_FactoryExecuteKeyEvent(void)
{
    if (s_factory_state != FACTORY_STATE_IDLE)
    {
        Key_FactoryClearIdle();
        return;
    }

    key_test_count++;
    Key_TestHandler();
}

void FactoryTest_InjectKey(void)
{
    s_factory_key_pending = 1;
}

void FactoryTest_SetColor(uint8_t color)
{
    loop_test_flag = 0;
    key_test_count = 0;
    s_factory_state = FACTORY_STATE_COLOR;
    Disp_Fill((DispColor_t)color, 0);
}

void FactoryTest_SetAging(void)
{
    key_test_count = 0;
    s_factory_state = FACTORY_STATE_AGING;
    loop_test_flag = 1;
}

void FactoryTest_Exit(void)
{
    Key_FactoryClearIdle();
}

void Key_LightHandler(void)
{
    if (key_light_count > light_max_level)
    {
        key_light_count = 1;
    }

    loop_test_flag = 0;

    light_level = (key_light_count > light_max_level) ? light_max_level : key_light_count;
    _Func func_buf = {0};
    W25Q256_Read(W25QXXFUNC, (uint8_t *)&func_buf, sizeof(_Func)); // 读取字体大小与类型
    func_buf.ft_light = light_level;
    func = func_buf;
    W25Q256_WriteAutoErase(W25QXXFUNC, (uint8_t *)&func_buf, sizeof(_Func)); // 保存字体大小与类型

    char temp[20] = {0};
    sprintf(temp, "当前亮度：_%d", light_level);
    RenderString(0, 0, (uint8_t *)temp, strlen(temp), green, font_20, font_ht, true, align_left);
}

void Key_CtrlHandler(void)
{
    key_info.now_time = HAL_GetTick();
    uint8_t pressed = (HAL_GPIO_ReadPin(KEY_GPIO_Port, KEY_Pin) == GPIO_PIN_RESET); // 读到低电平，进入PRESS

    switch (s_state)
    {
    case KEY_STATE_IDLE:
        /* 只认下降沿：提示刚结束时还按着不放也不会重复触发长按 */
        if (key_info.cnt)
        {
            key_info.cnt = 0;
            s_release_seen = 0;
            s_state = KEY_STATE_PRESS;
        }
        break;

    case KEY_STATE_PRESS:
        if ((uint32_t)(key_info.now_time - key_info.time) < KEY_DEBOUNCE_MS) /* 先等抖动过去 */
        {
            break;
        }

        if (pressed) // 长按，用于切换模式
        {
            s_release_seen = 0;
            if ((uint32_t)(key_info.now_time - key_info.time) >= KEY_LONG_PRESS_MS)
            {
                if (key_ctrl_flag == 0)
                {
                    key_ctrl_flag = 1;
                    s_state = KEY_STATE_LIGHT;
                }
                else
                {
                    key_ctrl_flag = 0;
                    s_state = KEY_STATE_TEST;
                }
            }
        }
        else // 短按
        {
            if (!s_release_seen)
            {
                s_release_seen = 1;
                s_release_tick = key_info.now_time;
            }
            if ((uint32_t)(key_info.now_time - s_release_tick) >= KEY_DEBOUNCE_MS) /* 松开确认 */
            {
                s_release_seen = 0;

                if (s_factory_state != FACTORY_STATE_IDLE)
                {
                    Key_FactoryClearIdle();
                    s_state = KEY_STATE_IDLE;
                }
                else if (key_ctrl_flag == 0)
                {
                    key_test_count++;
                    s_state = KEY_STATE_TEST;
                }
                else
                {
                    key_light_count++;
                    s_state = KEY_STATE_LIGHT;
                }
            }
        }
        break;

    case KEY_STATE_TEST:
        Key_TestHandler();
        s_state = KEY_STATE_IDLE;
        break;

    case KEY_STATE_LIGHT:
        Key_LightHandler();
        s_state = KEY_STATE_IDLE;
        break;

    default:
        s_state = KEY_STATE_IDLE;
        break;
    }
}

void Key_Task(void *argument)
{
    Loop_Test_TaskHandle = osThreadNew(Loop_Test_Task, NULL, &Loop_Test_attr);
    configASSERT(Loop_Test_TaskHandle != NULL);
    for (;;)
    {
        if (s_factory_key_pending)
        {
            s_factory_key_pending = 0;
            Key_FactoryExecuteKeyEvent();
        }
        Key_CtrlHandler();
        osDelay(10);
    }
}