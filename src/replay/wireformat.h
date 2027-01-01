/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2027, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2027, Andrei Alexeyev <akari@taisei-project.org>.
 */

#pragma once
#include "taisei.h"

#include "./stats.h"

#include "util.h"
#include "util/miscmath.h"

/*
 * List ID of the main RIFF chunk
 */
#define REPLAY_RIFF_ID 'TSR2'

/*
 * Taisei's identifier for the GAME chunk
 */
#define REPLAY_TAISEI_GAME_ID "org.taisei_project.Taisei"

typedef struct ReplayWireF64 {
	uint64_t bits;
} ReplayWireF64;

INLINE ReplayWireF64 replay_f64_to_wire(double x) {
	DoubleBits cvt = { .val = x, };
	cvt.bits = SDL_Swap64LE(cvt.bits);
	return (ReplayWireF64) { cvt.bits };
}

INLINE double replay_f64_from_wire(ReplayWireF64 w) {
	DoubleBits cvt = { .bits = w.bits };
	cvt.bits = SDL_Swap64LE(cvt.bits);
	return cvt.val;
}

typedef struct ReplayWireCmplx64 {
	ReplayWireF64 re, im;
} ReplayWireCmplx64;

INLINE ReplayWireCmplx64 replay_cmplx_to_wire(cmplx z) {
	return (ReplayWireCmplx64) {
		.re = replay_f64_to_wire(re(z)),
		.im = replay_f64_to_wire(im(z)),
	};
}

INLINE cmplx replay_cmplx_from_wire(ReplayWireCmplx64 z) {
	return CMPLX(replay_f64_from_wire(z.re), replay_f64_from_wire(z.im));
}

typedef struct ReplayWireTime {
	int64_t value;  // UTC, nanoseconds since UNIX epoch, like SDL
} ReplayWireTime;

INLINE ReplayWireTime replay_time_to_wire(SDL_Time t) {
	return (ReplayWireTime) { SDL_Swap64LE(t) };
};

INLINE SDL_Time replay_time_from_wire(ReplayWireTime w) {
	return SDL_Swap64LE(w.value);
};

/*
 * 'GAME' chunk - game and version identifier.
 */
typedef struct attr_packed ReplayWireChunk_GAME {
	uint64_t version;
	char id[];  // UTF8, not null-terminated, reverse-dns notation
} ReplayWireChunk_GAME;

/*
 * 'NAME' chunk - player name.
 */
typedef struct attr_packed ReplayWireChunk_NAME {
	char name[];  // UTF8, not null-terminated
} ReplayWireChunk_NAME;

/*
 * 'STGD' chunk - stage details.
 * These are stored in a 'STGs' LIST chunk.
 *
 * NOTE: This chunk may grow over time.
 * Readers must ignore excess data and fill missing fields with 0s.
 */
typedef struct attr_packed ReplayWireChunk_STGD {
	ReplayWireTime start_time;
	ReplayWireTime finish_time;
	uint64_t rng_seed;
	uint32_t num_events;
	uint32_t flags;
	uint32_t _reserved0;
	uint16_t id;
	uint16_t skip_frames;
	ReplayWireCmplx64 plr_pos;
	uint64_t plr_points;
	uint64_t plr_points_final;
	uint32_t plr_point_item_value;
	uint32_t plr_graze;
	uint16_t plr_power;
	uint16_t plr_life_fragments;
	uint16_t plr_bomb_fragments;
	uint8_t plr_lives;
	uint8_t plr_bombs;
	uint8_t plr_char;
	uint8_t plr_shot;
	uint8_t plr_inputflags;

	// NOTE: REPLAY_STATS() deliberately not used here, the layout must be explicit.

	uint8_t stat_delta_bombs_used;
	uint8_t stat_delta_continues_used;
	uint8_t stat_delta_lives_used;

	uint8_t stat_initial_bombs_used;
	uint8_t stat_initial_continues_used;
	uint8_t stat_initial_lives_used;

	uint8_t difficulty;

	char _marker_min_size[0];

	uint8_t stat_initial_deathbombs_used;
	uint8_t stat_delta_deathbombs_used;

	uint8_t stat_initial_spells_captured;
	uint8_t stat_delta_spells_captured;

	uint8_t stat_initial_spells_seen;
	uint8_t stat_delta_spells_seen;

	uint16_t stat_initial_surges_activated;
	uint16_t stat_delta_surges_activated;

	uint16_t stat_initial_surges_broken;
	uint16_t stat_delta_surges_broken;
} ReplayWireChunk_STGD;

// Make sure STGD contains every stat from REPLAY_STATS with the correct types

#define _check_stat_field_type(type, field) \
	static_assert(\
		__builtin_types_compatible_p(type, typeof(((ReplayWireChunk_STGD){}).field)), \
		"Field " #field " has incorrect type");

#define _check_stat(type, statname, ...) \
	_check_stat_field_type(type, stat_initial_##statname) \
	_check_stat_field_type(type, stat_delta_##statname) \

REPLAY_STATS(_check_stat)
#undef _check_stat
#undef _check_stat_field_type

/*
 * 'ZEVT' chunk - compressed events array.
 *
 * Zstandard-compressed struct of arrays:
 *
 * 	struct {
 *		uint16_t dframe_hi[N];
 * 		uint16_t dframe_lo[N];
 * 		uint16_t type[N];
 * 		uint16_t value[N];
 *  } events;
 *
 * dframe_hi/dframe_lo is the uint32 frame number timestamp, delta-encoded and
 * split into high and low uint16 pairs.
 */
typedef struct attr_packed ReplayWireChunk_ZEVT {
	uint32_t num_events;
	char zstd_data[];
} ReplayWireChunk_ZEVT;
