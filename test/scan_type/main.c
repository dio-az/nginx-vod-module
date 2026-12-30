#include <ngx_core.h>
#include <stdio.h>
#include <vod/media_format.h>

volatile ngx_cycle_t* ngx_cycle;
ngx_pool_t* pool;
ngx_log_t ngx_log;

// avcC, libx264 with and without interlaced encoding
static u_char avc_progressive[] = {
	0x01,
	0x42,
	0xC0,
	0x1E,
	0xFF,
	0xE1,
	0x00,
	0x18,
	0x67,
	0x42,
	0xC0,
	0x1E,
	0xDA,
	0x02,
	0xD0,
	0x49,
	0xB0,
	0x11,
	0x00,
	0x00,
	0x03,
	0x00,
	0x01,
	0x00,
	0x00,
	0x03,
	0x00,
	0x32,
	0x0F,
	0x16,
	0x2E,
	0xA0,
	0x01,
	0x00,
	0x04,
	0x68,
	0xCE,
	0x0F,
	0xC8,
};

static u_char avc_interlaced[] = {
	0x01,
	0x64,
	0x00,
	0x1E,
	0xFF,
	0xE1,
	0x00,
	0x18,
	0x67,
	0x64,
	0x00,
	0x1E,
	0xAC,
	0xD9,
	0x40,
	0xB4,
	0x24,
	0xD8,
	0x08,
	0x80,
	0x00,
	0x00,
	0x03,
	0x00,
	0x80,
	0x00,
	0x00,
	0x19,
	0x0F,
	0x8A,
	0x14,
	0xCB,
	0x01,
	0x00,
	0x06,
	0x68,
	0xFA,
	0xA3,
	0xCB,
	0x22,
	0xC0,
	0xFD,
	0xF8,
	0xF8,
	0x00,
};

// hvcC without the parameter sets, different source scan type flags
static u_char hevc_progressive[] = {
	0x01,
	0x01,
	0x60,
	0x00,
	0x00,
	0x00,
	0x90,
	0x00,
	0x00,
	0x00,
	0x00,
	0x00,
	0x5A,
	0xF0,
	0x00,
	0xFC,
	0xFD,
	0xF8,
	0xF8,
	0x00,
	0x00,
	0x0F,
	0x04,
};

static u_char hevc_interlaced[] = {
	0x01,
	0x01,
	0x60,
	0x00,
	0x00,
	0x00,
	0x40,
	0x00,
	0x00,
	0x00,
	0x00,
	0x00,
	0x5A,
	0xF0,
	0x00,
	0xFC,
	0xFD,
	0xF8,
	0xF8,
	0x00,
	0x00,
	0x0F,
	0x04,
};

static u_char hevc_unspecified[] = {
	0x01,
	0x01,
	0x60,
	0x00,
	0x00,
	0x00,
	0x10,
	0x00,
	0x00,
	0x00,
	0x00,
	0x00,
	0x5A,
	0xF0,
	0x00,
	0xFC,
	0xFD,
	0xF8,
	0xF8,
	0x00,
	0x00,
	0x0F,
	0x04,
};

typedef struct {
	const char* name;
	uint32_t codec_id;
	u_char* extra_data;
	size_t extra_data_size;
	uint32_t expected;
} scan_type_test_t;

static scan_type_test_t tests[] = {
	{"avc progressive", VOD_CODEC_ID_AVC, avc_progressive, sizeof(avc_progressive), SCAN_TYPE_PROGRESSIVE},
	{"avc interlaced", VOD_CODEC_ID_AVC, avc_interlaced, sizeof(avc_interlaced), SCAN_TYPE_INTERLACED},
	{"avc truncated", VOD_CODEC_ID_AVC, avc_progressive, 12, SCAN_TYPE_UNKNOWN},
	{"hevc progressive", VOD_CODEC_ID_HEVC, hevc_progressive, sizeof(hevc_progressive), SCAN_TYPE_PROGRESSIVE},
	{"hevc interlaced", VOD_CODEC_ID_HEVC, hevc_interlaced, sizeof(hevc_interlaced), SCAN_TYPE_INTERLACED},
	{"hevc unspecified", VOD_CODEC_ID_HEVC, hevc_unspecified, sizeof(hevc_unspecified), SCAN_TYPE_UNKNOWN},
	{"hevc truncated", VOD_CODEC_ID_HEVC, hevc_progressive, 4, SCAN_TYPE_UNKNOWN},
	{"vp9", VOD_CODEC_ID_VP9, NULL, 0, SCAN_TYPE_PROGRESSIVE},
	{"av1", VOD_CODEC_ID_AV1, NULL, 0, SCAN_TYPE_PROGRESSIVE},
};

static bool_t
test_scan_type() {
	request_context_t request_context;
	scan_type_test_t* test;
	media_info_t media_info;
	bool_t success = TRUE;
	vod_status_t rc;
	uint32_t i;

	vod_memzero(&request_context, sizeof(request_context));
	request_context.pool = pool;
	request_context.log = &ngx_log;

	for (i = 0; i < vod_array_entries(tests); i++) {
		test = &tests[i];

		vod_memzero(&media_info, sizeof(media_info));
		media_info.media_type = MEDIA_TYPE_VIDEO;
		media_info.codec_id = test->codec_id;
		media_info.extra_data.data = test->extra_data;
		media_info.extra_data.len = test->extra_data_size;

		rc = media_format_finalize_track(&request_context, PARSE_FLAG_SCAN_TYPE, &media_info);
		if (rc != VOD_OK) {
			printf("Error: %s - media_format_finalize_track failed %d\n", test->name, (int)rc);
			success = FALSE;
			continue;
		}

		if (media_info.u.video.scan_type != test->expected) {
			printf(
				"Error: %s - expected %u got %u\n",
				test->name,
				test->expected,
				(uint32_t)media_info.u.video.scan_type
			);
			success = FALSE;
		}
	}

	return success;
}

int
main() {
	pool = ngx_create_pool(1024 * 1024, &ngx_log);

	if (!test_scan_type()) {
		printf("One or more scan type tests failed.\n");
		return 1;
	}

	printf("All tests passed.\n");
	return 0;
}
