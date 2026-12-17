#include "iap_test_cmd.h"

#include "config_info.h"
#include "display.h"
#include "hub75.h"
#include "key.h"
#include "w25qxx.h"

#include <string.h>

static void test_cmd_20(udp_peer_t *peer, iap_frame_t *IAP_Data);
static void test_cmd_21(udp_peer_t *peer, iap_frame_t *IAP_Data);
static void test_cmd_22(udp_peer_t *peer, iap_frame_t *IAP_Data);
static void test_cmd_23(udp_peer_t *peer, iap_frame_t *IAP_Data);
static void test_cmd_24(udp_peer_t *peer, iap_frame_t *IAP_Data);
static void test_cmd_25(udp_peer_t *peer, iap_frame_t *IAP_Data);

static const iap_cmd_handler_fn_t s_test_cmd_table[IAP_TEST_CMD_COUNT] = {
    test_cmd_20,
    test_cmd_21,
    test_cmd_22,
    test_cmd_23,
    test_cmd_24,
    test_cmd_25,
};

/**
 * @brief 获取当前实际生效亮度
 */
static uint8_t test_current_light(void)
{
    uint8_t max_level = light_max_level;
    uint8_t level = light_level;

    if (max_level > 7U)
        max_level = 7U;
    if (level > max_level)
        level = max_level;
    if (level > 7U)
        level = 7U;

    return level;
}

/**
 * @brief 写入 W25QXX _Func 记录并回读校验
 */
static bool test_func_store(const _Func *cfg)
{
    if (cfg == NULL)
        return false;

    W25Q256_WriteAutoErase(W25QXXFUNC, (uint8_t *)cfg, sizeof(_Func));

    _Func check = {0};
    W25Q256_Read(W25QXXFUNC, (uint8_t *)&check, sizeof(_Func));

    if (memcmp(check.FuncFlag, cfg->FuncFlag, sizeof(cfg->FuncFlag)) != 0)
        return false;
    if (check.ft_size != cfg->ft_size || check.ft_type != cfg->ft_type ||
        check.ft_light != cfg->ft_light || check.ft_max_light != cfg->ft_max_light)
        return false;

    return true;
}

static bool test_program_code_valid(const char code[CONFIG_FACTORY_CODE_LEN])
{
    for (uint32_t i = 0; i < CONFIG_FACTORY_CODE_LEN; i++)
    {
        const uint8_t ch = (uint8_t)code[i];
        if (ch < 0x21U || ch > 0x7EU)
            return false;
    }
    return true;
}

/**
 * @brief 触发 TEST 键（0x20）
 */
static void test_cmd_20(udp_peer_t *peer, iap_frame_t *IAP_Data)
{
    FactoryTest_InjectKey();
    iap_cmd_send_response(peer, IAP_Data->seq, rtn_cmd20, 0U, NULL);
}

/**
 * @brief 设置当前亮度（0x21）
 */
static void test_cmd_21(udp_peer_t *peer, iap_frame_t *IAP_Data)
{
    uint32_t ReData[2] = {0};
    uint32_t status = iap_status_invalid;
    uint8_t effective = test_current_light();

    if (IAP_Data->len == 2U)
    {
        uint32_t mode = IAP_Data->data_crc[0];
        uint32_t level = IAP_Data->data_crc[1];

        if (mode == 0U && level <= 7U)
        {
            uint8_t max_level = (light_max_level > 7U) ? 7U : (uint8_t)light_max_level;
            uint8_t actual = (level > max_level) ? max_level : (uint8_t)level;

            _Func new_func = func;
            new_func.ft_light = actual;

            if (test_func_store(&new_func))
            {
                func = new_func;
                light_level = actual;
                key_light_count = actual;
                status = iap_status_ok;
                effective = actual;
            }
            else
            {
                status = iap_status_fail;
                effective = test_current_light();
            }
        }
        else if (mode == 1U)
        {
            // 本机无自动亮度/光感，mode=1 返回不支持并回当前实际亮度
            status = iap_status_invalid;
        }
    }

    ReData[0] = status;
    ReData[1] = effective;
    iap_cmd_send_response(peer, IAP_Data->seq, rtn_cmd21, 2U, ReData);
}

/**
 * @brief 设置最大亮度（0x22）
 */
static void test_cmd_22(udp_peer_t *peer, iap_frame_t *IAP_Data)
{
    uint32_t ReData[2] = {0};
    uint32_t status = iap_status_invalid;
    uint8_t effective = test_current_light();

    if (IAP_Data->len == 1U && IAP_Data->data_crc[0] <= 7U)
    {
        uint8_t new_max = (uint8_t)IAP_Data->data_crc[0];
        uint8_t new_light = (light_level > new_max) ? new_max : light_level;

        FactoryCfg_t old_cfg;
        Load_Factory_Info(&old_cfg);

        FactoryCfg_t new_cfg = old_cfg;
        new_cfg.max_brightness = new_max;

        _Func new_func = func;
        new_func.ft_max_light = new_max;
        if (new_light != light_level)
            new_func.ft_light = new_light;

        bool cfg_ok = Edit_Factory_Info(&new_cfg);
        bool func_ok = false;
        if (cfg_ok)
        {
            func_ok = test_func_store(&new_func);
            if (!func_ok)
                (void)Edit_Factory_Info(&old_cfg);
        }

        if (cfg_ok && func_ok)
        {
            func = new_func;
            light_max_level = new_max;
            light_level = new_light;
            key_light_count = new_light;
            status = iap_status_ok;
            effective = new_light;
        }
        else
        {
            status = iap_status_fail;
            effective = test_current_light();
        }
    }

    ReData[0] = status;
    ReData[1] = effective;
    iap_cmd_send_response(peer, IAP_Data->seq, rtn_cmd22, 2U, ReData);
}

/**
 * @brief 设置工厂测试模式（0x23）
 */
static void test_cmd_23(udp_peer_t *peer, iap_frame_t *IAP_Data)
{
    uint32_t status = iap_status_invalid;

    if (IAP_Data->len == 2U)
    {
        uint32_t mode = IAP_Data->data_crc[0];
        uint32_t param = IAP_Data->data_crc[1];

        if (mode == 0U && param == 0U)
        {
            FactoryTest_Exit();
            status = iap_status_ok;
        }
        else if (mode == 1U && param <= 7U)
        {
            FactoryTest_SetColor((uint8_t)param);
            status = iap_status_ok;
        }
        else if (mode == 2U && param == 0U)
        {
            FactoryTest_SetAging();
            status = iap_status_ok;
        }
    }

    iap_cmd_send_response(peer, IAP_Data->seq, rtn_cmd23, 1U, &status);
}

/**
 * @brief 写入程序编码（0x24）
 */
static void test_cmd_24(udp_peer_t *peer, iap_frame_t *IAP_Data)
{
    uint32_t status = iap_status_invalid;

    if (IAP_Data->len == 3U)
    {
        char code[CONFIG_FACTORY_CODE_LEN];
        uint32_t w0 = IAP_Data->data_crc[0];
        uint32_t w1 = IAP_Data->data_crc[1];
        uint32_t w2 = IAP_Data->data_crc[2];

        code[0] = (char)((w0 >> 24) & 0xFFU);
        code[1] = (char)((w0 >> 16) & 0xFFU);
        code[2] = (char)((w0 >> 8) & 0xFFU);
        code[3] = (char)(w0 & 0xFFU);
        code[4] = (char)((w1 >> 24) & 0xFFU);
        code[5] = (char)((w1 >> 16) & 0xFFU);
        code[6] = (char)((w1 >> 8) & 0xFFU);
        code[7] = (char)(w1 & 0xFFU);
        code[8] = (char)((w2 >> 24) & 0xFFU);
        code[9] = (char)((w2 >> 16) & 0xFFU);

        if ((w2 & 0xFFFFU) == 0U && test_program_code_valid(code))
        {
            FactoryCfg_t cfg;
            Load_Factory_Info(&cfg);
            memcpy(cfg.program_code, code, CONFIG_FACTORY_CODE_LEN);
            cfg.reserved = 0U;

            status = Edit_Factory_Info(&cfg) ? iap_status_ok : iap_status_fail;
        }
    }

    iap_cmd_send_response(peer, IAP_Data->seq, rtn_cmd24, 1U, &status);
}

/**
 * @brief 读取程序编码（0x25）
 */
static void test_cmd_25(udp_peer_t *peer, iap_frame_t *IAP_Data)
{
    uint32_t ReData[4] = {0};
    uint32_t status = iap_status_ok;

    if (IAP_Data->len != 0U)
    {
        status = iap_status_invalid;
    }
    else
    {
        FactoryCfg_t cfg;
        Load_Factory_Info(&cfg);
        const uint8_t *code = (const uint8_t *)cfg.program_code;

        ReData[1] = ((uint32_t)code[0] << 24) | ((uint32_t)code[1] << 16) |
                    ((uint32_t)code[2] << 8) | (uint32_t)code[3];
        ReData[2] = ((uint32_t)code[4] << 24) | ((uint32_t)code[5] << 16) |
                    ((uint32_t)code[6] << 8) | (uint32_t)code[7];
        ReData[3] = ((uint32_t)code[8] << 24) | ((uint32_t)code[9] << 16);
    }

    ReData[0] = status;
    iap_cmd_send_response(peer, IAP_Data->seq, rtn_cmd25, 4U, ReData);
}

void iap_test_cmd_dispatch(udp_peer_t *peer, iap_frame_t *IAP_Data)
{
    if (peer == NULL || IAP_Data == NULL)
        return;

    uint32_t fn = IAP_Data->cmd & 0xFFU;
    if (fn < IAP_TEST_CMD_BASE)
        return;

    uint32_t index = fn - IAP_TEST_CMD_BASE;
    if (index >= IAP_TEST_CMD_COUNT)
        return;

    s_test_cmd_table[index](peer, IAP_Data);
}
