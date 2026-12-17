#ifndef DRIVERS_BSP_DISPLAY_RENDER_H
#define DRIVERS_BSP_DISPLAY_RENDER_H

#include "stdint.h"
#include "time.h"
#include "stdbool.h"

// 步进值(单个字模的字节数)
#define ASCII_14_STEP (1344U)
#define GBK_14_STEP   (670320U)
#define ASCII_16_STEP (1536U)
#define GBK_16_STEP   (766080U)
#define ASCII_20_STEP (3840U)
#define GBK_20_STEP   (1436400U)
#define ASCII_24_STEP (4608U)
#define GBK_24_STEP   (1723680U)
#define ASCII_32_STEP (6144U)
#define GBK_32_STEP   (3064320U)

// 初始偏移值
#define ASCII_14_OFFSET (0U)
#define GBK_14_OFFSET   (ASCII_14_OFFSET + 4 * ASCII_14_STEP)
#define ASCII_16_OFFSET (GBK_14_OFFSET + 4 * GBK_14_STEP)
#define GBK_16_OFFSET   (ASCII_16_OFFSET + 4 * ASCII_16_STEP)
#define ASCII_20_OFFSET (GBK_16_OFFSET + 4 * GBK_16_STEP)
#define GBK_20_OFFSET   (ASCII_20_OFFSET + 4 * ASCII_20_STEP)
#define ASCII_24_OFFSET (GBK_20_OFFSET + 4 * GBK_20_STEP)
#define GBK_24_OFFSET   (ASCII_24_OFFSET + 4 * ASCII_24_STEP)
#define ASCII_32_OFFSET (GBK_24_OFFSET + 4 * GBK_24_STEP)
#define GBK_32_OFFSET   (ASCII_32_OFFSET + 4 * ASCII_32_STEP)

// 字号定义
typedef enum {
    font_14,
    font_16,
    font_20,
    font_24,
    font_32,
} FontSize_t;

// 字高定义
typedef enum {
    font14 = 14,
    font16 = 16,
    font20 = 20,
    font24 = 24,
    font32 = 32,
} FontHigh_t;

// 字型定义
typedef enum {
    font_st,
    font_fs,
    font_kt,
    font_ht,
} FontType_t;

// 颜色定义
typedef enum {
    black,
    red,
    green,
    yellow,
    blue,
    purple,
    cyan,
    white,
} DispColor_t;

// 对齐方式定义
typedef enum {
    align_left = 0, // 靠左显示
    align_center,   // 居中显示
    align_right,    // 靠右显示
} DispAlign_t;

// 字样
typedef struct {
    uint8_t FuncFlag[9];
    FontSize_t ft_size;   // 字号
    FontType_t ft_type;   // 字型
    uint8_t ft_light;     // 字体亮度
    uint8_t ft_max_light; // 字体最大亮度
} _Func;

extern _Func func;

extern uint16_t max_display_len;

void Disp_Fill(DispColor_t color, uint32_t start_y);

void RenderString(uint32_t start_x, uint32_t start_y, const uint8_t *p_text, uint32_t text_len, DispColor_t color, FontSize_t font_size, FontType_t font_type, bool line_break, DispAlign_t align);

void RenderChar(const uint8_t *p_text, uint16_t *x, uint16_t *y, FontSize_t font_size, FontType_t font_type, bool mode, bool line_break, DispColor_t color);

uint8_t auto_font_size(uint16_t len, uint8_t size);
uint16_t auto_line(uint8_t line, uint8_t font_size);
uint16_t set_align(uint16_t len, uint8_t font_size, uint8_t align);

void PowerOnFuncSet(void);

#endif // DRIVERS_BSP_DISPLAY_RENDER_H
