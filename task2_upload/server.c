#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "protocol.h"

static volatile sig_atomic_t g_running = 1;

static void handle_sigint(int sig) {
    (void)sig;
    g_running = 0;
}

static int receive_file_from_client(int client_fd, const char *save_dir) {
    MsgType type;
    uint32_t length = 0;

    /* 1. 接收客户端发来的文件元信息 (MSG_FILE_INFO) */
    if (recv_packet_header(client_fd, &type, &length) != 0) {
        fprintf(stderr, "[Server] 接收文件信息包头失败\n");
        return -1;
    }

    if (type != MSG_FILE_INFO || length != sizeof(FileInfoPayload)) {
        fprintf(stderr, "[Server] 协议错误：期望 MSG_FILE_INFO，收到 type=%d, len=%u\n",
                type, length);
        return -1;
    }

    FileInfoPayload info;
    if (recv_all(client_fd, &info, sizeof(info)) != (ssize_t)sizeof(info)) {
        fprintf(stderr, "[Server] 接收 FileInfoPayload 失败\n");
        return -1;
    }

    uint64_t expected_size = ntohll_u64(info.file_size);
    info.filename[MAX_FILENAME - 1] = '\0';

    char save_path[512];
    snprintf(save_path, sizeof(save_path), "%s/uploaded_%s",
             save_dir, extract_filename(info.filename));

    printf("[Server] 收到上传文件信息: filename=%s, expected_size=%llu 字节\n",
           info.filename, (unsigned long long)expected_size);
    printf("[Server] 将保存至: %s\n", save_path);

    /* 2. 接收开始传输信号 (MSG_START) */
    if (recv_packet_header(client_fd, &type, &length) != 0 || type != MSG_START) {
        fprintf(stderr, "[Server] 未收到正确的 MSG_START 信号\n");
        return -1;
    }
    printf("[Server] 收到开始传输信号 (MSG_START)，开始接收文件数据...\n");

    FILE *fp = fopen(save_path, "wb");
    if (fp == NULL) {
        const char *err = "服务器创建目标文件失败";
        perror("fopen");
        send_packet(client_fd, MSG_ERROR, err, (uint32_t)strlen(err) + 1);
        return -1;
    }

    /* 3. 循环接收文件数据分片 (MSG_DATA)，直到收到 MSG_END */
    uint8_t buffer[CHUNK_SIZE];
    uint64_t received_bytes = 0;
    int finished = 0;

    while (!finished) {
        if (recv_packet_header(client_fd, &type, &length) != 0) {
            fprintf(stderr, "[Server] 接收数据包头中断\n");
            break;
        }

        if (type == MSG_DATA) {
            uint32_t remaining = length;
            while (remaining > 0) {
                uint32_t chunk = (remaining > CHUNK_SIZE) ? CHUNK_SIZE : remaining;
                ssize_t n = recv_all(client_fd, buffer, chunk);
                if (n != (ssize_t)chunk) {
                    fprintf(stderr, "[Server] 接收文件数据中断\n");
                    fclose(fp);
                    return -1;
                }
                if (fwrite(buffer, 1, (size_t)n, fp) != (size_t)n) {
                    perror("fwrite");
                    fclose(fp);
                    return -1;
                }
                received_bytes += (uint64_t)n;
                remaining -= chunk;
            }
        } else if (type == MSG_END) {
            printf("[Server] 收到结束传输信号 (MSG_END)\n");
            finished = 1;
        } else {
            fprintf(stderr, "[Server] 收到未知消息类型: %d\n", type);
            break;
        }
    }

    fclose(fp);

    /* 4. 根据接收字节数校验完整性并回复 MSG_ACK */
    printf("[Server] 传输统计: 期望接收 %llu 字节，实际接收 %llu 字节\n",
           (unsigned long long)expected_size, (unsigned long long)received_bytes);

    if (finished && received_bytes == expected_size) {
        const char *ok_msg = "服务器接收文件完整，校验通过";
        printf("[Server] 校验结果: %s\n", ok_msg);
        send_packet(client_fd, MSG_ACK, ok_msg, (uint32_t)strlen(ok_msg) + 1);
        return 0;
    } else {
        const char *fail_msg = "服务器接收文件不完整，校验失败";
        fprintf(stderr, "[Server] 校验结果: %s\n", fail_msg);
        send_packet(client_fd, MSG_ACK, fail_msg, (uint32_t)strlen(fail_msg) + 1);
        return -1;
    }
}

int main(int argc, char *argv[]) {
    int port = (argc >= 2) ? atoi(argv[1]) : DEFAULT_PORT;
    const char *save_dir = (argc >= 3) ? argv[2] : ".";

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0; /* 不设置 SA_RESTART，使 SIGINT 可中断阻塞的 accept() */
    sigaction(SIGINT, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);

    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }

    int opt = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family      = AF_INET;
    server_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    server_addr.sin_port        = htons((uint16_t)port);

    if (bind(listen_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("bind");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    if (listen(listen_fd, 5) < 0) {
        perror("listen");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    printf("[Server] 文件上传服务器已启动，监听端口 %d，保存目录: %s\n", port, save_dir);
    printf("[Server] 等待客户端上传文件（按 Ctrl+C 退出）...\n");

    while (g_running) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int client_fd = accept(listen_fd, (struct sockaddr *)&client_addr, &client_len);
        if (client_fd < 0) {
            if (!g_running) {
                break;
            }
            perror("accept");
            continue;
        }

        char client_ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, sizeof(client_ip));
        printf("\n[Server] 客户端已连接: %s:%d\n", client_ip, ntohs(client_addr.sin_port));

        receive_file_from_client(client_fd, save_dir);

        close(client_fd);
        printf("[Server] 已断开客户端连接\n");
    }

    close(listen_fd);
    printf("[Server] 服务器已关闭\n");
    return EXIT_SUCCESS;
}
