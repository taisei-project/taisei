/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "config.h"
#include "eventloop_private.h"
#include "events.h"
#include "renderer/api.h"

#include <emscripten.h>

static uint frame_num;

static bool em_handle_resize_event(SDL_Event *event, void *arg);

static void em_loop_callback(void) {
	Scene *scene = evloop.current_scene;

	if(!scene) {
		events_unregister_handler(em_handle_resize_event);
		emscripten_cancel_main_loop();
		return;
	}

	if(time_get() < evloop.frame_times.next) {
		return;
	}

	hrtime_t frametime = HRTIME_RESOLUTION / scene->target_fps;

	evloop.frame_times.start = time_get();
	evloop.frame_times.target_fps = scene->target_fps;

	evloop.frame_times.next += frametime;
	hrtime_t min_next_time = evloop.frame_times.start - 2 * frametime;

	if(min_next_time > evloop.frame_times.next) {
		evloop.frame_times.next = min_next_time;
	}

	evloop.fps.busy.last_update_time = evloop.frame_times.start;

	r_await_frame(false);

	SceneAction action = scene_handle_logic(&scene, &evloop.frame_times);

	if(!scene || action == SCENE_ACTION_STOP) {
		return;
	}

	if(!(frame_num++ % eventloop_get_frameskip())) {
		scene_render_frame(scene);
		r_present_frame();
		fpscounter_update(&evloop.fps.render, time_get());
	}

	fpscounter_update(&evloop.fps.busy, time_get());
}

static void update_vsync(void) {
	switch(config_get_int(CONFIG_VSYNC)) {
		case 0: r_vsync(VSYNC_NONE); break;
		default: r_vsync(VSYNC_NORMAL); break;
	}
}

static bool em_handle_resize_event(SDL_Event *event, void *arg) {
	emscripten_cancel_main_loop();
	emscripten_set_main_loop(em_loop_callback, 0, false);
	update_vsync();
	return false;
}

void eventloop_run(void) {
	Scene *scene = evloop.current_scene;

	if(scene == NULL) {
		return;
	}

	evloop.frame_times.start = time_get();
	evloop.frame_times.next = evloop.frame_times.start;
	evloop.frame_times.target_fps = scene->target_fps;

	eventloop_reset_fps_counters(&evloop.fps,
		HRTIME_RESOLUTION / evloop.frame_times.target_fps, evloop.frame_times.start);

	emscripten_set_main_loop(em_loop_callback, 0, false);
	update_vsync();

	events_register_handler(&(EventHandler) {
		em_handle_resize_event, NULL, EPRIO_SYSTEM, MAKE_TAISEI_EVENT(TE_VIDEO_MODE_CHANGED)
	});

	EM_ASM({
		Module['onFirstFrame']();
	});
}
