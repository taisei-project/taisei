/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#pragma once
#include "taisei.h"

#include <SDL3/SDL.h>

#define IOSTREAM_ZSTD_LEVEL_DEFAULT 0

// Pass -1 if uncompressed_size is unknown
SDL_IOStream *iostream_wrap_zstd_reader(SDL_IOStream *src, int64_t uncompressed_size, bool autoclose);
SDL_IOStream *iostream_wrap_zstd_writer(SDL_IOStream *src, int64_t uncompressed_size, int clevel, bool autoclose);

bool iostream_write_zstd(SDL_IOStream *io, int clevel, size_t size, const void *data);
