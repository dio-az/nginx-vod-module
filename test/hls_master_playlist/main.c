#include <ngx_core.h>
#include <stdio.h>
#include <string.h>
#include <vod/hls/m3u8_builder.h>
#include <vod/media_set.h>

volatile ngx_cycle_t* ngx_cycle;
ngx_pool_t* pool;
ngx_log_t ngx_log;

#define VIDEO_BITRATE (1000000)
#define VIDEO_AVG_BITRATE (800000)
#define MAX_AUDIO_TRACKS (3)

typedef struct {
	uint32_t codec_id;
	uint32_t bitrate; // the average bitrate is bitrate - 1000
	const char* label;
	const char* codec_name;
} audio_track_t;

typedef struct {
	const char* name;
	audio_track_t audio[MAX_AUDIO_TRACKS];
	const char* expected[4]; // must be contained in the playlist
	const char* unexpected;
} playlist_test_t;

// NOTE: the video is sequence 1, the audio tracks are sequences 2, 3...
static playlist_test_t tests[] = {
	{
		"last audio is higher",
		{{VOD_CODEC_ID_AAC, 128000, "a", "mp4a.40.5"}, {VOD_CODEC_ID_AAC, 256000, "a", "mp4a.40.2"}},
		{"URI=\"index-f3-a1.m3u8\"", ":BANDWIDTH=1256000,", "AVERAGE-BANDWIDTH=1055000,", "avc1,mp4a.40.2\""},
		"index-f2-a1.m3u8",
	},
	{
		"last audio is lower",
		{{VOD_CODEC_ID_AAC, 256000, "a", "mp4a.40.2"}, {VOD_CODEC_ID_AAC, 128000, "a", "mp4a.40.5"}},
		{"URI=\"index-f3-a1.m3u8\"", ":BANDWIDTH=1128000,", "AVERAGE-BANDWIDTH=927000,", "avc1,mp4a.40.5\""},
		"index-f2-a1.m3u8",
	},
	{
		"multiple languages, second is higher",
		{{VOD_CODEC_ID_AAC, 128000, "a", "mp4a.40.2"}, {VOD_CODEC_ID_AAC, 256000, "b", "mp4a.40.2"}},
		{"URI=\"index-f2-a1.m3u8\"", "URI=\"index-f3-a1.m3u8\"", ":BANDWIDTH=1256000,", "AVERAGE-BANDWIDTH=1055000,"},
		":BANDWIDTH=1128000,",
	},
	{
		"multiple languages, first is higher",
		{{VOD_CODEC_ID_AAC, 256000, "a", "mp4a.40.2"}, {VOD_CODEC_ID_AAC, 128000, "b", "mp4a.40.2"}},
		{"URI=\"index-f2-a1.m3u8\"", "URI=\"index-f3-a1.m3u8\"", ":BANDWIDTH=1256000,", "AVERAGE-BANDWIDTH=1055000,"},
		":BANDWIDTH=1128000,",
	},
	{
		"multiple codecs",
		{{VOD_CODEC_ID_AAC, 128000, "a", "mp4a.40.2"},
         {VOD_CODEC_ID_EAC3, 448000, "a", "ec-3"},
         {VOD_CODEC_ID_AAC, 192000, "a", "mp4a.40.2"}},
		{":BANDWIDTH=1192000,", ":BANDWIDTH=1448000,", "avc1,mp4a.40.2\"", "avc1,ec-3\""},
		":BANDWIDTH=1128000,",
	},
	{
		"single audio",
		{{VOD_CODEC_ID_AAC, 128000, "a", "mp4a.40.2"}},
		{"URI=\"index-f2-a1.m3u8\"", ":BANDWIDTH=1128000,", "AVERAGE-BANDWIDTH=927000,", "avc1,mp4a.40.2\""},
		NULL,
	},
	{
		"video only",
		{{0, 0, NULL, NULL}},
		{":BANDWIDTH=1000000,", "AVERAGE-BANDWIDTH=800000", "CODECS=\"avc1\"", "index-f1-v1.m3u8"},
		"EXT-X-MEDIA",
	},
};

static void
set_str(vod_str_t* str, const char* value) {
	str->data = (u_char*)value;
	str->len = strlen(value);
}

static bool_t
run_test(playlist_test_t* test) {
	hls_encryption_params_t encryption_params;
	media_clip_source_t sources[1 + MAX_AUDIO_TRACKS];
	media_sequence_t sequences[1 + MAX_AUDIO_TRACKS];
	media_track_t tracks[1 + MAX_AUDIO_TRACKS];
	request_context_t request_context;
	segmenter_conf_t segmenter;
	m3u8_config_t conf;
	media_set_t media_set;
	vod_status_t rc;
	vod_str_t base_url = vod_null_string;
	vod_str_t result;
	uint32_t count;
	uint32_t i;
	bool_t success = TRUE;
	char* playlist;

	vod_memzero(&request_context, sizeof(request_context));
	request_context.pool = pool;
	request_context.log = &ngx_log;

	vod_memzero(&conf, sizeof(conf));
	conf.m3u8_version = 6;
	conf.container_format = HLS_CONTAINER_FMP4; // no container overhead in the bandwidth
	vod_str_set(&conf.index_file_name_prefix, "index");

	vod_memzero(&encryption_params, sizeof(encryption_params));
	encryption_params.type = HLS_ENC_NONE;

	vod_memzero(&segmenter, sizeof(segmenter));
	vod_memzero(&media_set, sizeof(media_set));
	vod_memzero(sources, sizeof(sources));
	vod_memzero(sequences, sizeof(sequences));
	vod_memzero(tracks, sizeof(tracks));

	tracks[0].media_info.media_type = MEDIA_TYPE_VIDEO;
	tracks[0].media_info.codec_id = VOD_CODEC_ID_AVC;
	tracks[0].media_info.bitrate = VIDEO_BITRATE;
	tracks[0].media_info.avg_bitrate = VIDEO_AVG_BITRATE;
	tracks[0].media_info.timescale = 90000;
	tracks[0].media_info.min_frame_duration = 3600;
	vod_str_set(&tracks[0].media_info.codec_name, "avc1");
	media_set.track_count[MEDIA_TYPE_VIDEO] = 1;

	for (count = 1; count <= MAX_AUDIO_TRACKS && test->audio[count - 1].codec_id != 0; count++) {
		tracks[count].media_info.media_type = MEDIA_TYPE_AUDIO;
		tracks[count].media_info.codec_id = test->audio[count - 1].codec_id;
		tracks[count].media_info.bitrate = test->audio[count - 1].bitrate;
		tracks[count].media_info.avg_bitrate = test->audio[count - 1].bitrate - 1000;
		set_str(&tracks[count].media_info.tags.label, test->audio[count - 1].label);
		set_str(&tracks[count].media_info.codec_name, test->audio[count - 1].codec_name);
		media_set.track_count[MEDIA_TYPE_AUDIO]++;
	}

	for (i = 0; i < count; i++) {
		sequences[i].index = i;
		sources[i].sequence = &sequences[i];
		tracks[i].file_info.source = &sources[i];
		tracks[i].media_info.tags.is_default = -1;
	}

	media_set.segmenter_conf = &segmenter;
	media_set.type = MEDIA_SET_VOD;
	media_set.timing.total_count = 1;
	media_set.clip_count = 1;
	media_set.has_multi_sequences = TRUE;
	media_set.sequence_count = count;
	media_set.sequences = sequences;
	media_set.sequences_end = sequences + count;
	media_set.total_track_count = count;
	media_set.filtered_tracks = tracks;
	media_set.filtered_tracks_end = tracks + count;

	rc = m3u8_builder_build_master_playlist(
		&request_context, &conf, &encryption_params, &base_url, &media_set, &result
	);
	if (rc != VOD_OK) {
		printf("Error: %s - m3u8_builder_build_master_playlist failed %d\n", test->name, (int)rc);
		return FALSE;
	}

	playlist = ngx_pcalloc(pool, result.len + 1);
	vod_memcpy(playlist, result.data, result.len);

	for (i = 0; i < vod_array_entries(test->expected); i++) {
		if (strstr(playlist, test->expected[i]) == NULL) {
			printf("Error: %s - %s not found\n", test->name, test->expected[i]);
			success = FALSE;
		}
	}

	if (test->unexpected != NULL && strstr(playlist, test->unexpected) != NULL) {
		printf("Error: %s - unexpected %s\n", test->name, test->unexpected);
		success = FALSE;
	}

	if (!success) {
		printf("%s\n", playlist);
	}

	return success;
}

int
main() {
	bool_t success = TRUE;
	uint32_t i;

	pool = ngx_create_pool(1024 * 1024, &ngx_log);

	for (i = 0; i < vod_array_entries(tests); i++) {
		if (!run_test(&tests[i])) {
			success = FALSE;
		}
	}

	if (!success) {
		printf("One or more HLS master playlist tests failed.\n");
		return 1;
	}

	printf("All tests passed.\n");
	return 0;
}
