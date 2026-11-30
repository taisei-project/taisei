/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#pragma once
#include "taisei.h"

#include "resource/font.h"
#include "resource/texture.h"

void set_ortho(float w, float h);
void colorfill(float r, float g, float b, float a);
void fade_out(float f);
void fill_screen(const char *name);
void draw_sprite(float x, float y, const char *name);

// draws a thin, w-width rectangle from point A to point B with a texture that
// moves along the line.
void loop_tex_line(cmplx a, cmplx b, float w, float t, Texture *texture);

typedef struct DrawFragmentsParams {
	Sprite *fill;

	struct {
		Color fill;
		Color back;
		Color frag;
	} color;

	struct {
		float x, y;
	} pos;

	struct {
		float x, y;
	} origin_offset;

	struct {
		int elements;
		int fragments;
	} limits;

	struct {
		int elements;
		int fragments;
	} filled;

	float alpha;
	float spacing;
} DrawFragmentsParams;

void draw_fragments(const DrawFragmentsParams *params);
double draw_fraction(double value, Alignment a, double pos_x, double pos_y, Font *f_int, Font *f_fract, Color c_int, Color c_fract, bool zero_pad);

void fill_viewport(float xoff, float yoff, float ratio, const char *name);
void fill_viewport_p(float xoff, float yoff, float ratio, float aspect, float angle, Texture *tex);
