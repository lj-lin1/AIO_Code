#pragma once

#include "main.h"
#include "iap_cmd.h"

#define IAP_TEST_CMD_BASE  (0x20U)
#define IAP_TEST_CMD_COUNT (6U) // 0x20~0x25

void iap_test_cmd_dispatch(udp_peer_t *peer, iap_frame_t *IAP_Data);
