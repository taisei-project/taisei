/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#pragma once
#include "taisei.h"

#include "util.h"
#include "util/miscmath.h"
#include "util/riff/riff.h"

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
 * 'CIDX' chunk - index of offsets to important chunks
 *
 * NOTE: This chunk may grow over time.
 * Readers must ignore excess data and fill missing fields with 0s.
 */
typedef struct attr_packed ReplayWireChunk_CIDX {
	uint32_t ofs_chunk_STGs;
	uint32_t ofs_chunk_ZEVT;
	char _marker_min_size[0];
} ReplayWireChunk_CIDX;

/*
 * 'SUMM' chunk - non-canonical summary information.
 *
 * May be skipped by readers.
 * This information is derived from canoncical STGD chunks.
 *
 * NOTE: This chunk may grow over time.
 * Readers must ignore excess data and fill missing fields with 0s.
 */
typedef struct attr_packed ReplayWireChunk_SUMM {
	uint32_t flags;
	ReplayWireTime start_time;
	ReplayWireTime finish_time;
	uint64_t final_score;
	uint8_t plr_char;
	uint8_t plr_shot;
	uint8_t difficulty;
	char _marker_min_size[0];
} ReplayWireChunk_SUMM;

/*
 * 'NAME' chunk - player name.
 */
typedef struct attr_packed ReplayWireChunk_NAME {
	char name[];  // UTF8, not null-terminated
} ReplayWireChunk_NAME;

/*
 * 'StID' chunk - list of stage IDs.
 * Chunk size / sizeof(uint16_t) == total number of stages in the replay.
 */
typedef struct attr_packed ReplayWireChunk_StID {
	uint16_t stage_id[];
} ReplayWireChunk_StID;

/*
 * 'STGD' chunk - stage details.
 * These are stored in a 'STGs' LIST chunk in the 'StID' order.
 * The list must contain the same number of entries as in the 'StID' chunk.
 *
 * NOTE: This chunk may grow over time.
 * Readers must ignore excess data and fill missing fields with 0s.
 */
typedef struct attr_packed ReplayWireChunk_STGD {
	ReplayWireTime start_time;
	ReplayWireTime finish_time;
	uint64_t rng_seed;
	uint32_t events_offset;	// index into decompressed array, not file offset
	uint32_t events_num;
	uint32_t flags;
	uint16_t skip_frames;
	uint8_t difficulty;
	uint8_t plr_inputflags;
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
	uint8_t plr_stage_bombs_used_final;
	uint8_t plr_stage_continues_used_final;
	uint8_t plr_stage_lives_used_final;
	uint8_t plr_total_bombs_used;
	uint8_t plr_total_continues_used;
	uint8_t plr_total_lives_used;
	char _marker_min_size[0];
} ReplayWireChunk_STGD;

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
