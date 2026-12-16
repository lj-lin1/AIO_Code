#ifndef TCP_CLIENT_CMD
#define TCP_CLIENT_CMD

#include "stdbool.h"
#include "stdint.h"
#include "Motor.h"
#include "main.h"

#define LAMP PDout(14)
#define HS   PDout(15)

void motor_Response(MoStatus_t status);

/* 监控上报 */
typedef struct __attribute__((packed)) {
    uint8_t devtype;      // 设备类型
    uint8_t devindex;     // 设备序号
    uint8_t devstatus;    // 设备可用状态(正常-00H，异常-01H)
    uint8_t errcode;      // 错误码
    uint8_t devnowstatus; // 当前状态(正常-00H，异常-01H)
    uint8_t factoryid[2]; // 厂家ID
    uint8_t Modelid[2];   // 型号ID
    uint8_t daybcd[4];    // 生产日期
    uint8_t version;      // 软件版本
    uint8_t memoryused;   // 内存使用
    uint8_t temperature;  // 温度
    uint8_t userlen;      // 用户数据长度(此为0X00，无用户数据)
} deviceInfo_0CH_t;

/*设备运行状态:
栏杆机状态，00H-落杆，01H-抬杆
车辆检测器状态，00H-无车，01H-有车
车牌自动识别状态，00H-关闭，01H-开启
RSU 路侧单元状态，00H-关闭，01H-开启
信息显示屏状态，00H-关闭，01H-开启
通行灯状态，00H-红灯，01H-绿灯
雾灯状态，00H-关闭，01H-开启
雨棚信号灯状态，00H-红灯，01H-绿灯
报警器状态，00H-停止报警，01H-开始报警
LED 情报板状态，00H-关闭，01H-开启
*/

typedef struct __attribute__((packed)) {
    uint8_t cmd;                  // 命令
    uint32_t uinxtime;            // 时间戳
    uint8_t LaneHex[5];           // 车道编号
    uint8_t CertificationInfo[8]; // 认证信息
    uint8_t Reserved[2];          // 保留
    uint32_t RunningTime;         // 运行时间
    uint8_t RunningStatus;        // 运行状态(正常-00H，异常-01H)
    uint8_t ConnectStatus;        // 连接状态(正常-00H，异常-01H)
    uint8_t DeviceNum;            // 设备编号
    deviceInfo_0CH_t Dev[AIO_DEVICE_NUM];
} Cmd_0CH_t;

typedef struct __attribute__((packed)) {
    uint8_t cmd;                  // 命令
    uint32_t uinxtime;            // 时间戳
    uint8_t LaneHex[5];           // 车道编号
    uint8_t CertificationInfo[8]; // 认证信息
    uint8_t Reserved[2];          // 保留
    uint8_t DeviceNum;            // 设备编号
    uint8_t Dev[];                // 设备信息
} Cmd_C0H_t;

/* 设备验证 */
typedef struct __attribute__((packed)) {
    uint8_t cmd;                    // 命令
    uint32_t uinxtime;              // 时间戳
    uint8_t LaneHex[5];             // 车道编号
    uint8_t CertificationInfo[8];   // 认证信息
    uint8_t Reserved[2];            // 保留
    uint8_t DeviceNum;              // 设备编号
    uint8_t Dev[AIO_DEVICE_NUM][2]; // 设备信息
} Cmd_0EH_t;

typedef struct __attribute__((packed)) {
    uint8_t cmd;                  // 命令
    uint32_t uinxtime;            // 时间戳
    uint8_t LaneHex[5];           // 车道编号
    uint8_t CertificationInfo[8]; // 认证信息
    uint8_t Reserved[2];          // 保留
    uint8_t ErrorCode;            // 状态码，00H表示成功，其他表示失败
} Cmd_E0H_t;

/* 设备初始化 */
typedef struct __attribute__((packed)) {
    uint8_t cmd;                  // 命令
    uint32_t uinxtime;            // 时间戳
    uint8_t LaneHex[5];           // 车道编号
    uint8_t CertificationInfo[8]; // 认证信息
    uint8_t Reserved[2];          // 保留
    uint8_t DeviceNum;            // 设备编号
    uint8_t Dev[];                // 设备信息
} Cmd_1AH_t;

typedef struct __attribute__((packed)) {
    uint8_t devtype;      // 设备类型
    uint8_t devindex;     // 设备序号
    uint8_t devstatus;    // 设备可用状态(正常-00H，异常-01H)
    uint8_t version[2];   // 软件版本(默认0X0000)
    uint8_t firmware[2];  // 固件版本(默认0X0000)
    uint8_t Agreement[2]; // 协议版本(默认0X0000)
    uint8_t userlen;      // 用户数据长度(此为0X00，无用户数据)
} deviceInfo_A1H_t;

typedef struct __attribute__((packed)) {
    uint8_t cmd;                  // 命令
    uint32_t uinxtime;            // 时间戳
    uint8_t LaneHex[5];           // 车道编号
    uint8_t CertificationInfo[8]; // 认证信息
    uint8_t Reserved[2];          // 保留
    uint8_t DeviceNum;            // 设备编号
    deviceInfo_A1H_t Dev[];       // 设备信息
} Cmd_A1H_t;

/* 设备控制指令 */
typedef struct __attribute__((packed)) {
    uint8_t cmd;                  // 命令
    uint64_t uinxtime;            // 时间戳
    uint8_t LaneHex[5];           // 车道编号
    uint8_t CertificationInfo[8]; // 认证信息
    uint8_t Reserved[2];          // 保留
    uint8_t DeviceNum;            // 设备编号
    uint8_t Ctrl[];               // 设备控制信息
} Cmd_1BH_t;

typedef struct __attribute__((packed)) {
    uint8_t cmd;                  // 命令
    uint64_t uinxtime;            // 时间戳
    uint8_t LaneHex[5];           // 车道编号
    uint8_t CertificationInfo[8]; // 认证信息
    uint8_t Reserved[2];          // 保留
    uint8_t DeviceNum;            // 设备编号
    uint8_t Ctrl[];               // 设备控制信息回复
} Cmd_B1H_t;

//+++++++++++++详细设备控制指令++++++++++++++//(控制与回复的指令号相同)
/* E4:栏杆机 */
// 控制(01H)
typedef struct __attribute__((packed)) {
    uint16_t len;       // 数据长度
    uint8_t devtype;    // 设备类型
    uint8_t devindex;   // 设备序号
    uint8_t devfunc;    // 命令
    uint8_t warmstatus; // 00H-落杆，01H-抬杆，02H-长抬
} _E4_01H_t;

typedef struct __attribute__((packed)) { // 栏杆机需要在控制完成后返回数据
    uint16_t len;                        // 数据长度
    uint8_t devtype;                     // 设备类型
    uint8_t devindex;                    // 设备序号
    uint8_t devfunc;                     // 命令
    uint8_t ctlstatus;                   // 控制结果(00H-成功，01H-失败)
    uint64_t uinxtime1;                  // 收到通知时间
    uint64_t uinxtime2;                  // 控制完成时间
} _E4_10H_t;

// 上报(02H)
typedef struct __attribute__((packed)) {
    uint16_t len;      // 数据长度
    uint8_t devtype;   // 设备类型
    uint8_t devindex;  // 设备序号
    uint8_t devfunc;   // 命令
    uint8_t barstatus; // 00H-落杆到位，01H-抬杆到位
} _E4_02H_t;

typedef struct __attribute__((packed)) {
    uint16_t len;       // 数据长度
    uint8_t devtype;    // 设备类型
    uint8_t devindex;   // 设备序号
    uint8_t devfunc;    // 命令
    uint8_t recvstatus; // 00H-接收成功，01H-接收失败
} _E4_20H_t;

/* E6:信息显示屏 */
// 显示(01H)
typedef struct __attribute__((packed)) {
    uint16_t len;      // 数据长度
    uint8_t devtype;   // 设备类型
    uint8_t devindex;  // 设备序号
    uint8_t devfunc;   // 命令
    uint8_t fontcolor; // 字体颜色(00H-白，01H-绿，02H-红，03H-黄)
    uint8_t fontsize;  // 字体大小(00H-默认大小)
    uint8_t fontline;  // 显示行数(00H-全屏显示)
    uint8_t keeptime;  // 持续时间(00H-永久,其他-秒)
    uint8_t text[];    // 显示内容("_"换行)
} _E6_01H_t;

typedef struct __attribute__((packed)) {
    uint16_t len;      // 数据长度
    uint8_t devtype;   // 设备类型
    uint8_t devindex;  // 设备序号
    uint8_t devfunc;   // 命令
    uint8_t ctlstatus; // 控制结果(00H-成功，01H-失败)
} _E6_10H_t;

// 清屏(02H)
typedef struct __attribute__((packed)) {
    uint16_t len;     // 数据长度
    uint8_t devtype;  // 设备类型
    uint8_t devindex; // 设备序号
    uint8_t devfunc;  // 命令
    uint8_t clartype; // 清屏类型(00H-全屏清屏，01H-全红，02H-全绿，03H-全黄)
} _E6_02H_t;

typedef struct __attribute__((packed)) {
    uint16_t len;      // 数据长度
    uint8_t devtype;   // 设备类型
    uint8_t devindex;  // 设备序号
    uint8_t devfunc;   // 命令
    uint8_t ctlstatus; // 控制结果(00H-成功，01H-失败)
} _E6_20H_t;

/* E7:通行信号灯 */
// 控制(01H)
typedef struct __attribute__((packed)) {
    uint16_t len;     // 数据长度
    uint8_t devtype;  // 设备类型
    uint8_t devindex; // 设备序号
    uint8_t devfunc;  // 命令
    uint8_t color;    // 01H-绿灯，02H-红灯，03H-黄灯
} _E7_01H_t;

typedef struct __attribute__((packed)) {
    uint16_t len;      // 数据长度
    uint8_t devtype;   // 设备类型
    uint8_t devindex;  // 设备序号
    uint8_t devfunc;   // 命令
    uint8_t ctlstatus; // 控制结果(00H-成功，01H-失败)
} _E7_10H_t;

/* E8:报警器 */
// 控制(01H)
typedef struct __attribute__((packed)) {
    uint16_t len;     // 数据长度
    uint8_t devtype;  // 设备类型
    uint8_t devindex; // 设备序号
    uint8_t devfunc;  // 命令
    uint8_t status;   // 00H-关闭，01H-开启
    uint8_t workmode; // 工作模式:00H-持续报警，01H~FFH-持续报警频率
    uint8_t keeptime; // 持续时长:00H-持续报警，01H~FFH-报警时长(秒)
} _E8_01H_t;

typedef struct __attribute__((packed)) {
    uint16_t len;      // 数据长度
    uint8_t devtype;   // 设备类型
    uint8_t devindex;  // 设备序号
    uint8_t devfunc;   // 命令
    uint8_t ctlstatus; // 控制结果(00H-成功，01H-失败)
} _E8_10H_t;

/* F4:语音播报 */
// 控制(01H)
typedef struct __attribute__((packed)) {
    uint16_t len;     // 数据长度
    uint8_t devtype;  // 设备类型
    uint8_t devindex; // 设备序号
    uint8_t devfunc;  // 命令
    uint8_t ctype;    // 控制类型(00H-文本，01H-语音序列)
    uint16_t textlen; // 文本长度
    uint8_t text[];   // 播报内容
} _F4_01H_t;

typedef struct __attribute__((packed)) {
    uint16_t len;      // 数据长度
    uint8_t devtype;   // 设备类型
    uint8_t devindex;  // 设备序号
    uint8_t devfunc;   // 命令
    uint8_t ctlstatus; // 控制结果(00H-成功，01H-失败)
} _F4_10H_t;

void Open_OEH(void);
void Close_OEH(void);

void Close_OCH(void);
void Open_OCH(void);

#endif // !TCP_CLIENT_CMD
