#include "iap_cmd.h"

#include "crc.h"
#include "iwdg.h"
#include "rtc.h"

#define U8_LEN(x) ((x) * sizeof(uint32_t))
#define U32_LEN(y) ((y) / sizeof(uint32_t))

static void cmd_Test_00(udp_peer_t *peer, iap_frame_t *IAP_Data);
static void cmd_ReportIp_01(udp_peer_t *peer, iap_frame_t *IAP_Data);
static void cmd_ForceModifyIP_02(udp_peer_t *peer, iap_frame_t *IAP_Data);
static void cmd_ReportFirmwareStatus_03(udp_peer_t *peer, iap_frame_t *IAP_Data);
static void cmd_PrepareUpgrade_04(udp_peer_t *peer, iap_frame_t *IAP_Data);
static void cmd_SendUpgradePackage_05(udp_peer_t *peer, iap_frame_t *IAP_Data);
static void cmd_EnterRecoveryMode_06(udp_peer_t *peer, iap_frame_t *IAP_Data);
static void cmd_Restart_07(udp_peer_t *peer, iap_frame_t *IAP_Data);

const iap_cmd_handler_fn_t g_iap_cmd_table[] = {
    cmd_Test_00,
    cmd_ReportIp_01,
    cmd_ForceModifyIP_02,
    cmd_ReportFirmwareStatus_03,
    cmd_PrepareUpgrade_04,
    cmd_SendUpgradePackage_05,
    cmd_EnterRecoveryMode_06,
    cmd_Restart_07,
};

_Static_assert(sizeof(g_iap_cmd_table) / sizeof(g_iap_cmd_table[0]) == IAP_CMD_TABLE_SIZE,
               "IAP command table size mismatch");

/**
 * @brief  内部函数，构造返回数据包并发送
 *
 * @param  ReSeq: 帧序号
 * @param  ReCmd: 返回命令
 * @param  ReLen: 数据长度(单位: uint32_t)
 * @param  ReData: 数据
 */
void iap_cmd_send_response(udp_peer_t *peer, uint32_t ReSeq, uint32_t ReCmd, uint32_t ReLen, uint32_t *ReData)
{
    static uint32_t ReBuff[FRAME_MAX_LEN] = {0};

    iap_frame_t *pIAP_ReTmp = (iap_frame_t *)&(ReBuff);
    pIAP_ReTmp->head = FRAME_HEAD;
    pIAP_ReTmp->seq = ReSeq;
    pIAP_ReTmp->cmd = ReCmd;
    pIAP_ReTmp->len = ReLen;

    if (ReLen != 0 && ReData != NULL) // 数据载荷
        memcpy(pIAP_ReTmp->data_crc, ReData, U8_LEN(ReLen));

    // crc校验值
    pIAP_ReTmp->data_crc[ReLen] = HAL_CRC_Calculate(&hcrc, (uint32_t *)pIAP_ReTmp, U32_LEN((sizeof(iap_frame_t) + U8_LEN(ReLen))));

    // 命令1和2使用广播发送（0x00 等其余命令按帧来源单播应答）
    if (ReCmd == rtn_cmd01 || ReCmd == rtn_cmd02)
    {
        UDP_SendBroadcast(peer->port, (uint8_t *)&ReBuff, sizeof(iap_frame_t) + U8_LEN(ReLen) + sizeof(uint32_t)); // 发送广播
    }
    else
    {
        UDP_Send(&peer->addr, peer->port, (uint8_t *)&ReBuff, sizeof(iap_frame_t) + U8_LEN(ReLen) + sizeof(uint32_t)); // 发送单播
    }
}

/**
 * @brief 查询模式/能力（0x00）
 *
 * @param  IAP_Data: IAP数据包
 */
static void cmd_Test_00(udp_peer_t *peer, iap_frame_t *IAP_Data)
{
    if (IAP_Data->len < 1U || IAP_Data->data_crc[0] != IAP_HANDSHAKE_MAGIC)
        return;

    uint32_t ReData[4] = {0};
    ReData[0] = IAP_HANDSHAKE_MAGIC;
    ReData[1] = IAP_MODE_MAIN_APP;
    ReData[2] = IAP_CAPS;
    ReData[3] = IAP_HW_ID;

    iap_cmd_send_response(peer, IAP_Data->seq, rtn_cmd00, U32_LEN(sizeof(ReData)), ReData);
}

/**
 * @brief  报告IP地址（0x01）
 *
 * @param  IAP_Data: IAP数据包
 */
static void cmd_ReportIp_01(udp_peer_t *peer, iap_frame_t *IAP_Data)
{
    SysInfo_t config_info;
    Load_Config_Info(&config_info);

    uint32_t ReData[4] = {0};
    ReData[0] = ((uint32_t)config_info.net_cfg.ip[0] << 24) |
                ((uint32_t)config_info.net_cfg.ip[1] << 16) |
                ((uint32_t)config_info.net_cfg.ip[2] << 8) |
                ((uint32_t)config_info.net_cfg.ip[3]);
    ReData[1] = ((uint32_t)config_info.net_cfg.mask[0] << 24) |
                ((uint32_t)config_info.net_cfg.mask[1] << 16) |
                ((uint32_t)config_info.net_cfg.mask[2] << 8) |
                ((uint32_t)config_info.net_cfg.mask[3]);
    ReData[2] = ((uint32_t)config_info.net_cfg.gw[0] << 24) |
                ((uint32_t)config_info.net_cfg.gw[1] << 16) |
                ((uint32_t)config_info.net_cfg.gw[2] << 8) |
                ((uint32_t)config_info.net_cfg.gw[3]);
    ReData[3] = config_info.net_cfg.port;

    iap_cmd_send_response(peer, IAP_Data->seq, rtn_cmd01, U32_LEN(sizeof(ReData)), ReData);
}

/**
 * @brief  强制修改IP地址（0x02）
 *
 * @param  IAP_Data: IAP数据包
 */
static void cmd_ForceModifyIP_02(udp_peer_t *peer, iap_frame_t *IAP_Data)
{
    if (IAP_Data->len < 4U)
        return;

    uint32_t TmpData[4] = {0};
    memcpy(TmpData, IAP_Data->data_crc, sizeof(TmpData));

    NetConfig_t net_info = {0};
    net_info.ip[0] = (uint8_t)(TmpData[0] >> 24);
    net_info.ip[1] = (uint8_t)(TmpData[0] >> 16);
    net_info.ip[2] = (uint8_t)(TmpData[0] >> 8);
    net_info.ip[3] = (uint8_t)(TmpData[0]);
    net_info.mask[0] = (uint8_t)(TmpData[1] >> 24);
    net_info.mask[1] = (uint8_t)(TmpData[1] >> 16);
    net_info.mask[2] = (uint8_t)(TmpData[1] >> 8);
    net_info.mask[3] = (uint8_t)(TmpData[1]);
    net_info.gw[0] = (uint8_t)(TmpData[2] >> 24);
    net_info.gw[1] = (uint8_t)(TmpData[2] >> 16);
    net_info.gw[2] = (uint8_t)(TmpData[2] >> 8);
    net_info.gw[3] = (uint8_t)(TmpData[2]);
    net_info.port = TmpData[3];

    SysInfo_t config_info;
    Load_Config_Info(&config_info);
    config_info.net_cfg = net_info;

    // 只更新 config_info.net_cfg，重启后由上电流程读取生效
    Edit_Config_Info(&config_info);

    // 直接应答，随后延时 1 秒复位
    iap_cmd_send_response(peer, IAP_Data->seq, rtn_cmd02, 0, NULL);

    HAL_IWDG_Refresh(&hiwdg);
    osDelay(1000);
    NVIC_SystemReset();
}

/**
 * @brief 报告固件状态（0x03）
 *
 * @param IAP_Data IAP数据包
 */
static void cmd_ReportFirmwareStatus_03(udp_peer_t *peer, iap_frame_t *IAP_Data)
{
    SysInfo_t config_info;
    Load_Config_Info(&config_info);

    uint32_t ReData[8] = {0};
    ReData[0] = config_info.app_info.size;  // 主卡固件大小
    ReData[1] = config_info.app_info.crc32; // 主卡固件CRC32
    ReData[2] = config_info.update_sta;     // 主卡升级状态
    ReData[3] = 0U;                         // 单卡：从卡离线
    ReData[4] = IAP_MODE_UNKNOWN;           // 单卡：从卡模式未知
    ReData[5] = 0U;                         // 从卡固件大小
    ReData[6] = 0U;                         // 从卡固件CRC32
    ReData[7] = IAP_UPDATE_UNKNOWN;         // 从卡升级状态未知

    iap_cmd_send_response(peer, IAP_Data->seq, rtn_cmd03, U32_LEN(sizeof(ReData)), ReData);
}

/**
 * @brief 准备升级（0x04）
 *
 * @param IAP_Data IAP数据包
 */
static void cmd_PrepareUpgrade_04(udp_peer_t *peer, iap_frame_t *IAP_Data)
{
    // main app 无升级，返回 busy / 状态不允许
    uint32_t status = iap_status_busy;
    iap_cmd_send_response(peer, IAP_Data->seq, rtn_cmd04, U32_LEN(sizeof(status)), &status);
}

/**
 * @brief  发送升级包（0x05）
 *
 * @param  IAP_Data: IAP数据包
 */
static void cmd_SendUpgradePackage_05(udp_peer_t *peer, iap_frame_t *IAP_Data)
{
    // main app 无升级，忽略
    (void)peer;
    (void)IAP_Data;
}

/**
 * @brief  进入恢复模式（0x06）
 *
 * @param  IAP_Data: IAP数据包
 */
static void cmd_EnterRecoveryMode_06(udp_peer_t *peer, iap_frame_t *IAP_Data)
{
    SysInfo_t config_info;
    Load_Config_Info(&config_info);

    // 主卡角色 + 同步当前运行态网络参数到 Sector1
    config_info.role = IAP_ROLE_MASTER;
    memcpy(config_info.net_cfg.ip, AIO_Parameter.AIOIp, sizeof(config_info.net_cfg.ip));
    memcpy(config_info.net_cfg.mask, AIO_Parameter.AIOMask, sizeof(config_info.net_cfg.mask));
    memcpy(config_info.net_cfg.gw, AIO_Parameter.AIOGateway, sizeof(config_info.net_cfg.gw));
    config_info.net_cfg.port = ((uint32_t)AIO_Parameter.AIOPort[0] << 8) | (uint32_t)AIO_Parameter.AIOPort[1];
    Edit_Config_Info(&config_info);

    HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR0, FLAG_FORCE_UPDATE);

    iap_cmd_send_response(peer, IAP_Data->seq, rtn_cmd06, 0, NULL);

    HAL_IWDG_Refresh(&hiwdg);
    osDelay(1000);
    NVIC_SystemReset();
}

/**
 * @brief 重新启动（0x07）
 *
 * @param  IAP_Data: IAP数据包
 */
static void cmd_Restart_07(udp_peer_t *peer, iap_frame_t *IAP_Data)
{
    uint32_t status = iap_status_ok;

    iap_cmd_send_response(peer, IAP_Data->seq, rtn_cmd07, U32_LEN(sizeof(status)), &status);
    HAL_IWDG_Refresh(&hiwdg);

    osDelay(1000);

    NVIC_SystemReset();
}

/**
 * @brief 读取config_info的网络信息写入mainAPP中的储存器
 *
 * @note 适用于38333024控制卡-储存器:w25q256
 */
void Git_info_To_mainAPP(AIO_Parameter_t *param_tmp)
{
    if (param_tmp == NULL)
        return;

    SysInfo_t config_info;
    Load_Config_Info(&config_info);

    memcpy(param_tmp->AIOIp, config_info.net_cfg.ip, 4);
    memcpy(param_tmp->AIOMask, config_info.net_cfg.mask, 4);
    memcpy(param_tmp->AIOGateway, config_info.net_cfg.gw, 4);
    param_tmp->AIOPort[0] = (config_info.net_cfg.port >> 8) & 0xFF;
    param_tmp->AIOPort[1] = config_info.net_cfg.port & 0xFF;
}

/**
 * @brief  获取mainAPP网络信息写入config_info
 *
 * @note 用于mainapp协议修改系统IP信息时，将修改后的信息写入config_info
 */
void Git_mianAPP_To_info(AIO_Parameter_t *param)
{
    if (param == NULL)
        return;

    SysInfo_t config_info;
    Load_Config_Info(&config_info);

    memcpy(config_info.net_cfg.ip, param->AIOIp, 4);
    memcpy(config_info.net_cfg.mask, param->AIOMask, 4);
    memcpy(config_info.net_cfg.gw, param->AIOGateway, 4);
    config_info.net_cfg.port = ((uint32_t)param->AIOPort[0] << 8 | param->AIOPort[1]) & 0xFFFFU;

    Edit_Config_Info(&config_info);
}
