#include "USART_Callback.h"
#include "RS232.h"
#include "RS485.h"

extern RS232_Handle_t rs232_ports[];
extern uint8_t rs485_rx_dma_buf[];

/* ================= 唯一 HAL 回调 ================= */

void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart,
                                uint16_t Size)
{
    /* RS232 分发 */
    RS232_RxEventFromISR(huart, Size);

    /* RS485 分发 */
    RS485_RxEventFromISR(huart, Size);
}

/* ================= 唯一 出错 回调 ================= */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    for (int i = 0; i < RS232_PORT_NUM; i++)
    {
        if (huart == rs232_ports[i].huart)
        {
            HAL_UART_DMAStop(huart);

            HAL_UARTEx_ReceiveToIdle_DMA(huart,
                                         rs232_ports[i].rx_dma_buf,
                                         RS232_RX_DMA_LEN);

            __HAL_DMA_DISABLE_IT(huart->hdmarx, DMA_IT_HT);
        }
    }

    if (huart == &RS485_UART)
    {
        HAL_UART_DMAStop(huart);

        HAL_UARTEx_ReceiveToIdle_DMA(huart,
                                     rs485_rx_dma_buf,
                                     RS485_RX_DMA_LEN);

        __HAL_DMA_DISABLE_IT(huart->hdmarx, DMA_IT_HT);
    }
}