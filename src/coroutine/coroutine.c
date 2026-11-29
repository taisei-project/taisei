/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "coroutine/coroutine.h"
#include "coroutine/cotask_internal.h"

#include "log.h"

static bool log_task_info(const char **out_name, uint32_t *out_id) {
	CoTask *task = cotask_active();

	if(task) {
		*out_name = task->name;
		*out_id = task->unique_id;
		return true;
	}

	return false;
}

void coroutines_init(void) {
	cotask_global_init();
	log_set_task_info_callback(log_task_info);
}

void coroutines_shutdown(void) {
	log_set_task_info_callback(NULL);
	cotask_global_shutdown();
}
