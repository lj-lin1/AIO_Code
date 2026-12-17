#ifndef _KEY_H
#define _KEY_H

#include "main.h"
#include <stdbool.h>
#include "cmsis_os2.h"

typedef struct
{
    volatile uint8_t cnt;
    volatile uint32_t time;
    volatile uint32_t now_time;
} Key_Info_t;

extern Key_Info_t key_info;
extern uint8_t key_light_count;

void Key_Task(void *argument);

/* 工厂测试接口 */
void FactoryTest_InjectKey(void);
void FactoryTest_SetColor(uint8_t color);
void FactoryTest_SetAging(void);
void FactoryTest_Exit(void);

#endif // !BSP_KEY_KEY_H
