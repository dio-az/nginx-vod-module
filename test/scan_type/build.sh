#!/bin/bash

if [ -z "$NGINX_SOURCE_DIR" ]; then
	echo "NGINX_SOURCE_DIR not set"
	exit 1
fi

if [ -z "$NGINX_VOD_MODULE_SOURCE_DIR" ]; then
	echo "NGINX_VOD_MODULE_SOURCE_DIR not set"
	exit 1
fi

# the sections that are not used by the test are dropped, in order to avoid linking the whole module
cc -Wall -g -ffunction-sections -Wl,--gc-sections -oscan_type_test \
	$NGINX_VOD_MODULE_SOURCE_DIR/vod/avc_hevc_parser.c \
	$NGINX_VOD_MODULE_SOURCE_DIR/vod/avc_parser.c \
	$NGINX_VOD_MODULE_SOURCE_DIR/vod/codec_config.c \
	$NGINX_VOD_MODULE_SOURCE_DIR/vod/hevc_parser.c \
	$NGINX_VOD_MODULE_SOURCE_DIR/vod/media_format.c \
	$NGINX_VOD_MODULE_SOURCE_DIR/test/scan_type/main.c \
	$NGINX_VOD_MODULE_SOURCE_DIR/test/bare_stubs.c \
	$NGINX_SOURCE_DIR/src/core/ngx_array.c \
	$NGINX_SOURCE_DIR/src/core/ngx_string.c \
	$NGINX_SOURCE_DIR/src/core/ngx_hash.c \
	$NGINX_SOURCE_DIR/src/core/ngx_palloc.c \
	$NGINX_SOURCE_DIR/src/os/unix/ngx_alloc.c \
	-I $NGINX_SOURCE_DIR/src/core \
	-I $NGINX_SOURCE_DIR/src/event \
	-I $NGINX_SOURCE_DIR/src/event/modules \
	-I $NGINX_SOURCE_DIR/src/os/unix \
	-I $NGINX_SOURCE_DIR/objs \
	-I $NGINX_VOD_MODULE_SOURCE_DIR
