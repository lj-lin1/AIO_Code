#include "net_manager.h"
#include "iap_cmd.h"
#include "tcp_client.h"
#include "w25qxx.h"

void PowerOnIpSet(void)
{
    AIO_Parameter_t temp_para = {0};
    uint8_t reserved[2] = {0};

    // ¸ü¸ÄÎªflash
    W25Q256_Read(W25QXXIPADDR, (uint8_t *)&temp_para, sizeof(AIO_Parameter_t));

    if ((memcmp(temp_para.Reserved1, reserved, 2) == 0) && (memcmp(temp_para.Reserved2, reserved, 2) == 0))
    {
        Git_info_To_mainAPP(&temp_para);
        memcpy(&AIO_Parameter, &temp_para, sizeof(AIO_Parameter_t));
    }
    else
    {
        AIO_Parameter.ServerIP1[0] = 192;
        AIO_Parameter.ServerIP1[1] = 168;
        AIO_Parameter.ServerIP1[2] = 114;
        AIO_Parameter.ServerIP1[3] = 120;

        AIO_Parameter.ServerPort1[0] = 0x25;
        AIO_Parameter.ServerPort1[1] = 0x3A;

        Git_info_To_mainAPP(&AIO_Parameter);
        W25Q256_WriteAutoErase(W25QXXIPADDR, (uint8_t *)&AIO_Parameter, sizeof(AIO_Parameter_t));
    }
    TCP_Client_SetServer(AIO_Parameter.ServerIP1[0], AIO_Parameter.ServerIP1[1], AIO_Parameter.ServerIP1[2],
                         AIO_Parameter.ServerIP1[3], AIO_Parameter.ServerPort1[0] << 8 | AIO_Parameter.ServerPort1[1]);
}

void PowerOnDevSet(void)
{
    AIO_Device_t temp_dev = {0};

    W25Q256_Read(W25QXXDEVICE, (uint8_t *)&temp_dev, sizeof(AIO_Device_t));

    if (temp_dev.DevNum == AIO_DEVICE_NUM)
    {
        memcpy(&AIO_Device, &temp_dev, sizeof(AIO_Device_t));
    }
    else
    {
        temp_dev.DevNum = AIO_DEVICE_NUM;

        temp_dev.Dev[E4].DeviceType = 0XE4;
        temp_dev.Dev[E4].DeviceIndex = 0;

        temp_dev.Dev[E6].DeviceType = 0XE6;
        temp_dev.Dev[E6].DeviceIndex = 0;
        temp_dev.Dev[E6].UserData.FontLine = 0x06;

        temp_dev.Dev[E7].DeviceType = 0XE7;
        temp_dev.Dev[E7].DeviceIndex = 0;

        temp_dev.Dev[E8].DeviceType = 0XE8;
        temp_dev.Dev[E8].DeviceIndex = 0;

        temp_dev.Dev[F4].DeviceType = 0XF4;
        temp_dev.Dev[F4].DeviceIndex = 0;

        memcpy(&AIO_Device, &temp_dev, sizeof(AIO_Device_t));

        W25Q256_WriteAutoErase(W25QXXDEVICE, (uint8_t *)&temp_dev, sizeof(AIO_Device_t));
    }
}