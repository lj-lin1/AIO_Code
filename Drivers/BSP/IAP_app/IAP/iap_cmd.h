#pragma once

#include "main.h"
#include "lwip.h"

#include "iap.h"
#include "udp_app.h"
#include "config_info.h"
#include "net_manager.h"

#define FLAG_FORCE_UPDATE      (uint32_t)(0x0000DEADU)
#define FIRMWARE_MAX_FRAME_NUM (768U)
#define FLASH_SECTOR_SIZE      (0x20000U)

#define FIRMWARE_MAXLEN        (FIRMWARE_MAX_FRAME_NUM * 256U)
#define BITMAP_SIZE            (FIRMWARE_MAX_FRAME_NUM / 8)

// V2 远程升级协议参数
#define IAP_HOST_CMD_BASE   (0x00004B00U)
#define IAP_CMD_TABLE_SIZE  (8U)
#define IAP_HANDSHAKE_MAGIC (0x0d000721U)
#define IAP_MODE_MAIN_APP   (0U)
#define IAP_MODE_RECOVERY   (1U)
#define IAP_MODE_UNKNOWN    (2U)
#define IAP_UPDATE_UNKNOWN  (3U)
#define IAP_HW_ID           (0x03833024U)
#define IAP_CAPS            (0x00000002U)

typedef enum {
    rtn_cmd00 = (uint32_t)0x0000b400U,
    rtn_cmd01 = (uint32_t)0x0000b401U,
    rtn_cmd02 = (uint32_t)0x0000b402U,
    rtn_cmd03 = (uint32_t)0x0000b403U,
    rtn_cmd04 = (uint32_t)0x0000b404U,
    rtn_cmd05 = (uint32_t)0x0000b405U,
    rtn_cmd06 = (uint32_t)0x0000b406U,
    rtn_cmd07 = (uint32_t)0x0000b407U,
    rtn_cmd20 = (uint32_t)0x0000b420U,
    rtn_cmd21 = (uint32_t)0x0000b421U,
    rtn_cmd22 = (uint32_t)0x0000b422U,
    rtn_cmd23 = (uint32_t)0x0000b423U,
    rtn_cmd24 = (uint32_t)0x0000b424U,
    rtn_cmd25 = (uint32_t)0x0000b425U,
} rtn_cmd_t;

typedef enum {
    iap_status_ok      = 0U,
    iap_status_fail    = 1U,
    iap_status_busy    = 2U,
    iap_status_invalid = 3U,
} iap_status_t;

typedef struct {
    ip4_addr_t ip;
    ip4_addr_t mask;
    ip4_addr_t gw;
    uint16_t port;
} iap_ipconfig_t;

typedef void (*iap_cmd_handler_fn_t)(udp_peer_t *, iap_frame_t *);
extern const iap_cmd_handler_fn_t g_iap_cmd_table[];

void iap_cmd_send_response(udp_peer_t *peer, uint32_t seq, uint32_t rtn_cmd,
                           uint32_t len, uint32_t *data);

void Git_info_To_mainAPP(AIO_Parameter_t *param_tmp);
void Git_mianAPP_To_info(AIO_Parameter_t *param);
