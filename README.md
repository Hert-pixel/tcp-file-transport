# 基于 TCP 的文件传输系统（下载与上传）

本工程为《计算机系统能力综合实训》实验项目，使用 C 语言在 Linux 环境下基于 POSIX Socket API 实现 TCP 文件传输，支持：

- **任务 1（文件下载）**：服务器端向客户端发送文件，客户端接收并校验完整性。
- **任务 2（文件上传）**：客户端向服务器端发送文件，服务器端接收保存并校验完整性。

## 目录结构

```text
tcp-file-transfer/
├── common/
│   ├── protocol.h          # 自定义应用层传输协议与辅助函数声明
│   └── protocol.c          # 可靠收发（send_all/recv_all）与协议封包实现
├── task1_download/
│   ├── server.c            # 任务1：文件下载服务器
│   └── client.c            # 任务1：文件下载客户端
├── task2_upload/
│   ├── server.c            # 任务2：文件上传服务器
│   └── client.c            # 任务2：文件上传客户端
├── Makefile                # 工程编译脚本
├── test.sh                 # 自动化端到端测试脚本（文本/二进制/空文件 + SHA256 校验）
├── REPORT.md               # 实训报告模板（已填充核心内容）
└── README.md               # 项目说明文档
```

## 编译与清理

在 Linux 终端（或 WSL Ubuntu）中执行：

```bash
make        # 编译任务1和任务2的全部可执行文件至 bin/
make task1  # 仅编译任务1
make task2  # 仅编译任务2
make clean  # 清理编译产物
```

## 运行示例

### 任务 1：TCP 文件下载（Server -> Client）

终端 1（启动服务端）：

```bash
./bin/download_server test_data/sample.txt 8888
```

终端 2（启动客户端下载并校验）：

```bash
./bin/download_client 127.0.0.1 8888 downloaded_sample.txt
diff test_data/sample.txt downloaded_sample.txt && sha256sum test_data/sample.txt downloaded_sample.txt
```

### 任务 2：TCP 文件上传（Client -> Server）

终端 1（启动服务端）：

```bash
./bin/upload_server 8889 .
```

终端 2（启动客户端上传并校验）：

```bash
./bin/upload_client 127.0.0.1 test_data/sample.txt 8889
diff test_data/sample.txt uploaded_sample.txt && sha256sum test_data/sample.txt uploaded_sample.txt
```

### 一键自动化测试

```bash
bash test.sh
```
