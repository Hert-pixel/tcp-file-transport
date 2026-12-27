#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")"

mkdir -p test_data/out_task1 test_data/out_task2

# 1. 准备测试文件（文本文件、1MB 二进制文件、0 字节空文件）
printf "Hello TCP File Transfer!\n大数据计算机系统能力综合实训测试文件。\nLine 3: 1234567890\n" > test_data/sample.txt
dd if=/dev/urandom of=test_data/random_1mb.bin bs=1024 count=1024 status=none
: > test_data/empty.txt

echo "=== 测试任务1：TCP 文件下载 (Server -> Client) ==="
for f in sample.txt random_1mb.bin empty.txt; do
    echo "--- 下载测试: $f ---"
    ./bin/download_server "test_data/$f" 9001 > "test_data/out_task1/server_${f}.log" 2>&1 &
    SPID=$!
    sleep 0.3
    ./bin/download_client 127.0.0.1 9001 "test_data/out_task1/downloaded_$f"
    kill -INT "$SPID" 2>/dev/null || true
    wait "$SPID" 2>/dev/null || true
    cmp -s "test_data/$f" "test_data/out_task1/downloaded_$f"
    echo "[PASS] cmp 一致性校验通过: $f"
    sha256sum "test_data/$f" "test_data/out_task1/downloaded_$f"
done

echo ""
echo "=== 测试任务2：TCP 文件上传 (Client -> Server) ==="
./bin/upload_server 9002 test_data/out_task2 > test_data/out_task2/server.log 2>&1 &
SPID=$!
sleep 0.3
for f in sample.txt random_1mb.bin empty.txt; do
    echo "--- 上传测试: $f ---"
    ./bin/upload_client 127.0.0.1 "test_data/$f" 9002
    cmp -s "test_data/$f" "test_data/out_task2/uploaded_$f"
    echo "[PASS] cmp 一致性校验通过: $f"
    sha256sum "test_data/$f" "test_data/out_task2/uploaded_$f"
done
kill -INT "$SPID" 2>/dev/null || true
wait "$SPID" 2>/dev/null || true

echo ""
echo "=== 任务1 服务端日志示例 (sample.txt) ==="
cat test_data/out_task1/server_sample.txt.log
echo ""
echo "=== 任务2 服务端日志 ==="
cat test_data/out_task2/server.log
