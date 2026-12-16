#include "hub75.h"
#include "display.h"
#include "key.h"
#include "main.h"
#include "render.h"
#include "w25qxx.h"

uint8_t fontColor = red;
uint8_t fontSize = font_16;
uint8_t fontType = font_ht;

void init_hub75(void)
{
    // 初始化控制信号
    LED_OE = 1;
    LED_LAT = 0;
    LED_CLK = 0;

    // 初始化地址通道
    LED_A = 0;
    LED_B = 0;
    LED_C = 0;
    LED_D = 0;

    // 初始化颜色通道
    LED_R1 = 0;
    LED_G1 = 0;
    LED_B1 = 0;

    LED_R2 = 0;
    LED_G2 = 0;
    LED_B2 = 0;
}

_Func func = {
    .ft_size = font_14,
    .ft_type = font_fs,
    .ft_light = 4,
};

void PowerOnFuncSet(void)
{
    uint8_t font_flag[9] = "setfont";
    _Func temp_buf = {0};

    W25Q256_Read(W25QXXFUNC, (uint8_t *)&temp_buf, sizeof(_Func));

    if (memcmp(temp_buf.FuncFlag, font_flag, 8) == 0)
    {
        func = temp_buf;
    }
    else
    {
        memcpy(func.FuncFlag, font_flag, 9);
        func.ft_size = font_16;
        func.ft_type = font_ht;
        func.ft_light = 7;
        func.ft_max_light = 7;

        W25Q256_WriteAutoErase(W25QXXFUNC, (uint8_t *)&func, sizeof(_Func));
    }

    light_level = func.ft_light;
    light_max_level = func.ft_max_light;
    key_light_count = light_level;
}