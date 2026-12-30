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
cc -Wall -g -ffunction-sections -Wl,--gc-sections -ohls_master_playlist_test \
	$NGINX_VOD_MODULE_SOURCE_DIR/vod/hls/hls_muxer.c \
	$NGINX_VOD_MODULE_SOURCE_DIR/vod/hls/m3u8_builder.c \
	$NGINX_VOD_MODULE_SOURCE_DIR/vod/common.c \
	$NGINX_VOD_MODULE_SOURCE_DIR/vod/hls/mp4_to_annexb_filter.c \
	$NGINX_VOD_MODULE_SOURCE_DIR/vod/mp4/mp4_cenc_encrypt.c \
	$NGINX_VOD_MODULE_SOURCE_DIR/vod/mp4/mp4_pssh.c \
	$NGINX_VOD_MODULE_SOURCE_DIR/vod/language_code.c \
	$NGINX_VOD_MODULE_SOURCE_DIR/vod/manifest_utils.c \
	$NGINX_VOD_MODULE_SOURCE_DIR/vod/segmenter.c \
	$NGINX_VOD_MODULE_SOURCE_DIR/test/hls_master_playlist/main.c \
	$NGINX_VOD_MODULE_SOURCE_DIR/test/bare_stubs.c \
	$NGINX_SOURCE_DIR/src/core/ngx_array.c \
	$NGINX_SOURCE_DIR/src/core/ngx_crc32.c \
	$NGINX_SOURCE_DIR/src/core/ngx_rbtree.c \
	$NGINX_SOURCE_DIR/src/core/ngx_times.c \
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
