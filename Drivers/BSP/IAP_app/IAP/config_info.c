#include "config_info.h"

#include "crc.h"
#include "stm32f4xx_hal_flash_ex.h"
#include <string.h>

_Static_assert(sizeof(NetConfig_t) == 16U, "NetConfig_t must be 16 bytes");
_Static_assert(sizeof(FWInfo_t) == 8U, "FWInfo_t must be 8 bytes");
_Static_assert(sizeof(FactoryCfg_t) == 12U, "FactoryCfg_t must be 12 bytes");
_Static_assert(sizeof(SysInfo_t) == 52U, "SysInfo_t must be 52 bytes (V2 layout)");

SysInfo_t *pConfig = (SysInfo_t *)ADDR_CONFIG_SECTOR;

static uint32_t Config_CalcCrc(const SysInfo_t *info)
{
    return HAL_CRC_Calculate(&hcrc, (uint32_t *)info,
                             (sizeof(SysInfo_t) - sizeof(info->config_crc)) / sizeof(uint32_t));
}

static void Config_FillDefaultNet(NetConfig_t *net)
{
    const NetConfig_t default_net = {
        .ip   = {192, 168, 114, 200},
        .mask = {255, 255, 255, 0},
        .gw   = {192, 168, 114, 1},
        .port = 0x2538U,
    };
    *net = default_net;
}

static void Config_FillDefaultFactory(FactoryCfg_t *cfg)
{
    memcpy(cfg->program_code, CONFIG_FACTORY_CODE_DEFAULT, CONFIG_FACTORY_CODE_LEN);
    cfg->max_brightness = CONFIG_FACTORY_MAX_BRIGHTNESS_DEFAULT;
    cfg->reserved       = 0U;
}

static bool Config_ProgramCodeValid(const char code[CONFIG_FACTORY_CODE_LEN])
{
    for (uint32_t i = 0; i < CONFIG_FACTORY_CODE_LEN; i++) {
        const uint8_t ch = (uint8_t)code[i];
        if (ch < 0x21U || ch > 0x7EU)
            return false;
    }
    return true;
}

static void Config_FillDefaults(SysInfo_t *info)
{
    memset(info, 0, sizeof(*info));
    info->magic      = CONFIG_MAGIC;
    info->update_sta = failed;
    Config_FillDefaultNet(&info->net_cfg);
    info->role = IAP_ROLE_MASTER;
    Config_FillDefaultFactory(&info->factory_cfg);
    info->config_crc = Config_CalcCrc(info);
}

/**
 * @brief 判断配置区是否为全空(0xFF)
 */
bool Is_Config_Empty(volatile const SysInfo_t *info)
{
    // 检查魔数和一部分关键内容是否为0xFF
    if (info->magic == 0xFFFFFFFF && info->config_crc == 0xFFFFFFFF) {
        return true;
    }
    return false;
}

bool Is_Config_Integrity(volatile const SysInfo_t *info)
{
    if (info->magic != CONFIG_MAGIC)
        return false;

    uint32_t crc32 = HAL_CRC_Calculate(&hcrc, (uint32_t *)info,
                                       (sizeof(SysInfo_t) - sizeof(info->config_crc)) / sizeof(uint32_t));
    if (info->config_crc != crc32)
        return false;

    return true;
}

/**
 * @brief 读取配置记录；无效/旧版记录仅在内存中按默认值兜底，不主动擦写 Flash
 *
 * @param info 输出配置记录
 */
void Load_Config_Info(SysInfo_t *info)
{
    if (info == NULL)
        return;

    volatile const SysInfo_t *flash_info = (volatile const SysInfo_t *)ADDR_CONFIG_SECTOR;
    if (Is_Config_Integrity(flash_info)) {
        memcpy(info, (const void *)ADDR_CONFIG_SECTOR, sizeof(SysInfo_t));
    } else {
        Config_FillDefaults(info);
    }
}

/**
 * @brief 读取工厂配置，字段无效时回落默认值（不写 Flash）
 *
 * @param cfg 输出工厂配置
 */
void Load_Factory_Info(FactoryCfg_t *cfg)
{
    if (cfg == NULL)
        return;

    SysInfo_t info;
    Load_Config_Info(&info);
    *cfg = info.factory_cfg;

    if (!Config_ProgramCodeValid(cfg->program_code))
        memcpy(cfg->program_code, CONFIG_FACTORY_CODE_DEFAULT, CONFIG_FACTORY_CODE_LEN);
    if (cfg->max_brightness > 7U)
        cfg->max_brightness = CONFIG_FACTORY_MAX_BRIGHTNESS_DEFAULT;
    cfg->reserved = 0U;
}

/**
 * @brief 更新工厂配置并写入 Sector1，保留其他配置字段
 *
 * @param cfg 工厂配置
 * @return true=已落盘或内容未变化，false=参数非法或 Flash 写入失败
 */
bool Edit_Factory_Info(const FactoryCfg_t *cfg)
{
    if (cfg == NULL || cfg->max_brightness > 7U ||
        !Config_ProgramCodeValid(cfg->program_code))
        return false;

    FactoryCfg_t want = *cfg;
    want.reserved     = 0U;

    volatile const SysInfo_t *flash_info = (volatile const SysInfo_t *)ADDR_CONFIG_SECTOR;
    SysInfo_t info;
    if (Is_Config_Integrity(flash_info)) {
        memcpy(&info, (const void *)ADDR_CONFIG_SECTOR, sizeof(SysInfo_t));
        if (memcmp(&info.factory_cfg, &want, sizeof(FactoryCfg_t)) == 0)
            return true;
    } else {
        Config_FillDefaults(&info);
    }

    info.factory_cfg = want;
    return Edit_Config_Info(&info) == HAL_OK;
}

/**
 * @brief 初始化config info并写入flash
 *
 * @param info config info结构体
 */
void Init_Config_Info(SysInfo_t *info)
{
    Config_FillDefaults(info);

    // 擦除config info所在扇区并将数据写入
    EraseConfigInfo();
    WriteConfigInfo(info);
}

/**
 * @brief 修改config info并写入flash
 *
 * @param info config info结构体
 * @return HAL_StatusTypeDef 操作结果
 */
HAL_StatusTypeDef Edit_Config_Info(SysInfo_t *info)
{
    if (info == NULL)
        return HAL_ERROR;

    info->magic = CONFIG_MAGIC;

    // 计算config info的crc校验值
    info->config_crc = Config_CalcCrc(info);

    // 擦除config info所在扇区并将数据写入
    HAL_StatusTypeDef status = EraseConfigInfo();
    if (status == HAL_OK)
        status = WriteConfigInfo(info);
    return status;
}

/**
 * @brief 擦除flash中的config info
 *
 * @return HAL_StatusTypeDef 操作结果
 */
HAL_StatusTypeDef EraseConfigInfo(void)
{
    HAL_StatusTypeDef status               = HAL_ERROR;
    uint32_t SectorError                   = 0;
    FLASH_EraseInitTypeDef EraseInitStruct = {0};

    HAL_FLASH_Unlock(); // 解锁flash
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR | FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);

    EraseInitStruct.TypeErase    = FLASH_TYPEERASE_SECTORS;
    EraseInitStruct.VoltageRange = FLASH_VOLTAGE_RANGE_3; // 电压范围2.7V~3.6V
    EraseInitStruct.Sector       = FLASH_SECTOR_1;        // 配置记录位于 Sector1
    EraseInitStruct.NbSectors    = 1;
    if (EraseInitStruct.Sector != FLASH_SECTOR_11) {      // 防止地址越界
        status = HAL_FLASHEx_Erase(&EraseInitStruct, &SectorError);
    }

    HAL_FLASH_Lock();
    return status;
}

/**
 * @brief 将config info写入flash
 *
 * @param info config info结构体
 * @return HAL_StatusTypeDef 操作结果
 */
HAL_StatusTypeDef WriteConfigInfo(SysInfo_t *info)
{
    HAL_StatusTypeDef status = HAL_ERROR;

    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR | FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);

    // 按word将config info写入flash
    for (uint32_t i = 0; i < sizeof(SysInfo_t) / 4; i++)
    {
        status = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, ADDR_CONFIG_SECTOR + i * 4, ((uint32_t *)info)[i]);

        if (status != HAL_OK)
        {
            break; // 写入出错，退出
        }
    }

    HAL_FLASH_Lock();
    return status;
}
