/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#pragma once
#include "taisei.h"

#define LE(x) _Generic((x), \
	  int8_t :             (x), \
	 uint8_t :             (x), \
	 int16_t : SDL_Swap16LE(x), \
	uint16_t : SDL_Swap16LE(x), \
	 int32_t : SDL_Swap32LE(x), \
	uint32_t : SDL_Swap32LE(x), \
	 int64_t : SDL_Swap64LE(x), \
	uint64_t : SDL_Swap64LE(x))

#define BE(x) _Generic((x), \
	  int8_t :             (x), \
	 uint8_t :             (x), \
	 int16_t : SDL_Swap16BE(x), \
	uint16_t : SDL_Swap16BE(x), \
	 int32_t : SDL_Swap32BE(x), \
	uint32_t : SDL_Swap32BE(x), \
	 int64_t : SDL_Swap64BE(x), \
	uint64_t : SDL_Swap64BE(x))
