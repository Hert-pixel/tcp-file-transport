#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "protocol.h"

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "用法: %s <服务器IP> [端口号，默认 %d] [保存路径，可选]\n",
                argv[0], DEFAULT_PORT);
        return EXIT_FAILURE;
    }

    const char *server_ip = argv[1];
    int port = (argc >= 3) ? atoi(argv[2]) : DEFAULT_PORT;
    const char *custom_output = (argc >= 4) ? argv[3] : NULL;

    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port   = htons((uint16_t)port);
    if (inet_pton(AF_INET, server_ip, &server_addr.sin_addr) <= 0) {
        fprintf(stderr, "[Client] 无效的服务器 IP 地址: %s\n", server_ip);
        close(sockfd);
        return EXIT_FAILURE;
    }

    if (connect(sockfd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("connect");
        close(sockfd);
        return EXIT_FAILURE;
    }
    printf("[Client] 已连接到服务器 %s:%d\n", server_ip, port);

    /* 1. 接收文件元信息 (MSG_FILE_INFO) */
    MsgType type;
    uint32_t length = 0;
    if (recv_packet_header(sockfd, &type, &length) != 0) {
        fprintf(stderr, "[Client] 接收文件信息包头失败\n");
        close(sockfd);
        return EXIT_FAILURE;
    }

    if (type == MSG_ERROR) {
        char err_buf[256] = {0};
        uint32_t to_read = (length < sizeof(err_buf) - 1) ? length : (sizeof(err_buf) - 1);
        recv_all(sockfd, err_buf, to_read);
        fprintf(stderr, "[Client] 服务器返回错误: %s\n", err_buf);
        close(sockfd);
        return EXIT_FAILURE;
    }

    if (type != MSG_FILE_INFO || length != sizeof(FileInfoPayload)) {
        fprintf(stderr, "[Client] 协议错误：期望 MSG_FILE_INFO，收到 type=%d, len=%u\n",
                type, length);
        close(sockfd);
        return EXIT_FAILURE;
    }

    FileInfoPayload info;
    if (recv_all(sockfd, &info, sizeof(info)) != (ssize_t)sizeof(info)) {
        fprintf(stderr, "[Client] 接收 FileInfoPayload 失败\n");
        close(sockfd);
        return EXIT_FAILURE;
    }

    uint64_t expected_size = ntohll_u64(info.file_size);
    info.filename[MAX_FILENAME - 1] = '\0';

    char save_path[512];
    if (custom_output != NULL) {
        snprintf(save_path, sizeof(save_path), "%s", custom_output);
    } else {
        snprintf(save_path, sizeof(save_path), "received_%s", info.filename);
    }

    printf("[Client] 收到文件信息: filename=%s, expected_size=%llu 字节\n",
           info.filename, (unsigned long long)expected_size);
    printf("[Client] 将保存至: %s\n", save_path);

    /* 2. 接收开始传输信号 (MSG_START) */
    if (recv_packet_header(sockfd, &type, &length) != 0 || type != MSG_START) {
        fprintf(stderr, "[Client] 未收到正确的 MSG_START 信号\n");
        close(sockfd);
        return EXIT_FAILURE;
    }
    printf("[Client] 收到开始传输信号 (MSG_START)，开始接收文件数据...\n");

    FILE *fp = fopen(save_path, "wb");
    if (fp == NULL) {
        perror("fopen");
        close(sockfd);
        return EXIT_FAILURE;
    }

    /* 3. 循环接收文件数据分片 (MSG_DATA)，直到收到 MSG_END */
    uint8_t buffer[CHUNK_SIZE];
    uint64_t received_bytes = 0;
    int finished = 0;

    while (!finished) {
        if (recv_packet_header(sockfd, &type, &length) != 0) {
            fprintf(stderr, "[Client] 接收数据包头中断\n");
            break;
        }

        if (type == MSG_DATA) {
            uint32_t remaining = length;
            while (remaining > 0) {
                uint32_t chunk = (remaining > CHUNK_SIZE) ? CHUNK_SIZE : remaining;
                ssize_t n = recv_all(sockfd, buffer, chunk);
                if (n != (ssize_t)chunk) {
                    fprintf(stderr, "[Client] 接收文件数据中断\n");
                    fclose(fp);
                    close(sockfd);
                    return EXIT_FAILURE;
                }
                if (fwrite(buffer, 1, (size_t)n, fp) != (size_t)n) {
                    perror("fwrite");
                    fclose(fp);
                    close(sockfd);
                    return EXIT_FAILURE;
                }
                received_bytes += (uint64_t)n;
                remaining -= chunk;
            }
        } else if (type == MSG_END) {
            printf("[Client] 收到结束传输信号 (MSG_END)\n");
            finished = 1;
        } else {
            fprintf(stderr, "[Client] 收到未知消息类型: %d\n", type);
            break;
        }
    }

    fclose(fp);

    /* 4. 校验文件完整性并向服务器回复 MSG_ACK */
    printf("[Client] 传输统计: 期望接收 %llu 字节，实际接收 %llu 字节\n",
           (unsigned long long)expected_size, (unsigned long long)received_bytes);

    if (finished && received_bytes == expected_size) {
        const char *ok_msg = "文件接收完整，校验通过";
        printf("[Client] 校验结果: %s\n", ok_msg);
        send_packet(sockfd, MSG_ACK, ok_msg, (uint32_t)strlen(ok_msg) + 1);
        close(sockfd);
        return EXIT_SUCCESS;
    } else {
        const char *fail_msg = "文件接收不完整，校验失败";
        fprintf(stderr, "[Client] 校验结果: %s\n", fail_msg);
        send_packet(sockfd, MSG_ACK, fail_msg, (uint32_t)strlen(fail_msg) + 1);
        close(sockfd);
        return EXIT_FAILURE;
    }
}
