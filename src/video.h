/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#pragma once
#include "taisei.h"

#include "util/geometry.h"
#include "renderer/api.h"

#include <SDL3/SDL.h>

enum {
	// default resolution
	RESX = 800,
	RESY = 600,

	FPS = 60,
};

#define WINDOW_TITLE _("Taisei Project")
#define VIDEO_ASPECT_RATIO ((double)SCREEN_W/SCREEN_H)

enum {
	// virtual screen coordinates
	SCREEN_W = 800,
	SCREEN_H = 600,
};

#define SCREEN_SIZE { SCREEN_W, SCREEN_H }

typedef struct VideoInitParams {
	int width;
	int height;
	bool kiosk;
} VideoInitParams;

typedef union VideoMode {
	// NOTE: These really should be floats, since this represents abstract screen coordinates, not pixels.
	// However, SDL's API expects integers everywhere, so it does not really make sense.

	struct {
		// TODO: get rid of this and just typedef to IntExtent?

		int width;
		int height;
	};

	IntExtent as_int_extent;
} VideoMode;

typedef enum VideoBackend {
	VIDEO_BACKEND_OTHER,
	VIDEO_BACKEND_X11,
	VIDEO_BACKEND_EMSCRIPTEN,
	VIDEO_BACKEND_KMSDRM,
	VIDEO_BACKEND_RPI,
	VIDEO_BACKEND_SWITCH,
} VideoBackend;

typedef enum VideoCapability {
	VIDEO_CAP_FULLSCREEN,
	VIDEO_CAP_EXTERNAL_RESIZE,
	VIDEO_CAP_CHANGE_RESOLUTION,
	VIDEO_CAP_VSYNC_ADAPTIVE,
} VideoCapability;

typedef enum VideoCapabilityState {
	VIDEO_NEVER_AVAILABLE,
	VIDEO_AVAILABLE,
	VIDEO_ALWAYS_ENABLED,
	VIDEO_CURRENTLY_UNAVAILABLE,
} VideoCapabilityState;

void video_init(const VideoInitParams *params);
void video_post_init(void);
void video_shutdown(void);
void video_set_mode(uint display, uint w, uint h, bool fs, bool resizable);
void video_set_fullscreen(bool fullscreen);
void video_get_viewport(FloatRect *vp);
void video_get_viewport_size(float *width, float *height);
bool video_is_fullscreen(void);
bool video_is_resizable(void);
extern VideoCapabilityState (*video_query_capability)(VideoCapability cap);
uint video_num_displays(void);
uint video_current_display(void);
void video_set_display(uint idx);
const char *video_display_name(uint id) attr_returns_nonnull;
Framebuffer *video_get_screen_framebuffer(void);
VideoBackend video_get_backend(void);
bool video_get_mode(uint idx, bool fullscreen, VideoMode *out_mode);
uint video_get_num_modes(bool fullscreen);
VideoMode video_get_current_mode(void);
double video_get_scaling_factor(void);
SDL_Window *video_get_window(void);
IntRatio video_get_refresh_rate(void);
void video_finish_frame(void);
void video_post_frame(void);

// Frame hooks are called at the end of every frame before presentation
typedef void (*VideoFrameHook)(void *arg);
void video_add_frame_hook(VideoFrameHook hook, void *arg);
void video_remove_frame_hook(VideoFrameHook hook, void *arg);
// Post frame hooks are called right after the frame is finished but still
// before it's presented. No rendering should be done here.
void video_add_post_frame_hook(VideoFrameHook hook, void *arg);
void video_remove_post_frame_hook(VideoFrameHook hook, void *arg);
