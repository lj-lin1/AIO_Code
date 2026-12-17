#include "render.h"
#include "cmsis_os2.h"
#include "config_info.h"
#include "display.h"
#include "hub75.h"
#include "key.h"
#include "w25qxx.h"

_Func func = {
    .ft_size = font_14,
    .ft_type = font_fs,
    .ft_light = 4,
};

typedef uint32_t (*getFontLibraryAddr)(uint32_t, const uint8_t *, FontType_t, uint16_t);
extern osThreadId_t Display_TaskHandle;

uint32_t getFontLibraryAddr_ASCII(uint32_t offset, const uint8_t *p_text, FontType_t type, uint16_t bytes_per_char);
uint32_t getFontLibraryAddr_GBK(uint32_t offset, const uint8_t *p_text, FontType_t type, uint16_t bytes_per_char);

// 不同大小字体的分发跳转
static getFontLibraryAddr calcu_addr[] = {
    getFontLibraryAddr_ASCII,
    getFontLibraryAddr_GBK,
};

// 字体大小对应表
static uint8_t Font_Height_Table[] = {
    font14,
    font16,
    font20,
    font24,
    font32,
};

// 字号决定基地址偏移
static const uint32_t size_table[] = {
    ASCII_14_OFFSET,
    GBK_14_OFFSET,
    ASCII_16_OFFSET,
    GBK_16_OFFSET,
    ASCII_20_OFFSET,
    GBK_20_OFFSET,
    ASCII_24_OFFSET,
    GBK_24_OFFSET,
    ASCII_32_OFFSET,
    GBK_32_OFFSET,
};

// 字型决定步进值
static const uint32_t type_table[] = {
    ASCII_14_STEP,
    GBK_14_STEP,
    ASCII_16_STEP,
    GBK_16_STEP,
    ASCII_20_STEP,
    GBK_20_STEP,
    ASCII_24_STEP,
    GBK_24_STEP,
    ASCII_32_STEP,
    GBK_32_STEP,
};

static void getFontLibraryBuff(const uint8_t *p_text, uint8_t *font_buff, FontType_t font_type, FontSize_t font_size, bool mode);

/**
 * @brief 全屏填充
 *
 * @param color 要填充的颜色
 * @param start_y 起始纵坐标(为0时填充所有行)
 */
void Disp_Fill(DispColor_t color, uint32_t start_y)
{
    uint32_t row_offset = start_y * SCREEN_PIXEL_ROW;

    if (start_y == 0)
    {
        for (uint32_t i = 0; i < DISRAM_SIZE; i++)
        {
            pixel_map[i] = color;
        }
    }
    else
    {
        switch (fontSize)
        {
        case font_14: {
            for (uint32_t i = row_offset; i < row_offset + (font14 * SCREEN_PIXEL_ROW); i++)
            {
                pixel_map[i] = color;
            }
        }
        break;
        case font_16: {
            for (uint32_t i = row_offset; i < row_offset + (font16 * SCREEN_PIXEL_ROW); i++)
            {
                pixel_map[i] = color;
            }
        }
        break;
        case font_20: {
            for (uint32_t i = row_offset; i < row_offset + (font20 * SCREEN_PIXEL_ROW); i++)
            {
                pixel_map[i] = color;
            }
        }
        break;
        case font_24: {
            for (uint32_t i = row_offset; i < row_offset + (font24 * SCREEN_PIXEL_ROW); i++)
            {
                pixel_map[i] = color;
            }
        }
        break;
        case font_32: {
            for (uint32_t i = row_offset; i < row_offset + (font32 * SCREEN_PIXEL_ROW); i++)
            {
                pixel_map[i] = color;
            }
        }
        break;
        default: {
            for (uint32_t i = 0; i < DISRAM_SIZE; i++)
            {
                pixel_map[i] = color;
            }
        }
        break;
        }
    }
    osThreadFlagsSet(Display_TaskHandle, 0x01);
}

// 检查是否为GBK编码
static inline bool IsGBK(uint8_t high, uint8_t low)
{
    // 检查高位：0x81 - 0xFE
    if (high >= 0x81 && high <= 0xFE)
    {
        // 检查低位：0x40 - 0xFE，且排除 0x7F
        if (low >= 0x40 && low <= 0xFE && low != 0x7F)
        {
            return true;
        }
    }

    return false;
}

/**
 * @brief 单个字符的像素宽度（与 RenderChar 的 CHAR_WEIGHT 保持一致）
 *
 * @param font_size 字号选择
 * @param mode ASCII码/GBK码选择
 * @return uint16_t 该字符占用的像素列数
 */
static inline uint16_t FontCharWidth(FontSize_t font_size, bool mode)
{
    return Font_Height_Table[font_size] / (2 - mode);
}

/**
 * @brief 计算一段文字的水平起始坐标
 *
 * @param width 本段像素宽度
 * @param left 显示区左边界
 * @param right 显示区右边界
 * @param align 对齐方式
 * @return uint16_t 起始横坐标
 */
static inline uint16_t AlignStart(uint16_t width, uint16_t left, uint16_t right, DispAlign_t align)
{
    uint16_t area = right - left;

    if (width > area)
    { // 理论上不会发生，兜底按左边界处理
        return left;
    }

    switch (align)
    {
    case align_center:
        return (uint16_t)(left + ((area - width) / 2));
    case align_right:
        return (uint16_t)(right - width);
    default:
        return left;
    }
}

/**
 * @brief 测量一个物理行（到换行符、显示区边界或串尾为止）
 *
 * @param p_text 字符串指针
 * @param text_len 剩余字节数
 * @param left 显示区左边界
 * @param right 显示区右边界
 * @param font_size 字号选择
 * @param line_break 是否把 '_'、'\n' 当作换行符
 * @param used 输出：本段占用的字节数（不含换行符）
 * @param stopped_by_break 输出：本段是否被换行符结束
 * @return uint16_t 本段像素宽度
 */
static uint16_t MeasureSegment(const uint8_t *p_text, uint32_t text_len, uint16_t left, uint16_t right, FontSize_t font_size, bool line_break, uint32_t *used, bool *stopped_by_break)
{
    uint32_t i = 0;
    uint16_t width = 0;
    uint16_t area = right - left;

    *stopped_by_break = false;

    while (i < text_len)
    {
        bool mode;
        uint8_t step;

        if (line_break && ((p_text[i] == '\n') || (p_text[i] == '_')))
        { // 换行符，本段到此为止
            *stopped_by_break = true;
            break;
        }

        if (p_text[i] >= 0x20 && p_text[i] <= 0x7F)
        { // 判断是否为ASCII
            mode = false;
            step = 1;
        }
        else if (((i + 1) < text_len) && IsGBK(p_text[i], p_text[i + 1]))
        { // 判断是否为GBK
            mode = true;
            step = 2;
        }
        else
        {
            i++; // 容错处理
            continue;
        }

        if ((width + FontCharWidth(font_size, mode)) > area)
        { // 显示区放不下这个字符，本段到此为止
            break;
        }

        width += FontCharWidth(font_size, mode);
        i += step;
    }

    *used = i;

    return width;
}

/**
 * @brief 在屏幕上渲染字符串（支持中英文混排及换行）
 *
 * @param start_x 起始横坐标
 * @param start_y 起始纵坐标
 * @param p_text 字符串指针
 * @param text_len 字符串长度
 * @param color 字体颜色
 * @param font_size 字号选择
 * @param font_type 字型选择
 * @param line_break 是否自动换行
 * @param align 对齐方式：靠左(start_x 作为左边界)，居中/靠右按整屏对齐
 */
void RenderString(uint32_t start_x, uint32_t start_y, const uint8_t *p_text, uint32_t text_len, DispColor_t color, FontSize_t font_size, FontType_t font_type, bool line_break, DispAlign_t align)
{
    uint16_t cur_x = start_x;
    uint16_t cur_y = start_y;

    fontColor = color;
    fontSize = font_size;
    fontType = font_type;

    // 边界检查
    if (font_size < font_14)
        font_size = font_14;
    else if (font_size > font_32)
        font_size = font_32;

    // 清屏
    if (line_break && (cur_x == 0) && (cur_y == 0))
        Disp_Fill(black, 0);
    else
        Disp_Fill(black, cur_y);

    // 靠左显示时 start_x 作为左边界，居中/靠右显示时 start_x 不参与，按整屏对齐
    const uint16_t area_left = (align == align_left) ? (uint16_t)start_x : 0;
    const uint16_t area_right = SCREEN_PIXEL_ROW;
    const uint16_t line_height = Font_Height_Table[font_size];

    uint32_t i = 0;

    while (i < text_len)
    {
        // 全屏边界检测
        if (SCREEN_PIXEL_COL - cur_y < line_height)
        {
            break;
        }

        // 先测量本物理行的像素宽度，再按对齐方式决定这一行的起点
        uint32_t used = 0;
        bool stopped_by_break = false;
        uint16_t line_width = MeasureSegment(&p_text[i], text_len - i, area_left, area_right, font_size, line_break, &used, &stopped_by_break);

        if ((used == 0) && !stopped_by_break)
        { // 显示区连一个字符都放不下，直接结束，避免原地打转
            break;
        }

        cur_x = AlignStart(line_width, area_left, area_right, align);

        uint32_t line_end = i + used;
        while (i < line_end)
        {
            bool mode;
            uint8_t step;

            if (p_text[i] >= 0x20 && p_text[i] <= 0x7F)
            { // 判断是否为ASCII
                mode = false;
                step = 1;
            }
            else if (((i + 1) < text_len) && IsGBK(p_text[i], p_text[i + 1]))
            { // 判断是否为GBK
                mode = true;
                step = 2;
            }
            else
            {
                i++; // 容错处理
                continue;
            }

            // 折行已由上方测量统一处理，这里只负责把字符点阵写进显存
            RenderChar(&p_text[i], &cur_x, &cur_y, font_size, font_type, mode, false, color);
            i += step;
        }

        if (stopped_by_break)
        { // 换行符：吃掉该字节，进入下一行
            i += 1;
        }
        else if (!line_break)
        { // 单行显示：超出显示区的部分已截断，不再产生新的物理行
            break;
        }

        cur_x = area_left;
        cur_y += line_height;
    }

    // 标记画面已更新，等待底层扫描刷新
    osThreadFlagsSet(Display_TaskHandle, 0x01);
}

#define CHAR_HEIGHT (Font_Height_Table[font_size])
#define CHAR_WEIGHT (Font_Height_Table[font_size] / (2 - mode))
/**
 * @brief 渲染单个字符（支持自动换行）
 *
 * @param p_text 字符指针
 * @param x 横坐标指针
 * @param y 纵坐标指针
 * @param font_size 字号选择
 * @param font_type 字型选择
 * @param mode ASCII码/GBK码选择
 * @param line_break 是否自动换行
 * @param color 字符颜色
 */
void RenderChar(const uint8_t *p_text, uint16_t *x, uint16_t *y, FontSize_t font_size, FontType_t font_type, bool mode, bool line_break, DispColor_t color)
{
    static uint8_t font_buff[512] = {0};
    getFontLibraryBuff(p_text, font_buff, font_type, font_size, mode);

    // 若是显示GBK文字，则先判断此行剩余空间是否足够
    if ((*x > SCREEN_PIXEL_ROW - CHAR_WEIGHT) && line_break && mode)
    {
        *y += CHAR_HEIGHT;
        *x = 0;
    }

    if (*y > SCREEN_PIXEL_COL - CHAR_HEIGHT)
        return;

    if (*x > SCREEN_PIXEL_ROW - CHAR_WEIGHT)
        return;

    for (uint8_t i = 0; i < CHAR_HEIGHT; i++)
    { // 行遍历
        for (uint8_t j = 0; j < CHAR_WEIGHT; j++)
        { // 列遍历
            if (((font_buff[i * ((CHAR_WEIGHT + 7) / 8) + j / 8] << j % 8) & 0x80) == 0)
                pixel_map[SCREEN_PIXEL_ROW * (i + *y) + *x + j] = black;
            else
                pixel_map[SCREEN_PIXEL_ROW * (i + *y) + *x + j] = color;
        }
    }

    *x += CHAR_WEIGHT;

    if ((*x > SCREEN_PIXEL_ROW - CHAR_HEIGHT / 2) && line_break)
    { // 全屏显示的时候需要换行，单行显示的时候不用
        *y += CHAR_HEIGHT;
        *x = 0;
    }
}

/**
 * @brief 读取字库芯片中对应字号和字型的点阵位图
 *
 * @param p_text 字符指针
 * @param font_buff 位图缓冲区指针
 * @param font_type 字型选择
 * @param font_size 字号选择
 * @param mode ASCII码/GBK码选择
 */
void getFontLibraryBuff(const uint8_t *p_text, uint8_t *font_buff, FontType_t font_type, FontSize_t font_size, bool mode)
{
    // 计算需要从字库芯片中读取的字节数
    uint16_t bytes_per_char = CHAR_HEIGHT * ((CHAR_WEIGHT + 7) / 8);

    // 计算点阵位图在字库中的地址
    uint32_t base_offset = size_table[font_size * 2 + mode] + type_table[font_size * 2 + mode] * font_type;

    // 目标地址 = 该字库分区的基地址 + (字符在字库中的序号 × 每个字符占用的字节数)
    uint32_t buff_addr = calcu_addr[mode](base_offset, p_text, font_type, bytes_per_char);

    W25Q256_Read(buff_addr, font_buff, bytes_per_char);
}

uint32_t getFontLibraryAddr_ASCII(uint32_t offset, const uint8_t *p_text, FontType_t type, uint16_t bytes_per_char)
{
    uint32_t buff_addr = 0;

    buff_addr = offset + (p_text[0] - 0x20) * bytes_per_char;

    return buff_addr;
}

uint32_t getFontLibraryAddr_GBK(uint32_t offset, const uint8_t *p_text, FontType_t type, uint16_t bytes_per_char)
{
    uint32_t buff_addr = 0, index = 0;

    if (p_text[1] < 0x7f)
        index = (uint32_t)(p_text[0] - 0x81) * 190 + (p_text[1] - 0x40);
    else
        index = (uint32_t)(p_text[0] - 0x81) * 190 + (p_text[1] - 0x41);

    buff_addr = offset + index * bytes_per_char;

    return buff_addr;
}

uint16_t max_display_len = 0;
/**
 * @brief 字体自适应,有单行截断
 *
 * @param len 字符串长度
 * @param font_size 设置的字号码
 * @return uint8_t 处理完成后的字号大小
 */
uint8_t auto_font_size(uint16_t len, uint8_t font_size)
{
    max_display_len = SCREEN_PIXEL_ROW / ((font_size + 1) * 4);

    if (!font_size)
    { // 若字号为0，则进行自适应
        for (int16_t i = 1; i <= 3; i++)
        { // 遍历所有字号在当前屏幕大小下的最大字符长度
            max_display_len = SCREEN_PIXEL_ROW / ((i + 1) * 4);

            if (max_display_len >= len)
            {
                font_size++;
            }
            else
            {
                max_display_len = SCREEN_PIXEL_ROW / (i * 4);
                break;
            }
        }

        if (!font_size)
        { // 若最小字号都会溢出，则使用最小字号
            font_size = font_14;
            max_display_len = SCREEN_PIXEL_ROW / ((font_14 + 1) * 4);
        }
    }

    return font_size;
}

/**
 * @brief 自适应行数
 *
 * @param line 设定的行数
 * @param font_size 字体大小
 * @return uint8_t y轴起始值
 */
uint16_t auto_line(uint8_t line, uint8_t font_size)
{
    uint16_t y;

    if (line)
    { // 非自适应则通过行数计算y轴的坐标
        y = (font_size + 1) * 8 * line;
    }
    else
    {
        y = (SCREEN_PIXEL_COL - (font_size + 1) * 8) / 2;
    }

    return y;
}

/**
 * @brief 设置对齐模式
 *
 * @param len 字符串长度
 * @param font_size 字体大小
 * @param align 对其模式
 * @return uint16_t x轴起始值
 */
uint16_t set_align(uint16_t len, uint8_t font_size, uint8_t align)
{
    uint16_t x;

    switch (align)
    {
    case 1: // 居中对齐
        x = (SCREEN_PIXEL_ROW - ((font_size + 1) * 4 * (len))) / 2;
        break;

    case 2: // 左对齐
        x = 0;
        break;

    case 3: // 右对齐
        x = SCREEN_PIXEL_ROW - ((font_size + 1) * 4 * len);
        break;

    default:
        x = 0;
        break;
    }

    return x;
}

void PowerOnFuncSet(void)
{
    uint8_t font_flag[9] = "setfont";
    _Func temp_buf = {0};
    FactoryCfg_t factory_cfg;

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

    Load_Factory_Info(&factory_cfg);
    light_max_level = factory_cfg.max_brightness;
    func.ft_max_light = light_max_level;

    light_level = func.ft_light;
    key_light_count = light_level;
}