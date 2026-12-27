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

static int send_file_to_client(int client_fd, const char *filepath) {
    int64_t file_size = get_file_size(filepath);
    if (file_size < 0) {
        const char *err = "服务器无法获取文件大小";
        perror("stat");
        send_packet(client_fd, MSG_ERROR, err, (uint32_t)strlen(err) + 1);
        return -1;
    }

    FILE *fp = fopen(filepath, "rb");
    if (fp == NULL) {
        const char *err = "服务器无法打开文件";
        perror("fopen");
        send_packet(client_fd, MSG_ERROR, err, (uint32_t)strlen(err) + 1);
        return -1;
    }

    /* 1. 发送文件元信息（文件名 + 文件大小） */
    FileInfoPayload info;
    memset(&info, 0, sizeof(info));
    info.file_size = htonll_u64((uint64_t)file_size);
    snprintf(info.filename, sizeof(info.filename), "%s", extract_filename(filepath));

    if (send_packet(client_fd, MSG_FILE_INFO, &info, sizeof(info)) != 0) {
        fprintf(stderr, "[Server] 发送 MSG_FILE_INFO 失败\n");
        fclose(fp);
        return -1;
    }
    printf("[Server] 已发送文件信息: filename=%s, size=%lld 字节\n",
           info.filename, (long long)file_size);

    /* 2. 发送开始传输信号 */
    if (send_packet(client_fd, MSG_START, NULL, 0) != 0) {
        fprintf(stderr, "[Server] 发送 MSG_START 失败\n");
        fclose(fp);
        return -1;
    }
    printf("[Server] 发送开始传输信号 (MSG_START)...\n");

    /* 3. 分片读取并发送文件数据 */
    uint8_t buffer[CHUNK_SIZE];
    uint64_t total_sent = 0;
    size_t nread = 0;

    while ((nread = fread(buffer, 1, sizeof(buffer), fp)) > 0) {
        if (send_packet(client_fd, MSG_DATA, buffer, (uint32_t)nread) != 0) {
            fprintf(stderr, "[Server] 发送数据分片失败\n");
            fclose(fp);
            return -1;
        }
        total_sent += nread;
    }

    if (ferror(fp)) {
        fprintf(stderr, "[Server] 读取本地文件出错\n");
        fclose(fp);
        return -1;
    }
    fclose(fp);

    /* 4. 发送结束传输信号 */
    if (send_packet(client_fd, MSG_END, NULL, 0) != 0) {
        fprintf(stderr, "[Server] 发送 MSG_END 失败\n");
        return -1;
    }
    printf("[Server] 文件数据发送完毕，共发送 %llu 字节，已发送 MSG_END\n",
           (unsigned long long)total_sent);

    /* 5. 等待客户端确认结果 */
    MsgType ack_type;
    uint32_t ack_len = 0;
    if (recv_packet_header(client_fd, &ack_type, &ack_len) == 0 && ack_type == MSG_ACK) {
        char ack_msg[256] = {0};
        if (ack_len > 0 && ack_len < sizeof(ack_msg)) {
            if (recv_all(client_fd, ack_msg, ack_len) == (ssize_t)ack_len) {
                printf("[Server] 收到客户端确认: %s\n", ack_msg);
            }
        }
    }

    return 0;
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "用法: %s <待发送文件路径> [端口号，默认 %d]\n", argv[0], DEFAULT_PORT);
        return EXIT_FAILURE;
    }

    const char *filepath = argv[1];
    int port = (argc >= 3) ? atoi(argv[2]) : DEFAULT_PORT;

    if (get_file_size(filepath) < 0) {
        perror("待发送文件不存在或不可读");
        return EXIT_FAILURE;
    }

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

    printf("[Server] 文件下载服务器已启动，监听端口 %d，提供文件: %s\n", port, filepath);
    printf("[Server] 等待客户端连接（按 Ctrl+C 退出）...\n");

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

        send_file_to_client(client_fd, filepath);

        close(client_fd);
        printf("[Server] 已断开客户端连接\n");
    }

    close(listen_fd);
    printf("[Server] 服务器已关闭\n");
    return EXIT_SUCCESS;
}
