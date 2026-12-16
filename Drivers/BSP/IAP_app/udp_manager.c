#include "udp_manager.h"
#include "udp_app.h"

extern osMessageQueueId_t udpRxQueue;

void UDP_Manager_Task(void *argument)
{
    (void)argument;

    udpRxQueue = osMessageQueueNew(8, sizeof(udp_rx_item_t), NULL);

    for (;;)
    {
        // 队列满时先不取新包，等 Iap_Task 消费，避免长度信息丢失造成错位
        if (osMessageQueueGetSpace(udpRxQueue) == 0U)
        {
            osDelay(1);
            continue;
        }

        udp_rx_item_t item;
        if (UDP_Recv(&item.peer, &item.len))
        {
            (void)osMessageQueuePut(udpRxQueue, &item, 0, 0);
        }
        osDelay(1);
    }
}
