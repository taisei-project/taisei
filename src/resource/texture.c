/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "texture_loader/texture_loader.h"

#include "renderer/api.h"

static bool texture_transfer(void *dst, void *src) {
	return r_texture_transfer(dst, src);
}

ResourceHandler texture_res_handler = {
	.type = RES_TEXTURE,
	.typename = "texture",
	.subdir = TEX_PATH_PREFIX,

	.procs = {
		.find = texture_loader_path,
		.check = texture_loader_check_path,
		.load = texture_loader_stage1,
		.unload = texture_loader_unload,
		.transfer = texture_transfer,
	},
};
