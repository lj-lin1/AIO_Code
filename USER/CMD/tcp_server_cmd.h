#ifndef TCP_SERVER_CMD_H
#define TCP_SERVER_CMD_H

#include "stdbool.h"
#include "stdint.h"
#include "main.h"

typedef struct __attribute__((packed)) {
    uint8_t STX[2];     // 帧头
    uint8_t VER;        // 版本号
    uint8_t SEQ;        // 帧序列号
    uint32_t LEN;       // 数据长度
    uint8_t DATA_CRC[]; // 数据+校验
} LEIS_CMD_t;

/* IP参数配置 */
typedef struct __attribute__((packed)) {
    uint8_t cmd;              // 命令
    uint32_t uinxtime;        // 时间戳
    AIO_Parameter_t aio_para; // 设备参数
} Cmd_0AH_t;

typedef struct __attribute__((packed)) {
    uint8_t cmd;                  // 命令
    uint32_t uinxtime;            // 时间戳
    uint8_t LaneHex[5];           // 车道编号
    uint8_t CertificationInfo[8]; // 认证信息
    uint8_t Reserved[2];          // 保留
    uint8_t ErrorCode;            // 状态码，00H表示成功，其他表示失败
} Cmd_A0H_t;

/* 设备参数配置 */
typedef struct __attribute__((packed)) {
    uint8_t cmd;                  // 命令
    uint32_t uinxtime;            // 时间戳
    uint8_t LaneHex[5];           // 车道编号
    uint8_t CertificationInfo[8]; // 认证信息
    uint8_t Reserved[2];          // 保留
    uint8_t DeviceNum;            // 设备功能模块数量

    // uint8_t Device_E4;      // 栏杆机
    // uint8_t DeviceIndex_E4; // 栏杆机序号
    // uint8_t FiterTime_E4;   // 栏杆机滤波时间
    // uint8_t User_E4[10];    // 栏杆机用户预留

    // uint8_t Device_E6;      // 信息显示屏
    // uint8_t DeviceIndex_E6; // 信息显示屏序号
    // uint8_t FontLine_E6;    // 信息显示屏配置(设置显示行数：01H~06H，00H-自适应)
    // uint8_t User_E6[10];    // 信息显示屏用户预留

    // uint8_t Device_E7;      // 通信灯
    // uint8_t DeviceIndex_E7; // 通信灯序号
    // uint8_t User_E7[2];     // 通信灯用户预留

    // uint8_t Device_E8;      // 报警灯
    // uint8_t DeviceIndex_E8; // 报警灯序号
    // uint8_t User_E8[2];     // 报警灯用户预留
    uint8_t Dev[]; // 设备信息
} Cmd_0BH_t;

typedef struct __attribute__((packed)) {
    uint8_t cmd;                  // 命令
    uint32_t uinxtime;            // 时间戳
    uint8_t LaneHex[5];           // 车道编号
    uint8_t CertificationInfo[8]; // 认证信息
    uint8_t Reserved[2];          // 保留
    uint8_t ErrorCode;            // 状态码，00H表示成功，其他表示失败
} Cmd_B0H_t;

/* 设备重启(初始化成默认) */
typedef struct __attribute__((packed)) {
    uint8_t cmd;                  // 命令
    uint32_t uinxtime;            // 时间戳
    uint8_t LaneHex[5];           // 车道编号
    uint8_t CertificationInfo[8]; // 认证信息
    uint8_t Reserved[2];          // 保留
    uint8_t DeviceNum;            // 设备功能模块数量
    uint8_t Dev[];                // 设备信息
} Cmd_0DH_t;

typedef struct __attribute__((packed)) {
    uint8_t cmd;                  // 命令
    uint32_t uinxtime;            // 时间戳
    uint8_t LaneHex[5];           // 车道编号
    uint8_t CertificationInfo[8]; // 认证信息
    uint8_t Reserved[2];          // 保留
    uint8_t ErrorCode;            // 状态码，00H表示成功，其他表示失败
} Cmd_D0H_t;

/* 设备IP信息采集 */
typedef struct __attribute__((packed)) {
    uint8_t cmd;                  // 命令
    uint32_t uinxtime;            // 时间戳
    uint8_t LaneHex[5];           // 车道编号
    uint8_t CertificationInfo[8]; // 认证信息
    uint8_t Reserved[2];          // 保留
} Cmd_1DH_t;

typedef struct __attribute__((packed)) {
    uint8_t cmd;                  // 命令
    uint32_t uinxtime;            // 时间戳
    uint8_t LaneHex[5];           // 车道HEX 编码
    uint8_t Certificationinfo[8]; // 设备验证信息
    uint8_t Reserved1[2];         // 保留
    uint8_t ErrorCode;            // 状态码，00H表示成功，其他表示失败
    uint8_t ServerIP1[4];         // 外场控制服务端IP(TCP)
    uint8_t ServerPort1[2];       // 外场控制服务端端口(TCP)
    uint8_t ServerIP2[4];         // 系统升级服务端IP(UDP)
    uint8_t ServerPort2[2];       // 系统升级服务端端口(UDP)
    uint8_t ServerIP3[4];         // 保留
    uint8_t ServerPort3[2];       // 保留
    uint8_t MQTTIp[4];            // MQTT服务IP地址
    uint8_t MQTTPort[2];          // MQTT服务端口
    uint8_t MQTTUser[10];         // MQTT用户名
    uint8_t MQTTPass[10];         // MQTT密码
    uint8_t MQTTQos;              // MQTT Qos(预留)
    uint8_t NtpIp[4];             // 对时服务器IP
    uint8_t AIOIp[4];             // 设备IP
    uint8_t AIOPort[2];           // 设备端口
    uint8_t AIOGateway[4];        // 设备网关
    uint8_t AIOMask[4];           // 设备子网掩码
    uint8_t Reserved2[2];         // 保留
} Cmd_D1H_t;

/* 设备信息采集 */
typedef struct __attribute__((packed)) {
    uint8_t cmd;                  // 命令
    uint32_t uinxtime;            // 时间戳
    uint8_t LaneHex[5];           // 车道编号
    uint8_t CertificationInfo[8]; // 认证信息
    uint8_t Reserved[2];          // 保留
} Cmd_1EH_t;

typedef struct __attribute__((packed)) {
    uint8_t cmd;                  // 命令
    uint32_t uinxtime;            // 时间戳
    uint8_t LaneHex[5];           // 车道编号
    uint8_t CertificationInfo[8]; // 认证信息
    uint8_t Reserved[2];          // 保留
    uint8_t DeviceNum;            // 设备功能模块数量
    uint8_t Dev[];                // 设备信息
} Cmd_E1H_t;

#endif