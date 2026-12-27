## ![img](https://cnchen2000.oss-cn-shanghai.aliyuncs.com/img/logo.png)      大数据计算机系统能力综合实训报告📝

| 专业                   | 学号       | 姓名       |
| :--------------------- | ---------- | ---------- |
| 数据科学与大数据技术   | （请填写） | （请填写） |
| **课程名称**           |            | **完成日期** |
| 计算机系统能力综合实训 |            | 2026.12.31 |



[TOC]

### 一 实训目标

- 掌握 VS Code、Git 和 GitHub 的基本使用；
- 掌握使用 Makefile 进行工程编译的方法；
- 掌握使用 Markdown 撰写技术文档的方法；
- 掌握 Linux 下基于 TCP 的 Socket 网络编程及文件 I/O 结合开发方法。

### 二 实训要求

- 个人独立完成，积极动手编程；
- 鼓励与同学交流，但不能抄袭源码；
- 能完成实训说明文档的各个步骤并撰写此实训报告；
- 能演示实训过程并阐述功能的主要代码模块；
- 实训报告突出自己的**想法**、**做法**、**心得体会**。

### 三 实训环境

- 开发与文档工具：VS Code、Git（`2.54.0`）、GitHub、Typora / Markdown；
- 操作系统与编译器：Ubuntu 26.04.1 LTS（WSL2 / Linux 服务器，请按实际演示环境核对）、GCC `15.2.0`、GNU Make `4.4.1`；
- 主要参考资料：《UNIX 网络编程（卷1）》、Linux `man 2 socket/bind/listen/accept/connect/send/recv` 手册及课程实训说明文档。

### 四 实训内容

本实训采用模块化工程结构，将公共的应用层传输协议封装在 `common/protocol.h` 与 `common/protocol.c` 中，任务 1（下载）与任务 2（上传）分别置于 `task1_download/` 和 `task2_upload/` 目录，由顶层 `Makefile` 统一编译管理。

#### 1 TCP 通信实现文件传输

##### 任务1 结合文件拷贝和 TCP 网络编程案例，编写服务器端和客户端程序实现文件传输。客户端连接服务器后，服务器向客户端发送文件（下载），并验证接收文件是否正确

- 任务描述

  结合本地文件读写（`fopen`/`fread`/`fwrite`）与 Linux TCP Socket 编程，实现服务器端向客户端传输文件（下载）。服务器在客户端连接后依次发送文件大小与文件名、开始传输信号、文件数据分片和结束传输信号；客户端按协议接收并落盘，最终对比期望大小与实际接收字节数，验证文件完整性。

- 实现步骤

  1. **设计自定义应用层协议**：定义 8 字节固定包头 `PacketHeader`（消息类型 `type` + 载荷长度 `length`，均采用网络字节序）和消息类型枚举（`MSG_FILE_INFO`、`MSG_START`、`MSG_DATA`、`MSG_END`、`MSG_ACK`、`MSG_ERROR`），解决 TCP 字节流粘包与半包问题；
  2. **封装可靠收发函数**：实现 `send_all()` 和 `recv_all()`，循环处理短读/短写以及 `EINTR` 中断；
  3. **编写下载服务端 (`task1_download/server.c`)**：创建监听套接字、设置 `SO_REUSEADDR`、`bind`、`listen`、`accept`，通过 `stat()` 获取文件大小并按 `MSG_FILE_INFO -> MSG_START -> MSG_DATA(4KB 分片循环) -> MSG_END` 顺序发送，最后等待客户端 `MSG_ACK`；
  4. **编写下载客户端 (`task1_download/client.c`)**：连接服务端，解析 `MSG_FILE_INFO` 得到 `expected_size` 和文件名，收到 `MSG_START` 后创建目标文件并循环写入 `MSG_DATA`，收到 `MSG_END` 后比对 `received_bytes == expected_size` 并回发 `MSG_ACK`。

- 实现方法

  **自定义协议与字节序处理（`common/protocol.h`）**：

  TCP 是面向字节流的协议，直接 `send`/`recv` 文件数据无法区分控制信息与文件内容边界。因此本实验采用 **TLV（Type-Length-Value）封包格式**：每条消息先发 8 字节定长头（4 字节 `type` + 4 字节 `length`），再发 `length` 字节载荷。针对 64 位 `file_size`，编写 `htonll_u64`/`ntohll_u64` 保证跨主机字节序一致。

  ```c
  typedef enum {
      MSG_FILE_INFO = 1,  /* 文件信息：包含文件名和文件总大小 */
      MSG_START     = 2,  /* 开始传输信号 */
      MSG_DATA      = 3,  /* 文件数据分片 */
      MSG_END       = 4,  /* 结束传输信号 */
      MSG_ACK       = 5,  /* 接收方确认消息 */
      MSG_ERROR     = 6   /* 错误信息 */
  } MsgType;

  typedef struct {
      uint32_t type;      /* 消息类型（网络字节序） */
      uint32_t length;    /* 载荷数据长度（网络字节序） */
  } PacketHeader;

  typedef struct {
      uint64_t file_size;              /* 文件总字节数（网络字节序） */
      char     filename[MAX_FILENAME]; /* 文件名（不含路径） */
  } FileInfoPayload;
  ```

  **核心代码（服务端发送流程 `task1_download/server.c` 与客户端接收校验 `task1_download/client.c`）**：

  ```c
  /* 服务端：发送元信息 -> 开始信号 -> 分片数据 -> 结束信号 */
  FileInfoPayload info;
  memset(&info, 0, sizeof(info));
  info.file_size = htonll_u64((uint64_t)file_size);
  snprintf(info.filename, sizeof(info.filename), "%s", extract_filename(filepath));

  send_packet(client_fd, MSG_FILE_INFO, &info, sizeof(info));
  send_packet(client_fd, MSG_START, NULL, 0);

  uint8_t buffer[CHUNK_SIZE];
  size_t nread = 0;
  while ((nread = fread(buffer, 1, sizeof(buffer), fp)) > 0) {
      send_packet(client_fd, MSG_DATA, buffer, (uint32_t)nread);
  }
  send_packet(client_fd, MSG_END, NULL, 0);
  ```

  ```c
  /* 客户端：按协议接收并校验完整性 */
  while (!finished) {
      recv_packet_header(sockfd, &type, &length);
      if (type == MSG_DATA) {
          /* 循环使用 recv_all 读满 length 字节并 fwrite 写入文件，累计 received_bytes */
      } else if (type == MSG_END) {
          finished = 1;
      }
  }
  if (finished && received_bytes == expected_size) {
      send_packet(sockfd, MSG_ACK, "文件接收完整，校验通过", ...);
  }
  ```

- 测试说明

  设计三类测试样例验证通用性与边界情况：
  1. 含中英文的文本文件 `sample.txt`（102 字节）；
  2. 随机二进制文件 `random_1mb.bin`（1,048,576 字节，256 个 4KB 分片）；
  3. 0 字节空文件 `empty.txt`（验证边界条件）。

  通过程序内置字节数校验及 Linux `cmp`、`sha256sum` 命令验证，三类文件均完全一致：

  ```text
  --- 下载测试: sample.txt ---
  [Client] 已连接到服务器 127.0.0.1:9001
  [Client] 收到文件信息: filename=sample.txt, expected_size=102 字节
  [Client] 收到开始传输信号 (MSG_START)，开始接收文件数据...
  [Client] 收到结束传输信号 (MSG_END)
  [Client] 传输统计: 期望接收 102 字节，实际接收 102 字节
  [Client] 校验结果: 文件接收完整，校验通过
  [PASS] cmp 一致性校验通过: sample.txt
  ef4dc6be2bd7983bd4d75e0db6738a8c00ea329833646600fda49bd61ddf8d0a  test_data/sample.txt
  ef4dc6be2bd7983bd4d75e0db6738a8c00ea329833646600fda49bd61ddf8d0a  test_data/out_task1/downloaded_sample.txt
  ```

  > （正式提交前请在此处粘贴你在 Linux 终端运行 `./bin/download_server` 与 `./bin/download_client` 及 `sha256sum` 的真实截图）

- 实现过程

  通过 `git log --oneline --graph` 查看任务 1 提交记录：
  - `85e469c`：`feat: 初始化工程结构、Makefile 与自定义 TCP 文件传输协议`
  - `28bbe68`：`feat(task1): 实现基于 TCP 协议的服务器向客户端文件下载与完整性校验`

  > （正式提交前请在此处粘贴 GitHub / VS Code Git Graph 的提交时间线截图）

##### 任务2 修改任务1的 TCP 文件传输程序，改成客户端向服务器端传输文件（上传）

- 任务描述

  在任务 1 的基础上，保持相同的自定义应用层协议 `common/protocol.{h,c}`，反转数据流方向：由客户端主动读取本地文件并发送元信息、开始信号、数据分片和结束信号，服务器端接收数据、创建本地目标文件保存并校验字节数完整性。

- 实现步骤

  1. 服务器端（`task2_upload/server.c`）监听端口并等待客户端连接，接受指定保存目录参数；
  2. 客户端（`task2_upload/client.c`）检查并打开本地待上传文件，连接服务器后发送 `MSG_FILE_INFO`、`MSG_START`、循环 `MSG_DATA` 及 `MSG_END`；
  3. 服务器端解析 `MSG_FILE_INFO` 获取文件名和期望大小，创建目标文件并循环接收 `MSG_DATA` 写入磁盘；
  4. 服务器端在收到 `MSG_END` 后比对 `received_bytes == expected_size`，向客户端返回 `MSG_ACK` 确认结果。

- 实现方法

  **对比任务 1 的核心改动**：

  由于网络建连角色（Server 仍负责 `bind/listen/accept`，Client 仍负责 `connect`）与数据传输角色解耦，任务 2 仅需将任务 1 中的“发送逻辑”和“接收逻辑”在两端互换，底层 `send_packet` / `recv_packet_header` / `send_all` / `recv_all` 100% 复用：

  | 模块 | 任务 1（下载） | 任务 2（上传） |
  | :--- | :--- | :--- |
  | 建连角色 | Server 监听，Client 连接 | Server 监听，Client 连接（不变） |
  | 数据发送方 | Server（`fread` + `MSG_DATA`） | Client（`fread` + `MSG_DATA`） |
  | 数据接收与校验方 | Client（`fwrite` + 校验 + `MSG_ACK`） | Server（`fwrite` + 校验 + `MSG_ACK`） |

  核心代码（`task2_upload/server.c` 接收并校验）：

  ```c
  /* 服务端接收上传文件并校验 */
  recv_packet_header(client_fd, &type, &length); /* MSG_FILE_INFO */
  recv_all(client_fd, &info, sizeof(info));
  uint64_t expected_size = ntohll_u64(info.file_size);

  recv_packet_header(client_fd, &type, &length); /* MSG_START */
  FILE *fp = fopen(save_path, "wb");
  while (!finished) {
      recv_packet_header(client_fd, &type, &length);
      if (type == MSG_DATA) {
          /* 接收 length 字节并写入 fp，累加 received_bytes */
      } else if (type == MSG_END) {
          finished = 1;
      }
  }
  fclose(fp);
  /* 校验 received_bytes == expected_size 并发送 MSG_ACK */
  ```

- 测试说明

  同样使用 `sample.txt`（102 B）、`random_1mb.bin`（1 MB）和 `empty.txt`（0 B）连续上传至同一运行中的 `upload_server`，结果全部校验通过：

  ```text
  --- 上传测试: random_1mb.bin ---
  [Client] 已连接到服务器 127.0.0.1:9002
  [Client] 已发送文件信息: filename=random_1mb.bin, size=1048576 字节
  [Client] 发送开始传输信号 (MSG_START)...
  [Client] 文件数据发送完毕，共发送 1048576 字节，已发送 MSG_END
  [Client] 收到服务器确认: 服务器接收文件完整，校验通过
  [PASS] cmp 一致性校验通过: random_1mb.bin
  72b51c2225fcdec511fb9f9d00288bf66444d7b9eaa499a85bc721dfbea1a170  test_data/random_1mb.bin
  72b51c2225fcdec511fb9f9d00288bf66444d7b9eaa499a85bc721dfbea1a170  test_data/out_task2/uploaded_random_1mb.bin
  ```

  > （正式提交前请在此处粘贴你在 Linux 终端运行 `./bin/upload_server` 与 `./bin/upload_client` 及 `sha256sum` 的真实截图）

- 实现过程

  通过 `git log` 查看任务 2 提交记录：
  - `2e98d86`：`feat(task2): 修改传输方向实现客户端向服务器端文件上传与校验`
  - 后续优化提交：`fix: 使用 sigaction 修复 SIGINT 优雅退出并补充自动化测试与文档`

  > （正式提交前请在此处粘贴 GitHub / VS Code Git Graph 的提交时间线截图）

### 五 实训心得

1. **深刻理解了 TCP 字节流特性与粘包/半包问题**：起初如果直接调用一次 `send()` 和 `recv()`，在传输大文件（如 1MB 二进制文件）时很容易出现单次 `recv()` 返回字节数小于预期的情况，导致协议头与文件数据错位。通过设计固定 8 字节包头（`type + length`）并封装循环读写的 `send_all()` / `recv_all()`，彻底解决了粘包与半包问题，也能正确处理 0 字节空文件与二进制文件。
2. **排查并解决了 Linux 下 `signal()` 导致 `accept()` 无法被 `SIGINT` 中断的问题**：最初使用 `signal(SIGINT, handle_sigint)` 捕获 `Ctrl+C`，但在测试脚本发送 `SIGINT` 时发现服务端进程仍阻塞在 `accept()` 不退出。查阅手册后定位到 glibc 的 `signal()` 默认开启了 `SA_RESTART` 标志，会自动重启被信号中断的系统调用。改为使用 `sigaction()` 并将 `sa_flags` 置为 `0` 后，服务端能够即时响应 `Ctrl+C` 并优雅释放套接字。
3. **体会到模块化设计与 Makefile / Git 工程管理的价值**：将公共协议抽离到 `common/` 后，任务 1 到任务 2 的改造非常清晰，演示时可以直观对比“发送方/接收方角色互换”的设计思想；配合 `Makefile` 和分阶段 Git 提交，编译、排错和版本回溯都高效了很多。

### 六 代码提交要求

将本实训报告和从 GitHub 仓库下载的源代码 ZIP 压缩包提交到超星平台，实训报告使用 Markdown 格式撰写。

### 七 代码演示

录制代码演示视频，在视频中演示程序执行过程，并进行讲解，要求：

1. 时长控制在10分钟以内。
2. 视频格式 MP4，分辨率使用 720p。
3. 视频首先介绍班级姓名学号，可使用 PPT 辅助讲解。
4. 重点演示功能，并介绍实现代码。
