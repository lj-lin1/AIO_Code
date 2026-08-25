#include "key.h"
#include "display.h"
#include "freertos_os2.h"
#include "gpio.h"
#include "render.h"
#include "tcp_client_cmd.h"
#include "voice.h"

osSemaphoreId_t test_semaphore;

static const uint8_t dev_info[] = "程序:_9J302E9110_模组:_1-1038";

static const uint8_t testDisBuf[][120] = {
    "重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重重",
    "庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆庆",
    "创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创创",
    "迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪迪",
    "科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科科",
    "技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技技",
    "屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏屏",
    "幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕幕",
    "测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测测",
    "试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试试",
    "                                                                                                      ",
};

void TestKey_Task(void *argument)
{
    test_semaphore = osSemaphoreNew(1, 0, NULL);

    uint32_t test_cnt = 0;
    uint32_t testDisPlayCnt = 0;
    DispColor_t tempColor = red;
    FontSize_t tempSize = font_14;
    FontType_t tempType = font_fs;

    bool lamp_f = false;
    bool motor_f = false;

    for (;;)
    {
        osSemaphoreAcquire(test_semaphore, osWaitForever);

        test_cnt++;

        if (test_cnt == 1)
            Disp_Fill(green, 0);
        else if (test_cnt == 2)
            Disp_Fill(red, 0);
        else if (test_cnt == 3)
            Disp_Fill(yellow, 0);
        else if (test_cnt == 4)
            Disp_Fill(blue, 0);
        else if (test_cnt == 5)
            Disp_Fill(purple, 0);
        else if (test_cnt == 6)
            Disp_Fill(cyan, 0);
        else if (test_cnt == 7)
            Disp_Fill(white, 0);
        else if (test_cnt == 8)
            RenderString(0, 0, (uint8_t *)dev_info, strlen((char *)dev_info), white, font_16, font_fs, true);
        else
            break;
    }

    for (;;)
    {
        if (osSemaphoreAcquire(test_semaphore, 0) == osOK)
            NVIC_SystemReset();

        RenderString(0, 0, (uint8_t *)testDisBuf[testDisPlayCnt], 120, tempColor, tempSize, tempType, true);
        testDisPlayCnt++;
        if (testDisPlayCnt >= 11)
        {
            tempColor++;
            tempSize++;
            tempType++;
            if (tempSize >= font_32)
            {
                tempSize = font_14;
            }
            if (tempColor >= white)
            {
                tempColor = red;
            }
            if (tempType >= font_ht)
            {
                tempType = font_fs;

                HS = 1;
                LAMP = !lamp_f;

                if (!motor_f)
                {
                    MotorCtrl_UP();
                    Voice_Send((uint8_t *)"栏杆抬起", strlen("栏杆抬起"));
                }
                else
                {
                    MotorCtrl_DOWN();
                    Voice_Send((uint8_t *)"栏杆落下", strlen("栏杆落下"));
                }

                osDelay(2000);
                HS = 0;
                lamp_f = !lamp_f;
                motor_f = !motor_f;
            }
            testDisPlayCnt = 0;
        }

        osDelay(1000);
    }
}