#ifndef BSP_LED_LED_H
#define BSP_LED_LED_H

#include "main.h"
#include "render.h"

// #define STATIC_MODE // 使用静态扫描
#define SCAN_MODE // 使用动态扫描模式

/*
标准75接口点阵屏管脚定义,缺口在左
R1      G1
B1      GND
R2      G2
B2      GND
A     	B
C       D
CLK	    LAT
OE      GND
*/

// SRAM 位带操作宏
#define BITBAND_SRAM(address, bit) \
    (*(volatile uint32_t *)(0x22000000 + ((uint32_t)(address) - 0x20000000) * 0x20 + (bit) * 0x04))

// 外设位带操作宏
#define BITBAND_PERIPH(address, bit) \
    (*(volatile uint32_t *)(0x42000000 + ((uint32_t)(address) - 0x40000000) * 0x20 + (bit) * 0x04))

// HUB75控制信号
#define LED_OE  BITBAND_PERIPH(&(LED_OE_GPIO_Port->ODR), 0)
#define LED_CLK BITBAND_PERIPH(&(LED_SCK_GPIO_Port->ODR), 1)
#define LED_LAT BITBAND_PERIPH(&(LED_LAT_GPIO_Port->ODR), 3)

// HUB75地址通道
#define LED_A BITBAND_PERIPH(&(LED_A_GPIO_Port->ODR), 4)
#define LED_B BITBAND_PERIPH(&(LED_B_GPIO_Port->ODR), 5)
#define LED_C BITBAND_PERIPH(&(LED_C_GPIO_Port->ODR), 6)
#define LED_D BITBAND_PERIPH(&(LED_D_GPIO_Port->ODR), 7)

// HUB75颜色通道
#define LED_R1  BITBAND_PERIPH(&(LED_R1_GPIO_Port->ODR), 9)
#define LED_G1  BITBAND_PERIPH(&(LED_G1_GPIO_Port->ODR), 10)
#define LED_B1  BITBAND_PERIPH(&(LED_B1_GPIO_Port->ODR), 12)

#define LED_R2  BITBAND_PERIPH(&(LED_R2_GPIO_Port->ODR), 15)
#define LED_G2  BITBAND_PERIPH(&(LED_G2_GPIO_Port->ODR), 6)
#define LED_B2  BITBAND_PERIPH(&(LED_B2_GPIO_Port->ODR), 7)

#define LED_R3  BITBAND_PERIPH(&(LED_R3_GPIO_Port->ODR), 8)
#define LED_G3  BITBAND_PERIPH(&(LED_G3_GPIO_Port->ODR), 9)
#define LED_B3  BITBAND_PERIPH(&(LED_B3_GPIO_Port->ODR), 0)

#define LED_R4  BITBAND_PERIPH(&(LED_R4_GPIO_Port->ODR), 1)
#define LED_G4  BITBAND_PERIPH(&(LED_G4_GPIO_Port->ODR), 2)
#define LED_B4  BITBAND_PERIPH(&(LED_B4_GPIO_Port->ODR), 3)

#define LED_R5  BITBAND_PERIPH(&(LED_R5_GPIO_Port->ODR), 4)
#define LED_G5  BITBAND_PERIPH(&(LED_G5_GPIO_Port->ODR), 5)
#define LED_B5  BITBAND_PERIPH(&(LED_B5_GPIO_Port->ODR), 6)

#define LED_R6  BITBAND_PERIPH(&(LED_R6_GPIO_Port->ODR), 13)
#define LED_G6  BITBAND_PERIPH(&(LED_G6_GPIO_Port->ODR), 14)
#define LED_B6  BITBAND_PERIPH(&(LED_B6_GPIO_Port->ODR), 15)

#define LED_R7  BITBAND_PERIPH(&(LED_R7_GPIO_Port->ODR), 0)
#define LED_G7  BITBAND_PERIPH(&(LED_G7_GPIO_Port->ODR), 1)
#define LED_B7  BITBAND_PERIPH(&(LED_B7_GPIO_Port->ODR), 2)

#define LED_R8  BITBAND_PERIPH(&(LED_R8_GPIO_Port->ODR), 3)
#define LED_G8  BITBAND_PERIPH(&(LED_G8_GPIO_Port->ODR), 4)
#define LED_B8  BITBAND_PERIPH(&(LED_B8_GPIO_Port->ODR), 5)

#define LED_R9  BITBAND_PERIPH(&(LED_R9_GPIO_Port->ODR), 6)
#define LED_G9  BITBAND_PERIPH(&(LED_G9_GPIO_Port->ODR), 7)
#define LED_B9  BITBAND_PERIPH(&(LED_B9_GPIO_Port->ODR), 8)

#define LED_R10 BITBAND_PERIPH(&(LED_R10_GPIO_Port->ODR), 9)
#define LED_G10 BITBAND_PERIPH(&(LED_G10_GPIO_Port->ODR), 10)
#define LED_B10 BITBAND_PERIPH(&(LED_B10_GPIO_Port->ODR), 0)

extern uint8_t fontColor;
extern uint8_t fontSize;
extern uint8_t fontType;

#define W25QXXFUNC 32 * 1024 * 1024 - 4096 * 3

typedef struct {
    uint8_t FuncFlag[9];
    FontSize_t ft_size;   // 字号
    FontType_t ft_type;   // 字型
    uint8_t ft_light;     // 字体亮度
    uint8_t ft_max_light; // 字体最大亮度
} _Func;

extern _Func func;

void init_hub75(void);
void PowerOnFuncSet(void);

#endif // !BSP_LED_LED_H