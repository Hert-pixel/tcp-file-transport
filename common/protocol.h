#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>

#define DEFAULT_PORT 8888
#define CHUNK_SIZE   4096
#define MAX_FILENAME 256

/* 应用层消息类型定义 */
typedef enum {
    MSG_FILE_INFO = 1,  /* 文件信息：包含文件名和文件总大小 */
    MSG_START     = 2,  /* 开始传输信号 */
    MSG_DATA      = 3,  /* 文件数据分片 */
    MSG_END       = 4,  /* 结束传输信号 */
    MSG_ACK       = 5,  /* 接收方确认消息 */
    MSG_ERROR     = 6   /* 错误信息 */
} MsgType;

/* 固定长度包头（8 字节），用于解决 TCP 粘包与半包问题 */
typedef struct {
    uint32_t type;      /* 消息类型（网络字节序） */
    uint32_t length;    /* 载荷数据长度（网络字节序） */
} PacketHeader;

/* MSG_FILE_INFO 的载荷结构 */
typedef struct {
    uint64_t file_size;              /* 文件总字节数（网络字节序） */
    char     filename[MAX_FILENAME]; /* 文件名（不含路径） */
} FileInfoPayload;

/* 64 位整数主机/网络字节序转换 */
uint64_t htonll_u64(uint64_t value);
uint64_t ntohll_u64(uint64_t value);

/* 可靠发送/接收指定字节数（循环处理短写/短读与 EINTR） */
ssize_t send_all(int sockfd, const void *buf, size_t len);
ssize_t recv_all(int sockfd, void *buf, size_t len);

/* 封装后的协议数据包收发函数 */
int send_packet(int sockfd, MsgType type, const void *payload, uint32_t length);
int recv_packet_header(int sockfd, MsgType *type, uint32_t *length);

/* 获取本地文件大小，失败返回 -1 */
int64_t get_file_size(const char *filepath);

/* 从路径中提取纯文件名 */
const char *extract_filename(const char *filepath);

#endif /* PROTOCOL_H */
