#include "protocol.h"

#include <arpa/inet.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>

uint64_t htonll_u64(uint64_t value) {
    uint32_t high = htonl((uint32_t)(value >> 32));
    uint32_t low  = htonl((uint32_t)(value & 0xFFFFFFFFULL));
    return ((uint64_t)low << 32) | high;
}

uint64_t ntohll_u64(uint64_t value) {
    uint32_t high = ntohl((uint32_t)(value >> 32));
    uint32_t low  = ntohl((uint32_t)(value & 0xFFFFFFFFULL));
    return ((uint64_t)low << 32) | high;
}

ssize_t send_all(int sockfd, const void *buf, size_t len) {
    const uint8_t *ptr = (const uint8_t *)buf;
    size_t total = 0;

    while (total < len) {
        ssize_t n = send(sockfd, ptr + total, len - total, 0);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (n == 0) {
            return (ssize_t)total;
        }
        total += (size_t)n;
    }
    return (ssize_t)total;
}

ssize_t recv_all(int sockfd, void *buf, size_t len) {
    uint8_t *ptr = (uint8_t *)buf;
    size_t total = 0;

    while (total < len) {
        ssize_t n = recv(sockfd, ptr + total, len - total, 0);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (n == 0) {
            /* 对端关闭连接 */
            return (ssize_t)total;
        }
        total += (size_t)n;
    }
    return (ssize_t)total;
}

int send_packet(int sockfd, MsgType type, const void *payload, uint32_t length) {
    PacketHeader header;
    header.type   = htonl((uint32_t)type);
    header.length = htonl(length);

    if (send_all(sockfd, &header, sizeof(header)) != (ssize_t)sizeof(header)) {
        return -1;
    }
    if (length > 0 && payload != NULL) {
        if (send_all(sockfd, payload, length) != (ssize_t)length) {
            return -1;
        }
    }
    return 0;
}

int recv_packet_header(int sockfd, MsgType *type, uint32_t *length) {
    PacketHeader header;
    ssize_t n = recv_all(sockfd, &header, sizeof(header));
    if (n != (ssize_t)sizeof(header)) {
        return -1;
    }
    *type   = (MsgType)ntohl(header.type);
    *length = ntohl(header.length);
    return 0;
}

int64_t get_file_size(const char *filepath) {
    struct stat st;
    if (stat(filepath, &st) != 0) {
        return -1;
    }
    return (int64_t)st.st_size;
}

const char *extract_filename(const char *filepath) {
    const char *slash = strrchr(filepath, '/');
    if (slash != NULL) {
        return slash + 1;
    }
    return filepath;
}
