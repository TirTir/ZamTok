CC = gcc
CFLAGS = -g -Wall -Wextra -O2 -I../common
RM = rm -f

# Relative to this Makefile, so make works from any directory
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
       zt_logfile.c \
       zt_pwd.c

OBJDIR := $(RELEASE_DIR)
OBJS = $(SRCS:%.c=$(OBJDIR)/%.o)

all: $(RELEASE_DIR)/$(TARGET_NAME)

# make rb: build into release/, then move only the binary to ../release/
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
	$(CC) $(CFLAGS) -o $@ $^ -lpthread -lhiredis -lcrypt

clean:
	$(RM) $(OBJS) $(RELEASE_DIR)/$(TARGET_NAME)

rb_clean:
	$(RM) $(RB_RELEASE_DIR)/$(TARGET_NAME)
