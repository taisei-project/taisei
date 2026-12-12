/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "screencap.h"

#include "config.h"
#include "events.h"
#include "iostream/iostream_stdiofp.h"
#include "log.h"
#include "memory/scratch.h"
#include "pixmap/pixmap_vfs.h"
#include "renderer/api.h"
#include "stagedraw.h"
#include "taskmanager.h"
#include "util/env.h"
#include "util/strbuf.h"
#include "util/stringops.h"
#include "video.h"

typedef enum CaptureSource {
	CAPTURE_SRC_SCREEN,
	CAPTURE_SRC_VIEWPORT,
} CaptureSource;

typedef struct CaptureTaskData {
	char *dest_path;  // system path if framedump, otherwise vfs
	Pixmap image;
	int compression;
	bool is_framedump;
} CaptureTaskData;

static struct {
	struct {
		SDL_IOStream *io;
		PixmapFileFormat format;
	} stream;

	char *name_prefix;
	uint32_t frame_count;
	int compression;
	CaptureSource source;
} framedump;

static void *capture_task(void *arg) {
	CaptureTaskData *tdata = arg;
	pixmap_convert_inplace_realloc(&tdata->image, PIXMAP_FORMAT_RGB8);

	PixmapPNGSaveOptions opts = PIXMAP_DEFAULT_PNG_SAVE_OPTIONS;
	opts.zlib_compression_level = tdata->compression;

	if(!tdata->is_framedump) {
		if(LIKELY(pixmap_save_file(tdata->dest_path, &tdata->image, &opts.base))) {
			WITH_SCRATCH(s) {
				log_info("Saved screenshot as %s", vfs_repr(tdata->dest_path, true, &STRBUF(s)));
			}
		}

		return NULL;
	}

	SDL_IOStream *stream = SDL_IOFromFile(tdata->dest_path, "wb");

	if(UNLIKELY(!stream)) {
		log_sdl_error(LOG_ERROR, "SDL_IOFromFile");
		return NULL;
	}

	bool ok = pixmap_save_stream(stream, &tdata->image, &opts.base);
	SDL_CloseIO(stream);

	if(LIKELY(ok)) {
		log_debug("Frame dump: %s", tdata->dest_path);
	} else {
		log_error("Frame dump failed: %s", tdata->dest_path);
	}

	return NULL;
}

static void free_task_data(void *arg) {
	CaptureTaskData *tdata = arg;
	mem_free(tdata->image.data.untyped);
	mem_free(tdata->dest_path);
	mem_free(tdata);
}

static void dump_raw(const Pixmap *px) {
	if(framedump.stream.format != PIXMAP_FILEFORMAT_INVALID) {
		PixmapSaveOptions opts = PIXMAP_DEFAULT_SAVE_OPTIONS;
		opts.file_format = framedump.stream.format;
		pixmap_save_stream(framedump.stream.io, px, &opts);
		return;
	}

	// raw pixels

	assert(px->format == PIXMAP_FORMAT_RGBA8);
	auto io = framedump.stream.io;

	size_t frame_size = px->data_size;
	size_t written = SDL_WriteIO(io, px->data.untyped, frame_size);

	if(UNLIKELY(written != frame_size)) {
		if(SDL_GetIOStatus(io) == SDL_IO_STATUS_EOF) {
			log_error("End of stream");
			// TODO maybe close and cleanup here
		} else {
			log_sdl_error(LOG_ERROR, "SDL_WriteIO");
		}
	}
}

static void capture_callback(const Pixmap *px, void *userdata) {
	if(!px) {
		log_error("Failed to capture image");
		free_task_data(userdata);
		return;
	}

	CaptureTaskData *tdata = userdata;

	if(tdata->is_framedump) {
		if(framedump.stream.io) {
			dump_raw(px);
		}

		if(!tdata->dest_path) {
			free_task_data(tdata);
			return;
		}
	}

	// NOTE: could convert formats here to avoid a double copy,
	// but it's faster to do it on the task thread.
	pixmap_copy_alloc(px, &tdata->image);

	task_detach(taskmgr_global_submit((TaskParams) {
		.callback = capture_task,
		.userdata = userdata,
		.userdata_free_callback = free_task_data,
	}));
}

attr_printf(1, 2)
static char *format_path(const char *fmt, ...) {
	return WITH_SCRATCH(s, ({
		StringBuffer buf = STRBUF(s);

		va_list args;
		va_start(args, fmt);
		strbuf_vprintf(&buf, fmt, args);
		va_end(args);

		mem_strdup(buf.start);
	}));
}

static void capture(CaptureTaskData *tdata, CaptureSource src) {
	Framebuffer *fb;
	FramebufferAttachment attachment;

	switch(src) {
		case CAPTURE_SRC_SCREEN:
			fb = NULL;
			attachment = FRAMEBUFFER_ATTACH_NONE;
			break;

		case CAPTURE_SRC_VIEWPORT:
			fb = NOT_NULL(stage_get_fbpair(FBPAIR_FG))->front;
			attachment = FRAMEBUFFER_ATTACH_COLOR0;
			break;

		default: UNREACHABLE;
	}

	if(!fb && !(r_features() & r_feature_bit(RFEAT_DEFAULT_FRAMEBUFFER_READBACK))) {
		log_error("Renderer doesn't support reading from the default framebuffer");
		free_task_data(tdata);
	} else {
		r_framebuffer_read_viewport_async(fb, attachment, tdata, capture_callback);
	}
}

static void screencap_take_screenshot(CaptureSource src) {
	SDL_Time time = 0;
	char timestamp[FILENAME_TIMESTAMP_MIN_BUF_SIZE];

	if(!SDL_GetCurrentTime(&time)) {
		log_sdl_error(LOG_ERROR, "SDL_GetCurrentTime");
	}

	filename_timestamp(timestamp, sizeof(timestamp), time);

	if(src == CAPTURE_SRC_VIEWPORT && !stage_draw_is_initialized()) {
		src = CAPTURE_SRC_SCREEN;
	}

	capture(ALLOC(CaptureTaskData, {
		.dest_path = format_path("storage/screenshots/taisei_%s.png", timestamp),
		.compression = 9,
	}), src);
}

static void framedump_frame_hook(void *arg) {
	if(framedump.source == CAPTURE_SRC_VIEWPORT && !stage_draw_is_initialized()) {
		return;
	}

	uint32_t frame = framedump.frame_count++;

	capture(ALLOC(CaptureTaskData, {
		.dest_path = framedump.name_prefix ? format_path("%s%08u.png", framedump.name_prefix, frame) : NULL,
		.compression = framedump.compression,
		.is_framedump = true,
	}), framedump.source);
}

static bool screenshot_hotkey_handler(SDL_Event *event, void *arg) {
	if(event->key.repeat || event->key.scancode != config_get_int(CONFIG_KEY_SCREENSHOT)) {
		return false;
	}

	screencap_take_screenshot(
		(event->key.mod & SDL_KMOD_ALT) ? CAPTURE_SRC_VIEWPORT : CAPTURE_SRC_SCREEN);

	return true;
}

static PixmapFileFormat framedump_pick_format(
	const char *fmt_name, const char *file_name, PixmapFileFormat auto_format
) {
	if(fmt_name && !SDL_strcasecmp(fmt_name, "raw")) {
		return PIXMAP_FILEFORMAT_INVALID;
	}

	PixmapFileFormat fmt = pixmap_fileformat_by_name(fmt_name);
	PixmapFileFormat fallback = PIXMAP_FILEFORMAT_PNG;
	bool fallback_warning = false;

	if(fmt == PIXMAP_FILEFORMAT_INVALID) {
		log_warn("Unknown image file format `%s`", fmt_name);
		fallback_warning = true;
		fmt = PIXMAP_FILEFORMAT_AUTO;
	}

	if(fmt == PIXMAP_FILEFORMAT_AUTO) {
		if(auto_format != PIXMAP_FILEFORMAT_AUTO) {
			fmt = auto_format;
		} else {
			fmt = pixmap_fileformat_for_filename(file_name);

			if(fmt == PIXMAP_FILEFORMAT_INVALID) {
				log_warn("Can't determine image file format from name: `%s`", file_name);
				fallback_warning = true;
			}
		}
	}

	if(fmt == PIXMAP_FILEFORMAT_INVALID) {
		fmt = fallback;
	}

	if(fallback_warning) {
		log_warn("Falling back to format: `%s`", pixmap_fileformat_name(fmt));
	} else {
		log_info("Using format: `%s`", pixmap_fileformat_name(fmt));
	}

	assert(fmt >= 0 && fmt < PIXMAP_NUM_FILEFORMATS);
	return fmt;
}

static void framedump_init(void) {
	const char *framedump_prefix = env_get("TAISEI_FRAMEDUMP", NULL);
	const char *framedump_stream_dest = env_get("TAISEI_FRAMEDUMP_STREAM", NULL);
	const char *framedump_stream_format = env_get("TAISEI_FRAMEDUMP_STREAM_FORMAT", NULL);
	const char *framedump_src = env_get("TAISEI_FRAMEDUMP_SOURCE", "screen");

	if(framedump_prefix == NULL && framedump_stream_dest == NULL) {
		return;
	}

	framedump.source = CAPTURE_SRC_SCREEN;

	if(!strcasecmp(framedump_src, "viewport")) {
		framedump.source = CAPTURE_SRC_VIEWPORT;
	} else if(strcasecmp(framedump_src, "screen")) {
		log_warn("Unknown source '%s'; assuming 'screen'", framedump_src);
	}

	framedump.compression = env_get("TAISEI_FRAMEDUMP_COMPRESSION", 1);
	framedump.name_prefix = framedump_prefix ? mem_strdup(framedump_prefix) : NULL;

	if(framedump_stream_dest) {
		SDL_IOStream *io;
		const char *open_func_name;
		PixmapFileFormat auto_format = PIXMAP_FILEFORMAT_AUTO;

		if(!strcmp(framedump_stream_dest, "-")) {
			io = iostream_from_fp(stdout, false);
			open_func_name = "iostream_from_fp";
			auto_format = PIXMAP_FILEFORMAT_PAM;
		} else {
			io = SDL_IOFromFile(framedump_stream_dest, "wb");
			open_func_name = "SDL_IOFromFile";
		}

		if(UNLIKELY(!io)) {
			log_sdl_error(LOG_ERROR, open_func_name);

			if(!framedump.name_prefix) {
				return;
			}
		}

		framedump.stream.io = io;
		framedump.stream.format = framedump_pick_format(
			framedump_stream_format, framedump_stream_dest, auto_format);
	}

	video_add_post_frame_hook(framedump_frame_hook, NULL);
}

void screencap_init(void) {
	events_register_handler(&(EventHandler) {
		.proc = screenshot_hotkey_handler,
		.priority = EPRIO_HOTKEYS,
		.event_type = SDL_EVENT_KEY_DOWN,
	});

	framedump_init();
}

void screencap_shutdown(void) {
	if(framedump.name_prefix || framedump.stream.io) {
		video_remove_post_frame_hook(framedump_frame_hook, NULL);

		if(framedump.stream.io) {
			SDL_FlushIO(framedump.stream.io);
			SDL_CloseIO(framedump.stream.io);
			framedump.stream.io = NULL;
		}
	}

	events_unregister_handler(screenshot_hotkey_handler);
	mem_free(framedump.name_prefix);
	framedump = (typeof(framedump)) {};
}
