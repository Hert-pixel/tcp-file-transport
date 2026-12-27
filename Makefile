CC      := gcc
CFLAGS  := -Wall -Wextra -O2 -Icommon
BIN_DIR := bin

COMMON_SRC := common/protocol.c
COMMON_HDR := common/protocol.h

TASK1_SERVER := $(BIN_DIR)/download_server
TASK1_CLIENT := $(BIN_DIR)/download_client
TASK2_SERVER := $(BIN_DIR)/upload_server
TASK2_CLIENT := $(BIN_DIR)/upload_client

.PHONY: all task1 task2 clean

all: task1 task2

task1: $(TASK1_SERVER) $(TASK1_CLIENT)

task2: $(TASK2_SERVER) $(TASK2_CLIENT)

$(BIN_DIR):
	mkdir -p $(BIN_DIR)

$(TASK1_SERVER): task1_download/server.c $(COMMON_SRC) $(COMMON_HDR) | $(BIN_DIR)
	$(CC) $(CFLAGS) -o $@ task1_download/server.c $(COMMON_SRC)

$(TASK1_CLIENT): task1_download/client.c $(COMMON_SRC) $(COMMON_HDR) | $(BIN_DIR)
	$(CC) $(CFLAGS) -o $@ task1_download/client.c $(COMMON_SRC)

$(TASK2_SERVER): task2_upload/server.c $(COMMON_SRC) $(COMMON_HDR) | $(BIN_DIR)
	$(CC) $(CFLAGS) -o $@ task2_upload/server.c $(COMMON_SRC)

$(TASK2_CLIENT): task2_upload/client.c $(COMMON_SRC) $(COMMON_HDR) | $(BIN_DIR)
	$(CC) $(CFLAGS) -o $@ task2_upload/client.c $(COMMON_SRC)

clean:
	rm -rf $(BIN_DIR)
