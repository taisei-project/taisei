/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#pragma once
#include "taisei.h"

#include "memory/arena.h"

#include <SDL3/SDL.h>
#include <stdio.h>

#define PROP_IOSTREAM_NAME              "taisei.iostream.name"
#define PROP_IOSTREAM_WRAPPED_STREAM    "taisei.iostream.wrapped_stream"

const char *iostream_get_name(SDL_IOStream *stream);

char *iostream_gets_arena(SDL_IOStream *io, MemArena *arena, size_t *out_buf_size) attr_nonnull(1, 2);
size_t iostream_printf_arena(SDL_IOStream *io, MemArena *scratch, const char *fmt, ...) attr_printf(3, 4) attr_nonnull_all;
size_t iostream_vprintf_arena(SDL_IOStream *io, MemArena *scratch, const char *fmt, va_list args) attr_printf(3, 0) attr_nonnull_all;

// This is for the very few legitimate uses for printf/fprintf that shouldn't be replaced with log_*
void tsfprintf(FILE *out, const char *restrict fmt, ...) attr_printf(2, 3);
