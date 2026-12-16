#pragma once

#include "main.h"

// 地址与常量定义
#define ADDR_CONFIG_SECTOR 0x08004000
#define ADDR_RECOVERY_APP  0x08008000
#define ADDR_MAIN_APP      0x08040000

// V2 配置记录魔数（0x00 查询握手魔数仍为 0x0d000721）
#define CONFIG_MAGIC                          0x0d000721U

#define CONFIG_FACTORY_CODE_LEN               (10U)
#define CONFIG_FACTORY_CODE_DEFAULT           "0000000000"
#define CONFIG_FACTORY_MAX_BRIGHTNESS_DEFAULT (7U)

// 网络配置
__attribute__((aligned(4))) typedef struct {
    uint8_t ip[4];
    uint8_t mask[4];
    uint8_t gw[4];
    uint32_t port;
} NetConfig_t;

// main app信息（V2 不再保存版本字符串，固件身份由 size + crc32 表示）
__attribute__((aligned(4))) typedef struct {
    uint32_t size;  // Main App的字节长度
    uint32_t crc32; // Main App的CRC32值
} FWInfo_t;

// 工厂配置（布局 v2 新增，共 12 字节）
__attribute__((aligned(4))) typedef struct {
    char program_code[CONFIG_FACTORY_CODE_LEN]; // 10 个可见 ASCII 字符
    uint8_t max_brightness;                     // 最大亮度 0~7
    uint8_t reserved;                           // 对齐保留，固定为 0
} FactoryCfg_t;

// 应该定义在0x08004000（V2 布局，总长 52 字节）
__attribute__((aligned(4))) typedef struct {
    uint32_t magic;           // 魔数，判断配置区是否有效
    uint32_t update_sta;      // 升级状态机
    FWInfo_t app_info;        // main_app状态
    NetConfig_t net_cfg;      // 网络配置
    uint32_t role;            // 卡角色：0=主卡，1=从卡
    FactoryCfg_t factory_cfg; // 工厂配置
    uint32_t config_crc;      // 本结构体自身的校验
} SysInfo_t;

// 升级状态机
typedef enum {
    updated  = 0,
    updating = 1,
    failed   = 2,
} UpdateSta_t;

// 卡角色
typedef enum {
    IAP_ROLE_MASTER = 0,
    IAP_ROLE_SLAVE  = 1,
} Role_t;

bool Is_Config_Empty(volatile const SysInfo_t *info);
bool Is_Config_Integrity(volatile const SysInfo_t *info);
void Load_Config_Info(SysInfo_t *info);
void Load_Factory_Info(FactoryCfg_t *cfg);
bool Edit_Factory_Info(const FactoryCfg_t *cfg);
void Init_Config_Info(SysInfo_t *info);
HAL_StatusTypeDef Edit_Config_Info(SysInfo_t *info);
HAL_StatusTypeDef EraseConfigInfo(void);
HAL_StatusTypeDef WriteConfigInfo(SysInfo_t *info);
