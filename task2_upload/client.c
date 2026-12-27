#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "protocol.h"

int main(int argc, char *argv[]) {
    if (argc < 3) {
        fprintf(stderr, "用法: %s <服务器IP> <待上传文件路径> [端口号，默认 %d]\n",
                argv[0], DEFAULT_PORT);
        return EXIT_FAILURE;
    }

    const char *server_ip = argv[1];
    const char *filepath  = argv[2];
    int port = (argc >= 4) ? atoi(argv[3]) : DEFAULT_PORT;

    int64_t file_size = get_file_size(filepath);
    if (file_size < 0) {
        perror("待上传文件不存在或不可读");
        return EXIT_FAILURE;
    }

    FILE *fp = fopen(filepath, "rb");
    if (fp == NULL) {
        perror("fopen");
        return EXIT_FAILURE;
    }

    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        perror("socket");
        fclose(fp);
        return EXIT_FAILURE;
    }

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port   = htons((uint16_t)port);
    if (inet_pton(AF_INET, server_ip, &server_addr.sin_addr) <= 0) {
        fprintf(stderr, "[Client] 无效的服务器 IP 地址: %s\n", server_ip);
        fclose(fp);
        close(sockfd);
        return EXIT_FAILURE;
    }

    if (connect(sockfd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("connect");
        fclose(fp);
        close(sockfd);
        return EXIT_FAILURE;
    }
    printf("[Client] 已连接到服务器 %s:%d\n", server_ip, port);

    /* 1. 发送文件元信息 (MSG_FILE_INFO) */
    FileInfoPayload info;
    memset(&info, 0, sizeof(info));
    info.file_size = htonll_u64((uint64_t)file_size);
    snprintf(info.filename, sizeof(info.filename), "%s", extract_filename(filepath));

    if (send_packet(sockfd, MSG_FILE_INFO, &info, sizeof(info)) != 0) {
        fprintf(stderr, "[Client] 发送 MSG_FILE_INFO 失败\n");
        fclose(fp);
        close(sockfd);
        return EXIT_FAILURE;
    }
    printf("[Client] 已发送文件信息: filename=%s, size=%lld 字节\n",
           info.filename, (long long)file_size);

    /* 2. 发送开始传输信号 (MSG_START) */
    if (send_packet(sockfd, MSG_START, NULL, 0) != 0) {
        fprintf(stderr, "[Client] 发送 MSG_START 失败\n");
        fclose(fp);
        close(sockfd);
        return EXIT_FAILURE;
    }
    printf("[Client] 发送开始传输信号 (MSG_START)...\n");

    /* 3. 分片读取并发送文件数据 (MSG_DATA) */
    uint8_t buffer[CHUNK_SIZE];
    uint64_t total_sent = 0;
    size_t nread = 0;

    while ((nread = fread(buffer, 1, sizeof(buffer), fp)) > 0) {
        if (send_packet(sockfd, MSG_DATA, buffer, (uint32_t)nread) != 0) {
            fprintf(stderr, "[Client] 发送数据分片失败\n");
            fclose(fp);
            close(sockfd);
            return EXIT_FAILURE;
        }
        total_sent += nread;
    }

    if (ferror(fp)) {
        fprintf(stderr, "[Client] 读取本地文件出错\n");
        fclose(fp);
        close(sockfd);
        return EXIT_FAILURE;
    }
    fclose(fp);

    /* 4. 发送结束传输信号 (MSG_END) */
    if (send_packet(sockfd, MSG_END, NULL, 0) != 0) {
        fprintf(stderr, "[Client] 发送 MSG_END 失败\n");
        close(sockfd);
        return EXIT_FAILURE;
    }
    printf("[Client] 文件数据发送完毕，共发送 %llu 字节，已发送 MSG_END\n",
           (unsigned long long)total_sent);

    /* 5. 等待服务器校验确认 (MSG_ACK) */
    MsgType ack_type;
    uint32_t ack_len = 0;
    if (recv_packet_header(sockfd, &ack_type, &ack_len) == 0 && ack_type == MSG_ACK) {
        char ack_msg[256] = {0};
        if (ack_len > 0 && ack_len < sizeof(ack_msg)) {
            if (recv_all(sockfd, ack_msg, ack_len) == (ssize_t)ack_len) {
                printf("[Client] 收到服务器确认: %s\n", ack_msg);
            }
        }
    } else {
        fprintf(stderr, "[Client] 未收到服务器确认消息\n");
        close(sockfd);
        return EXIT_FAILURE;
    }

    close(sockfd);
    return EXIT_SUCCESS;
}
