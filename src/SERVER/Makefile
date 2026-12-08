CC = gcc
CFLAGS = -g -Wall -Wextra -O2 -I../common
RM = rm -f

# Makefile이 있는 디렉터리 기준 (다른 경로에서 make 해도 동일 동작)
MKFDIR := $(dir $(abspath $(firstword $(MAKEFILE_LIST))))
RELEASE_DIR ?= release
TARGET_NAME := $(notdir $(patsubst %/,%,$(MKFDIR)))
RB_RELEASE_DIR := $(MKFDIR)../release

SRCS = zt_main.c \
       zt_ctx.c \
       zt_socket.c \
       zt_http.c \
       zt_hdl.c \
       zt_util.c \
       zt_redis.c \
       zt_pubsub.c \
       zt_session.c \
       zt_msg.c \
       zt_ws.c \
       zt_friend.c \
       zt_logfile.c

OBJDIR := $(RELEASE_DIR)
OBJS = $(SRCS:%.c=$(OBJDIR)/%.o)

all: $(RELEASE_DIR)/$(TARGET_NAME)

# make rb → release/ 에 빌드 후 바이너리만 상위 release/ 로 mv
rb: $(RELEASE_DIR)/$(TARGET_NAME)
	mkdir -p $(RB_RELEASE_DIR)
	mv $(RELEASE_DIR)/$(TARGET_NAME) $(RB_RELEASE_DIR)/$(TARGET_NAME)

$(OBJDIR):
	mkdir -p $@

$(OBJDIR)/%.o: %.c | $(OBJDIR)
	$(CC) $(CFLAGS) -c -o $@ $<

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

$(RELEASE_DIR)/$(TARGET_NAME): $(OBJS) | $(OBJDIR)
	$(CC) $(CFLAGS) -o $@ $^ -lpthread -lhiredis

clean:
	$(RM) $(OBJS) $(RELEASE_DIR)/$(TARGET_NAME)

rb_clean:
	$(RM) $(RB_RELEASE_DIR)/$(TARGET_NAME)
