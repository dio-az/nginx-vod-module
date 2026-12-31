// included in order to test static functions
#include <stdio.h>
#include <vod/hls/hls_muxer.h>
#include <vod/mp4/mp4_parser.c>

#define TIMESCALE (1000)
#define FRAME_DURATION (1000) // 1 fps, so that the frame index is the time in seconds
#define LIGHT_FRAME_SIZE (1000)
#define HEAVY_FRAME_SIZE (3000)
#define MAX_FRAMES (100)

volatile ngx_cycle_t* ngx_cycle;
ngx_pool_t* pool;
ngx_log_t ngx_log;

typedef struct {
	const char* name;
	uint32_t frame_count;
	uint32_t heavy_start; // the frames in [heavy_start, heavy_end) are HEAVY_FRAME_SIZE
	uint32_t heavy_end;
	uint32_t key_frames[8]; // terminated by a zero, frame 0 is always a key frame
	uint32_t gop_size;      // used when key_frames is empty, 0 = no stss atom
	bool_t align_to_key_frames;
	segmenter_get_segment_count_t get_segment_count;
	const char* bootstrap_segments[3];
	uint32_t expected;
} peak_test_t;

// bitrate of a segment with the given number of light & heavy frames
#define BITRATE(light, heavy) \
	(((light) * LIGHT_FRAME_SIZE + (heavy) * HEAVY_FRAME_SIZE) * 8 / ((light) + (heavy)))

#define last_short segmenter_get_segment_count_last_short
#define last_long segmenter_get_segment_count_last_long

// NOTE: the segment duration is 9 seconds in all tests
static peak_test_t peak_tests[] = {
	// segments: 0-10, 10-18, 18-28, 28-36, 36-40
	{"grid", 40, 28, 36, {0}, 2, TRUE, last_short, {NULL}, BITRATE(0, 8)},
	// segments: 0-9, 9-18, 18-27, 27-36, 36-40
	{"all key frames", 40, 9, 10, {0}, 0, TRUE, last_short, {NULL}, BITRATE(8, 1)},
	{"no alignment", 40, 9, 10, {0}, 2, FALSE, last_short, {NULL}, BITRATE(8, 1)},
	// segments: 0-20, 20-40
	{"long gop", 40, 22, 40, {20, 22, 0}, 0, TRUE, last_short, {NULL}, BITRATE(2, 18)},
	// segments: 0-6, 6-12, 12-22, 22-30, 30-40
	{"bootstrap", 40, 0, 6, {0}, 2, TRUE, last_short, {"5000", "7000", NULL}, BITRATE(0, 6)},
	// segments: 0-10, 10-18, 18-28, 28-36, 36-38, the last one is measured together with 28-36
	{"short last segment", 38, 36, 38, {0}, 2, TRUE, last_short, {NULL}, BITRATE(8, 2)},
	{"last short", 38, 28, 36, {0}, 2, TRUE, last_short, {NULL}, BITRATE(0, 8)},
	// segments: 0-17, 17-18, 18-27, 27-36, 17-18 is measured together with 18-27
	{"short segment", 36, 17, 18, {17, 18, 27, 0}, 0, TRUE, last_short, {NULL}, BITRATE(9, 1)},
	// same, 17-18 must not lower the bitrate of 18-27
	{"after short segment", 36, 18, 27, {17, 18, 27, 0}, 0, TRUE, last_short, {NULL}, BITRATE(0, 9)},
	// segments: 0-2, 2-5, 5-14, 14-23, 23-32, 32-40, the first two are measured together
	{"short bootstrap", 40, 0, 5, {0}, 0, TRUE, last_short, {"2000", "3000", NULL}, BITRATE(0, 5)},
	// segments: 0-10, 10-18, 18-28, 28-38
	{"last long", 38, 28, 36, {0}, 2, TRUE, last_long, {NULL}, BITRATE(2, 8)},
	// a single segment, shorter than half the segment duration
	{"short file", 2, 0, 2, {0}, 2, TRUE, last_short, {NULL}, BITRATE(0, 2)},
};

static u_char*
put_be32(u_char* p, uint32_t value) {
	*p++ = value >> 24;
	*p++ = value >> 16;
	*p++ = value >> 8;
	*p++ = value;
	return p;
}

static void
init_atom(atom_info_t* atom, const u_char* start, const u_char* end) {
	vod_memzero(atom, sizeof(*atom));
	atom->ptr = start;
	atom->size = end - start;
}

static bool_t
run_peak_test(peak_test_t* test) {
	static u_char stts_data[sizeof(stts_atom_t) + sizeof(stts_entry_t)];
	static u_char stsz_data[sizeof(stsz_atom_t) + MAX_FRAMES * sizeof(uint32_t)];
	static u_char stss_data[sizeof(stss_atom_t) + MAX_FRAMES * sizeof(uint32_t)];
	frames_parse_context_t context;
	request_context_t request_context;
	segmenter_conf_t segmenter;
	media_info_t media_info;
	vod_array_t bootstrap_segments;
	vod_str_t bootstrap_strings[2];
	vod_status_t rc;
	atom_info_t stts;
	atom_info_t stsz;
	atom_info_t stss;
	uint32_t entries;
	uint32_t i;
	u_char* p;

	// stts
	p = put_be32(stts_data, 0);
	p = put_be32(p, 1);
	p = put_be32(p, test->frame_count);
	p = put_be32(p, FRAME_DURATION);
	init_atom(&stts, stts_data, p);

	// stsz
	p = put_be32(stsz_data, 0);
	p = put_be32(p, 0);
	p = put_be32(p, test->frame_count);
	for (i = 0; i < test->frame_count; i++) {
		p = put_be32(
			p, i >= test->heavy_start && i < test->heavy_end ? HEAVY_FRAME_SIZE : LIGHT_FRAME_SIZE
		);
	}
	init_atom(&stsz, stsz_data, p);

	// stss
	entries = 1;
	p = put_be32(stss_data + sizeof(stss_atom_t), 1);
	if (test->key_frames[0] != 0) {
		for (i = 0; test->key_frames[i] != 0; i++, entries++) {
			p = put_be32(p, test->key_frames[i] + 1);
		}
	} else if (test->gop_size != 0) {
		for (i = test->gop_size; i < test->frame_count; i += test->gop_size, entries++) {
			p = put_be32(p, i + 1);
		}
	} else {
		p = stss_data;
	}
	init_atom(&stss, stss_data, p);
	put_be32(stss_data, 0);
	put_be32(stss_data + 4, entries);

	// segmenter
	vod_memzero(&segmenter, sizeof(segmenter));
	segmenter.segment_duration = 9000;
	segmenter.align_to_key_frames = test->align_to_key_frames;
	segmenter.get_segment_count = test->get_segment_count;
	if (test->bootstrap_segments[0] != NULL) {
		for (i = 0; test->bootstrap_segments[i] != NULL; i++) {
			bootstrap_strings[i].data = (u_char*)test->bootstrap_segments[i];
			bootstrap_strings[i].len = strlen(test->bootstrap_segments[i]);
		}
		vod_memzero(&bootstrap_segments, sizeof(bootstrap_segments));
		bootstrap_segments.elts = bootstrap_strings;
		bootstrap_segments.nelts = i;
		segmenter.bootstrap_segments = &bootstrap_segments;
	}

	if (segmenter_init_config(&segmenter, pool) != VOD_OK) {
		printf("Error: %s - segmenter_init_config failed\n", test->name);
		return FALSE;
	}

	// context
	vod_memzero(&request_context, sizeof(request_context));
	request_context.pool = pool;
	request_context.log = &ngx_log;

	vod_memzero(&media_info, sizeof(media_info));
	media_info.media_type = MEDIA_TYPE_VIDEO;
	media_info.timescale = TIMESCALE;
	media_info.full_duration = (uint64_t)test->frame_count * FRAME_DURATION;

	vod_memzero(&context, sizeof(context));
	context.request_context = &request_context;
	context.media_info = &media_info;

	rc = mp4_parser_compute_bitrate(&context, &stts, &stsz, &stss, &segmenter);
	if (rc != VOD_OK) {
		printf("Error: %s - mp4_parser_compute_bitrate failed %d\n", test->name, (int)rc);
		return FALSE;
	}

	if (media_info.bitrate != test->expected) {
		printf("Error: %s - expected %u got %u\n", test->name, test->expected, media_info.bitrate);
		return FALSE;
	}

	return TRUE;
}

static bool_t
test_peak_bitrate() {
	bool_t success = TRUE;
	uint32_t i;

	for (i = 0; i < vod_array_entries(peak_tests); i++) {
		if (!run_peak_test(&peak_tests[i])) {
			success = FALSE;
		}
	}

	return success;
}

static bool_t
check_mpegts_bitrate(const char* name, media_info_t* media_info, uint32_t bitrate, uint32_t expected) {
	uint32_t result = hls_muxer_estimate_bitrate(media_info, bitrate, 9000);

	if (result != expected) {
		printf("Error: %s - expected %u got %u\n", name, expected, result);
		return FALSE;
	}

	return TRUE;
}

static bool_t
test_mpegts_bitrate() {
	media_info_t media_info;
	bool_t success = TRUE;

	// 100000 bytes/sec + 25 * 125 bytes of PES overhead, * 188 / 184, + 41 bytes/sec of PAT & PMT
	vod_memzero(&media_info, sizeof(media_info));
	media_info.media_type = MEDIA_TYPE_VIDEO;
	media_info.codec_id = VOD_CODEC_ID_AVC;
	media_info.timescale = 90000;
	media_info.min_frame_duration = 3600;
	success &= check_mpegts_bitrate("video 25 fps", &media_info, 800000, 843256);

	// same, with 50 * 125 bytes of PES overhead
	media_info.min_frame_duration = 1800;
	success &= check_mpegts_bitrate("video 50 fps", &media_info, 800000, 868800);

	// variable frame rate, 250 frames in 10 seconds, same as 25 fps
	media_info.min_frame_duration = 90;
	media_info.total_frame_count = 250;
	media_info.full_duration = 900000;
	success &= check_mpegts_bitrate("video variable fps", &media_info, 800000, 843256);
	media_info.total_frame_count = 0;

	// unknown frame rate, no PES overhead
	media_info.min_frame_duration = 0;
	success &= check_mpegts_bitrate("video unknown fps", &media_info, 800000, 817712);

	// must not wrap around
	success &= check_mpegts_bitrate("video max", &media_info, UINT_MAX, UINT_MAX);

	// 16000 bytes/sec + 328 bytes of ADTS headers, + 114 bytes per PES of 2930 bytes
	vod_memzero(&media_info, sizeof(media_info));
	media_info.media_type = MEDIA_TYPE_AUDIO;
	media_info.codec_id = VOD_CODEC_ID_AAC;
	media_info.u.audio.sample_rate = 48000;
	success &= check_mpegts_bitrate("aac", &media_info, 128000, 138976);

	// same, without ADTS headers
	media_info.codec_id = VOD_CODEC_ID_EAC3;
	success &= check_mpegts_bitrate("eac3", &media_info, 128000, 136192);

	return success;
}

int
main() {
	pool = ngx_create_pool(1024 * 1024, &ngx_log);

	if (!test_peak_bitrate()) {
		printf("One or more peak bitrate tests failed.\n");
		return 1;
	}

	if (!test_mpegts_bitrate()) {
		printf("One or more mpeg-ts bitrate tests failed.\n");
		return 1;
	}

	printf("All tests passed.\n");
	return 0;
}
