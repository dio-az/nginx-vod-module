#include "thumb_grabber.h"
#include <libavcodec/avcodec.h>
#include "../media_set.h"

#if (VOD_HAVE_LIB_SW_SCALE)
#include <math.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libswscale/swscale.h>
#endif // VOD_HAVE_LIB_SW_SCALE

#define vod_abs_diff(val1, val2) ((val2) > (val1) ? (val2) - (val1) : (val1) - (val2))

// typedefs
typedef struct {
	// fixed
	request_context_t* request_context;
	write_callback_t write_callback;
	void* write_context;
	uint32_t requested_width;
	uint32_t requested_height;

	// libavcodec
	AVCodecContext* decoder;
	AVCodecContext* encoder;
	AVFrame* decoded_frame;
	AVPacket* output_packet;
	void* resize_buffer;

	// frame state
	frame_list_part_t cur_frame_part;
	input_frame_t* cur_frame;
	uint32_t skip_count;
	int64_t target_pts;
	bool_t first_time;
	bool_t frame_started;
	uint64_t dts;

	// frame buffer state
	uint32_t max_frame_size;
	u_char* frame_buffer;
	uint32_t cur_frame_pos;

} thumb_grabber_state_t;

typedef struct {
	uint32_t codec_id;
	enum AVCodecID av_codec_id;
	const char* name;
} codec_id_mapping_t;

// globals
static const AVCodec* decoder_codec[VOD_CODEC_ID_COUNT];
static const AVCodec* encoder_codec = NULL;

static codec_id_mapping_t codec_mappings[] = {
	{VOD_CODEC_ID_AVC, AV_CODEC_ID_H264, "h264"},
	{VOD_CODEC_ID_HEVC, AV_CODEC_ID_H265, "h265"},
	{VOD_CODEC_ID_VP8, AV_CODEC_ID_VP8, "vp8"},
	{VOD_CODEC_ID_VP9, AV_CODEC_ID_VP9, "vp9"},
	{VOD_CODEC_ID_AV1, AV_CODEC_ID_AV1, "av1"},
};

void
thumb_grabber_process_init(vod_log_t* log) {
	const AVCodec* cur_decoder_codec;
	codec_id_mapping_t* mapping_cur;
	codec_id_mapping_t* mapping_end;

	vod_memzero(decoder_codec, sizeof(decoder_codec));

	encoder_codec = avcodec_find_encoder(AV_CODEC_ID_MJPEG);
	if (encoder_codec == NULL) {
		vod_log_error(
			VOD_LOG_WARN, log, 0, "thumb_grabber_process_init: failed to get jpeg encoder, thumbnail capture is disabled"
		);
		return;
	}

	mapping_end = codec_mappings + vod_array_entries(codec_mappings);
	for (mapping_cur = codec_mappings; mapping_cur < mapping_end; mapping_cur++) {
		cur_decoder_codec = avcodec_find_decoder(mapping_cur->av_codec_id);
		if (cur_decoder_codec == NULL) {
			vod_log_error(
				VOD_LOG_WARN,
				log,
				0,
				"thumb_grabber_process_init: failed to get %s decoder, thumbnail capture is disabled for this codec",
				mapping_cur->name
			);
			continue;
		}

		decoder_codec[mapping_cur->codec_id] = cur_decoder_codec;
	}
}

static void
thumb_grabber_free_codecs(thumb_grabber_state_t* state) {
	if (state->resize_buffer != NULL) {
		av_freep(state->resize_buffer);
		state->resize_buffer = NULL;
	}
	av_frame_free(&state->decoded_frame);
	avcodec_free_context(&state->encoder);

	// NOTE: detach pool-owned extradata before teardown. avcodec_free_context() would otherwise
	// call free() on request-pool memory.
	if (state->decoder != NULL) {
		state->decoder->extradata = NULL;
		state->decoder->extradata_size = 0;
	}
	avcodec_free_context(&state->decoder);
}

static void
thumb_grabber_free_state(void* context) {
	thumb_grabber_state_t* state = (thumb_grabber_state_t*)context;

	av_packet_free(&state->output_packet);
	thumb_grabber_free_codecs(state);
}

static vod_status_t
thumb_grabber_init_decoder(
	request_context_t* request_context, media_info_t* media_info, AVCodecContext** result
) {
	AVCodecContext* decoder;
	int avrc;

	decoder = avcodec_alloc_context3(decoder_codec[media_info->codec_id]);
	if (decoder == NULL) {
		vod_log_error(
			VOD_LOG_ERR, request_context->log, 0, "thumb_grabber_init_decoder: avcodec_alloc_context3 failed"
		);
		return VOD_ALLOC_FAILED;
	}

	*result = decoder;

	decoder->codec_tag = media_info->format;
	decoder->time_base.num = 1;
	decoder->time_base.den = media_info->frames_timescale;
	decoder->pkt_timebase = decoder->time_base;
	decoder->extradata = media_info->extra_data.data;
	decoder->extradata_size = media_info->extra_data.len;
	decoder->width = media_info->u.video.width;
	decoder->height = media_info->u.video.height;

	avrc = avcodec_open2(decoder, decoder_codec[media_info->codec_id], NULL);
	if (avrc < 0) {
		vod_log_error(
			VOD_LOG_ERR, request_context->log, 0, "thumb_grabber_init_decoder: avcodec_open2 failed %d", avrc
		);
		return VOD_UNEXPECTED;
	}

	return VOD_OK;
}

static vod_status_t
thumb_grabber_init_encoder(
	request_context_t* request_context, uint32_t width, uint32_t height, AVCodecContext** result
) {
	AVCodecContext* encoder;
	int avrc;

	encoder = avcodec_alloc_context3(encoder_codec);
	if (encoder == NULL) {
		vod_log_error(
			VOD_LOG_ERR, request_context->log, 0, "thumb_grabber_init_encoder: avcodec_alloc_context3 failed"
		);
		return VOD_ALLOC_FAILED;
	}

	*result = encoder;

	encoder->width = width;
	encoder->height = height;
	encoder->time_base = (AVRational){1, 1};
	// NOTE: limited-range sources render washed out without libswscale
	encoder->pix_fmt = AV_PIX_FMT_YUV420P;
	encoder->color_range = AVCOL_RANGE_JPEG;

	avrc = avcodec_open2(encoder, encoder_codec, NULL);
	if (avrc < 0) {
		vod_log_error(
			VOD_LOG_ERR, request_context->log, 0, "thumb_grabber_init_encoder: avcodec_open2 failed %d", avrc
		);
		return VOD_UNEXPECTED;
	}

	return VOD_OK;
}

static uint32_t
thumb_grabber_get_max_frame_size(media_track_t* track, uint32_t limit) {
	frame_list_part_t* part;
	input_frame_t* cur_frame;
	input_frame_t* last_frame;
	uint32_t max_frame_size = 0;

	part = &track->frames;
	last_frame = part->last_frame;
	for (cur_frame = part->first_frame; limit > 0; cur_frame++, limit--) {
		if (cur_frame >= last_frame) {
			part = part->next;
			cur_frame = part->first_frame;
			last_frame = part->last_frame;
		}

		if (cur_frame->size > max_frame_size) {
			max_frame_size = cur_frame->size;
		}
	}

	return max_frame_size;
}

static vod_status_t
thumb_grabber_truncate_frames(
	request_context_t* request_context,
	media_track_t* track,
	uint64_t requested_time,
	bool_t accurate,
	uint32_t* skip_count,
	int64_t* target_pts
) {
	frame_list_part_t* last_key_frame_part = NULL;
	frame_list_part_t* min_part = NULL;
	frame_list_part_t* part;
	input_frame_t* last_key_frame = NULL;
	input_frame_t* cur_frame;
	input_frame_t* last_frame;
	vod_status_t rc;
	uint64_t dts = track->clip_start_time + track->first_frame_time_offset;
	uint64_t last_key_frame_dts = 0;
	uint64_t pts;
	uint64_t cur_diff;
	uint64_t min_diff = ULLONG_MAX;
	int64_t min_target_pts = 0;
	uint32_t last_key_frame_index = 0;
	uint32_t min_index = 0;
	uint32_t index;

	if (track->frame_count <= 0) {
		vod_log_error(
			VOD_LOG_ERR, request_context->log, 0, "thumb_grabber_truncate_frames: did not find any frames (1)"
		);
		return VOD_BAD_REQUEST;
	}

	part = &track->frames;
	last_frame = part->last_frame;
	cur_frame = part->first_frame;

	requested_time += cur_frame->pts_delay;

	for (index = 0;; cur_frame++, index++) {
		if (cur_frame >= last_frame) {
			if (part->next == NULL) {
				break;
			}
			part = part->next;
			cur_frame = part->first_frame;
			last_frame = part->last_frame;
		}

		// update last_key_frame
		if (cur_frame->key_frame) {
			last_key_frame_index = index;
			last_key_frame = cur_frame;
			last_key_frame_part = part;
			last_key_frame_dts = dts;
		}

		// find the closest frame
		pts = dts + cur_frame->pts_delay;
		cur_diff = (pts >= requested_time) ? (pts - requested_time) : (requested_time - pts);
		if (cur_diff <= min_diff && (cur_frame->key_frame || (accurate && last_key_frame != NULL))) {
			min_index = index - last_key_frame_index;
			min_diff = cur_diff;
			min_part = last_key_frame_part;

			// the decoder receives the key frame at dts 0, so make the target pts relative to
			// the key frame. it must match the packet pts computed in thumb_grabber_decode_frame
			min_target_pts = (int64_t)(dts + cur_frame->pts_delay) - (int64_t)last_key_frame_dts;

			rc = min_part->frames_source->skip_frames(
				min_part->frames_source_context, last_key_frame - min_part->first_frame
			);
			if (rc != VOD_OK) {
				return rc;
			}

			// truncate any frames before the key frame of the closest frame
			min_part->first_frame = last_key_frame;
		}

		dts += cur_frame->duration;
	}

	if (min_part == NULL) {
		vod_log_error(
			VOD_LOG_ERR, request_context->log, 0, "thumb_grabber_truncate_frames: did not find any frames (2)"
		);
		return VOD_UNEXPECTED;
	}

	// truncate any parts before the key frame of the closest frame
	track->frames = *min_part;

	*skip_count = min_index;
	*target_pts = min_target_pts;

	return VOD_OK;
}

vod_status_t
thumb_grabber_init_state(
	request_context_t* request_context,
	media_track_t* track,
	request_params_t* request_params,
	bool_t accurate,
	write_callback_t write_callback,
	void* write_context,
	void** result
) {
	thumb_grabber_state_t* state;
	vod_pool_cleanup_t* cln;
	vod_status_t rc;
	uint32_t frame_index;
	int64_t target_pts;

	if (decoder_codec[track->media_info.codec_id] == NULL) {
		vod_log_debug1(
			VOD_LOG_DEBUG_LEVEL,
			request_context->log,
			0,
			"thumb_grabber_init_state: no decoder was initialized for codec %uD",
			track->media_info.codec_id
		);
		return VOD_BAD_REQUEST;
	}

	if (track->media_info.u.video.width <= 0 || track->media_info.u.video.height <= 0) {
		vod_log_error(
			VOD_LOG_ERR, request_context->log, 0, "thumb_grabber_init_state: input width/height is zero"
		);
		return VOD_BAD_DATA;
	}

	rc = thumb_grabber_truncate_frames(
		request_context, track, request_params->segment_time, accurate, &frame_index, &target_pts
	);
	if (rc != VOD_OK) {
		return rc;
	}

	vod_log_debug1(
		VOD_LOG_DEBUG_LEVEL, request_context->log, 0, "thumb_grabber_init_state: frame index is %uD", frame_index
	);

	state = vod_alloc(request_context->pool, sizeof(*state));
	if (state == NULL) {
		vod_log_debug0(
			VOD_LOG_DEBUG_LEVEL, request_context->log, 0, "thumb_grabber_init_state: vod_alloc failed (1)"
		);
		return VOD_ALLOC_FAILED;
	}

	// clear all ffmpeg members, so that they will be initialized in case init fails
	state->decoded_frame = NULL;
	state->resize_buffer = NULL;
	state->decoder = NULL;
	state->encoder = NULL;
	state->output_packet = NULL;

	// add to the cleanup pool
	cln = vod_pool_cleanup_add(request_context->pool, 0);
	if (cln == NULL) {
		vod_log_debug0(
			VOD_LOG_DEBUG_LEVEL, request_context->log, 0, "thumb_grabber_init_state: vod_pool_cleanup_add failed"
		);
		return VOD_ALLOC_FAILED;
	}

	cln->handler = thumb_grabber_free_state;
	cln->data = state;

	rc = thumb_grabber_init_decoder(request_context, &track->media_info, &state->decoder);
	if (rc != VOD_OK) {
		return rc;
	}
	state->requested_width = request_params->width;
	state->requested_height = request_params->height;

	state->output_packet = av_packet_alloc();
	if (state->output_packet == NULL) {
		vod_log_error(
			VOD_LOG_ERR, request_context->log, 0, "thumb_grabber_init_state: av_packet_alloc failed"
		);
		return VOD_ALLOC_FAILED;
	}

	state->request_context = request_context;
	state->write_callback = write_callback;
	state->write_context = write_context;
	state->cur_frame_part = track->frames;
	state->cur_frame = track->frames.first_frame;
	state->max_frame_size = thumb_grabber_get_max_frame_size(track, frame_index + 1);
	state->frame_buffer = NULL;
	state->skip_count = frame_index;
	state->target_pts = target_pts;
	state->cur_frame_pos = 0;
	state->first_time = TRUE;
	state->frame_started = FALSE;
	state->dts = 0;

	*result = state;

	return VOD_OK;
}

static enum AVPixelFormat
thumb_grabber_non_j_pix_fmt(enum AVPixelFormat pix_fmt) {
	switch (pix_fmt) {
	case AV_PIX_FMT_YUVJ420P:
		return AV_PIX_FMT_YUV420P;

	case AV_PIX_FMT_YUVJ422P:
		return AV_PIX_FMT_YUV422P;

	case AV_PIX_FMT_YUVJ444P:
		return AV_PIX_FMT_YUV444P;

	default:
		return pix_fmt;
	}
}

static void
thumb_grabber_normalize_pix_fmt(AVFrame* frame) {
	enum AVPixelFormat pix_fmt = thumb_grabber_non_j_pix_fmt(frame->format);

	if (pix_fmt != frame->format) {
		frame->format = pix_fmt;
		frame->color_range = AVCOL_RANGE_JPEG;
	}
}

static vod_status_t
thumb_grabber_decode_frames(thumb_grabber_state_t* state) {
	AVFrame* decoded_frame;
	int avrc;

	for (;;) {
		decoded_frame = av_frame_alloc();
		if (decoded_frame == NULL) {
			vod_log_error(
				VOD_LOG_ERR, state->request_context->log, 0, "thumb_grabber_decode_frames: av_frame_alloc failed"
			);
			return VOD_ALLOC_FAILED;
		}

		avrc = avcodec_receive_frame(state->decoder, decoded_frame);

		// keep the decoded frame whose pts is closest to the target. the decoder emits frames in
		// presentation order with a reorder delay, so with B-frames a fixed decode position can
		// yield the wrong frame. matching on pts stays correct.
		if (avrc >= 0
		    && (state->decoded_frame == NULL
		        || vod_abs_diff(decoded_frame->pts, state->target_pts)
		               < vod_abs_diff(state->decoded_frame->pts, state->target_pts))) {
			av_frame_free(&state->decoded_frame);
			thumb_grabber_normalize_pix_fmt(decoded_frame);
			state->decoded_frame = decoded_frame;
			continue;
		}

		av_frame_free(&decoded_frame);

		if (avrc == AVERROR_EOF || avrc == AVERROR(EAGAIN)) {
			break;
		}

		if (avrc < 0) {
			vod_log_error(
				VOD_LOG_ERR,
				state->request_context->log,
				0,
				"thumb_grabber_decode_frames: avcodec_receive_frame failed %d",
				avrc
			);
			return VOD_BAD_DATA;
		}
	}

	return VOD_OK;
}

static vod_status_t
thumb_grabber_decode_flush(thumb_grabber_state_t* state) {
	int avrc = avcodec_send_packet(state->decoder, NULL);
	if (avrc < 0) {
		vod_log_error(
			VOD_LOG_ERR,
			state->request_context->log,
			0,
			"thumb_grabber_decode_flush: avcodec_send_packet failed %d",
			avrc
		);
		return VOD_BAD_DATA;
	}

	return thumb_grabber_decode_frames(state);
}

static vod_status_t
thumb_grabber_decode_frame(thumb_grabber_state_t* state, u_char* buffer) {
	input_frame_t* frame = state->cur_frame;
	AVPacket* input_packet;
	u_char original_pad[VOD_BUFFER_PADDING_SIZE];
	u_char* frame_end;
	int avrc;

	input_packet = av_packet_alloc();
	if (input_packet == NULL) {
		vod_log_error(
			VOD_LOG_ERR, state->request_context->log, 0, "thumb_grabber_decode_frame: av_packet_alloc failed"
		);
		return VOD_ALLOC_FAILED;
	}

	input_packet->data = buffer;
	input_packet->size = frame->size;
	input_packet->dts = state->dts;
	input_packet->pts = state->dts + frame->pts_delay;
	input_packet->duration = frame->duration;
	input_packet->flags = frame->key_frame ? AV_PKT_FLAG_KEY : 0;
	state->dts += frame->duration;

	frame_end = buffer + frame->size;
	vod_memcpy(original_pad, frame_end, sizeof(original_pad));
	vod_memzero(frame_end, sizeof(original_pad));

	avrc = avcodec_send_packet(state->decoder, input_packet);

	vod_memcpy(frame_end, original_pad, sizeof(original_pad));
	av_packet_free(&input_packet);

	if (avrc < 0) {
		vod_log_error(
			VOD_LOG_ERR,
			state->request_context->log,
			0,
			"thumb_grabber_decode_frame: avcodec_send_packet failed %d",
			avrc
		);
		return VOD_BAD_DATA;
	}

	return thumb_grabber_decode_frames(state);
}

static vod_status_t
thumb_grabber_get_output_size(thumb_grabber_state_t* state, int* width, int* height) {
	long output_width;
	long output_height;
#if (VOD_HAVE_LIB_SW_SCALE)
	AVRational aspect;
	double aspect_d;
	double display_width;
	double display_height;

	// use the bitstream sample aspect ratio (e.g. AVC/HEVC VUI), or default to square pixels
	// TODO: also honor the container SAR (e.g. the pasp atom) as a fallback
	aspect = state->decoded_frame->sample_aspect_ratio;
	if (aspect.num <= 0 || aspect.den <= 0) {
		aspect.num = 1;
		aspect.den = 1;
	}

	aspect_d = (double)aspect.num / (double)aspect.den;
	display_width = (double)state->decoded_frame->width * aspect_d;
	display_height = (double)state->decoded_frame->height;

	if (state->requested_width != 0 && state->requested_height != 0) {
		output_width = state->requested_width;
		output_height = state->requested_height;
	} else if (state->requested_width != 0) {
		output_width = state->requested_width;
		output_height = lround(state->requested_width * display_height / display_width);
	} else if (state->requested_height != 0) {
		output_width = lround(state->requested_height * display_width / display_height);
		output_height = state->requested_height;
	} else {
		output_width = lround(display_width);
		output_height = state->decoded_frame->height;
	}
#else
	output_width = state->decoded_frame->width;
	output_height = state->decoded_frame->height;
#endif

	if (output_width <= 0 || output_height <= 0) {
		vod_log_error(
			VOD_LOG_ERR, state->request_context->log, 0, "thumb_grabber_get_output_size: output width/height is zero"
		);
		return VOD_BAD_REQUEST;
	}

	if (output_width > THUMB_MAX_DIMENSION || output_height > THUMB_MAX_DIMENSION) {
		vod_log_error(
			VOD_LOG_ERR,
			state->request_context->log,
			0,
			"thumb_grabber_get_output_size: output dimensions %l x %l exceed max %d",
			output_width,
			output_height,
			THUMB_MAX_DIMENSION
		);
		return VOD_BAD_REQUEST;
	}

	*width = output_width;
	*height = output_height;

	return VOD_OK;
}

#if (VOD_HAVE_LIB_SW_SCALE)
static vod_status_t
thumb_grabber_resize_frame(thumb_grabber_state_t* state) {
	struct SwsContext* sws_ctx = NULL;
	AVFrame* input_frame = state->decoded_frame;
	AVFrame* output_frame = NULL;
	vod_status_t rc;
	int avrc;

	output_frame = av_frame_alloc();
	if (output_frame == NULL) {
		vod_log_error(
			VOD_LOG_ERR, state->request_context->log, 0, "thumb_grabber_resize_frame: av_frame_alloc failed"
		);
		rc = VOD_ALLOC_FAILED;
		goto end;
	}

	output_frame->width = state->encoder->width;
	output_frame->height = state->encoder->height;
	output_frame->format = state->encoder->pix_fmt;
	output_frame->color_range = state->encoder->color_range;

	sws_ctx = sws_alloc_context();
	if (sws_ctx == NULL) {
		vod_log_error(
			VOD_LOG_ERR, state->request_context->log, 0, "thumb_grabber_resize_frame: sws_alloc_context failed"
		);
		rc = VOD_ALLOC_FAILED;
		goto end;
	}

	av_opt_set_int(sws_ctx, "srcw", input_frame->width, 0);
	av_opt_set_int(sws_ctx, "srch", input_frame->height, 0);
	av_opt_set_int(sws_ctx, "src_format", input_frame->format, 0);
	av_opt_set_int(sws_ctx, "src_range", input_frame->color_range == AVCOL_RANGE_JPEG, 0);
	av_opt_set_int(sws_ctx, "dstw", output_frame->width, 0);
	av_opt_set_int(sws_ctx, "dsth", output_frame->height, 0);
	av_opt_set_int(sws_ctx, "dst_format", output_frame->format, 0);
	av_opt_set_int(sws_ctx, "dst_range", output_frame->color_range == AVCOL_RANGE_JPEG, 0);
	av_opt_set_int(sws_ctx, "sws_flags", SWS_BICUBIC, 0);

	avrc = sws_init_context(sws_ctx, NULL, NULL);
	if (avrc < 0) {
		vod_log_error(
			VOD_LOG_ERR,
			state->request_context->log,
			0,
			"thumb_grabber_resize_frame: sws_init_context failed %d",
			avrc
		);
		rc = VOD_UNEXPECTED;
		goto end;
	}

	avrc = av_image_alloc(
		output_frame->data,
		output_frame->linesize,
		output_frame->width,
		output_frame->height,
		output_frame->format,
		16
	);
	if (avrc < 0) {
		vod_log_error(
			VOD_LOG_ERR, state->request_context->log, 0, "thumb_grabber_resize_frame: av_image_alloc failed"
		);
		rc = VOD_ALLOC_FAILED;
		goto end;
	}

	state->resize_buffer = &output_frame->data[0];

	sws_scale(
		sws_ctx,
		(const uint8_t* const*)input_frame->data,
		input_frame->linesize,
		0,
		input_frame->height,
		output_frame->data,
		output_frame->linesize
	);

	av_frame_free(&state->decoded_frame);
	state->decoded_frame = output_frame;
	output_frame = NULL;
	rc = VOD_OK;

end:

	sws_freeContext(sws_ctx);
	av_frame_free(&output_frame);
	return rc;
}
#endif // VOD_HAVE_LIB_SW_SCALE

static vod_status_t
thumb_grabber_write_frame(thumb_grabber_state_t* state) {
	vod_status_t rc;
	int avrc;
	int width;
	int height;

	if (state->decoded_frame == NULL) {
		vod_log_error(
			VOD_LOG_ERR, state->request_context->log, 0, "thumb_grabber_write_frame: no frames were decoded"
		);
		return VOD_UNEXPECTED;
	}

	if (!state->encoder) {
		rc = thumb_grabber_get_output_size(state, &width, &height);
		if (rc != VOD_OK) {
			return rc;
		}

		rc = thumb_grabber_init_encoder(state->request_context, width, height, &state->encoder);
		if (rc != VOD_OK) {
			return rc;
		}
	}

#if (VOD_HAVE_LIB_SW_SCALE)
	if (state->decoded_frame->width != state->encoder->width
	    || state->decoded_frame->height != state->encoder->height
	    || state->decoded_frame->format != state->encoder->pix_fmt
	    || state->decoded_frame->color_range != state->encoder->color_range) {
		rc = thumb_grabber_resize_frame(state);
		if (rc != VOD_OK) {
			return rc;
		}
	}
#endif // VOD_HAVE_LIB_SW_SCALE

	avrc = avcodec_send_frame(state->encoder, state->decoded_frame);
	if (avrc < 0) {
		vod_log_error(
			VOD_LOG_ERR,
			state->request_context->log,
			0,
			"thumb_grabber_write_frame: avcodec_send_frame failed %d",
			avrc
		);
		return VOD_UNEXPECTED;
	}

	avrc = avcodec_receive_packet(state->encoder, state->output_packet);
	if (avrc < 0) {
		vod_log_error(
			VOD_LOG_ERR,
			state->request_context->log,
			0,
			"thumb_grabber_write_frame: avcodec_receive_packet failed %d",
			avrc
		);
		return VOD_UNEXPECTED;
	}

	// don't hold codec buffers while sending
	thumb_grabber_free_codecs(state);

	rc = state->write_callback(
		state->write_context, state->output_packet->data, state->output_packet->size
	);
	if (rc != VOD_OK) {
		return rc;
	}

	return VOD_OK;
}

vod_status_t
thumb_grabber_process(void* context) {
	thumb_grabber_state_t* state = context;
	u_char* read_buffer;
	uint32_t read_size;
	bool_t processed_data = FALSE;
	vod_status_t rc;
	bool_t frame_done;

	for (;;) {
		// start a frame if needed
		if (!state->frame_started) {
			if (state->cur_frame >= state->cur_frame_part.last_frame) {
				state->cur_frame_part = *state->cur_frame_part.next;
				state->cur_frame = state->cur_frame_part.first_frame;
			}

			// start the frame
			rc = state->cur_frame_part.frames_source->start_frame(
				state->cur_frame_part.frames_source_context, state->cur_frame, NULL
			);
			if (rc != VOD_OK) {
				return rc;
			}

			state->frame_started = TRUE;
		}

		// read some data from the frame
		rc = state->cur_frame_part.frames_source->read(
			state->cur_frame_part.frames_source_context, &read_buffer, &read_size, &frame_done
		);
		if (rc != VOD_OK) {
			if (rc != VOD_AGAIN) {
				return rc;
			}

			if (!processed_data && !state->first_time) {
				vod_log_error(
					VOD_LOG_ERR,
					state->request_context->log,
					0,
					"thumb_grabber_process: no data was handled, probably a truncated file"
				);
				return VOD_BAD_DATA;
			}

			state->first_time = FALSE;
			return VOD_AGAIN;
		}

		processed_data = TRUE;

		if (!frame_done) {
			// didn't finish the frame, append to the frame buffer
			if (state->frame_buffer == NULL) {
				state->frame_buffer = vod_alloc(
					state->request_context->pool, state->max_frame_size + VOD_BUFFER_PADDING_SIZE
				);
				if (state->frame_buffer == NULL) {
					vod_log_debug0(
						VOD_LOG_DEBUG_LEVEL, state->request_context->log, 0, "thumb_grabber_process: vod_alloc failed"
					);
					return VOD_ALLOC_FAILED;
				}
			}

			vod_memcpy(state->frame_buffer + state->cur_frame_pos, read_buffer, read_size);
			state->cur_frame_pos += read_size;
			continue;
		}

		if (state->cur_frame_pos != 0) {
			// copy the remainder
			vod_memcpy(state->frame_buffer + state->cur_frame_pos, read_buffer, read_size);
			state->cur_frame_pos = 0;
			read_buffer = state->frame_buffer;
		}

		// decode the frame
		rc = thumb_grabber_decode_frame(state, read_buffer);
		if (rc != VOD_OK) {
			return rc;
		}

		// reached the target frame: flush the decoder so the closest-pts pick sees every frame
		// still held in the reorder buffer, then write the result
		if (state->skip_count <= 0) {
			rc = thumb_grabber_decode_flush(state);
			if (rc != VOD_OK) {
				return rc;
			}

			return thumb_grabber_write_frame(state);
		}

		state->skip_count--;

		// move to the next frame
		state->cur_frame++;
		state->frame_started = FALSE;
	}
}
