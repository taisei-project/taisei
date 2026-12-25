/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#pragma once
#include "taisei.h"

#include "dynarray.h"
#include "util/callchain.h"
#include "version.h"

#include <SDL3/SDL.h>

#define REPLAY_EXTENSION "tsr"

#ifdef DEBUG
// #define REPLAY_LOAD_DEBUG
#endif

typedef struct Replay Replay;
typedef struct ReplayStage ReplayStage;
typedef struct ReplayEvent ReplayEvent;

#define REPLAY_GFLAGS \
	REPLAY_GFLAG(CONTINUES,   0) /* a continue was used in any stage */ \
	REPLAY_GFLAG(CHEATS,      1) /* a cheat was used in any stage */ \
	REPLAY_GFLAG(CLEAR,       2) /* all stages in the replay were cleared */ \

#define REPLAY_SFLAGS \
	REPLAY_SFLAG(CONTINUES,   0) /* a continue was used in any stage */ \
	REPLAY_SFLAG(CHEATS,      1) /* a cheat was used in any stage */ \
	REPLAY_SFLAG(CLEAR,       2) /* all stages in the replay were cleared */ \
	REPLAY_SFLAG(PRACTICE,    3) /* the stage was played in practice mode */ \

typedef enum ReplayGlobalFlags : uint32_t {
	#define REPLAY_GFLAG(name, bit) \
		REPLAY_GFLAG_##name = (1 << bit),
	REPLAY_GFLAGS
	#undef REPLAY_GFLAG
} ReplayGlobalFlags;

typedef enum ReplayStageFlags : uint32_t {
	#define REPLAY_SFLAG(name, bit) \
		REPLAY_SFLAG_##name = (1 << bit),
	REPLAY_SFLAGS
	#undef REPLAY_SFLAG
} ReplayStageFlags;

typedef enum ReplayReadMode : uint8_t {
	// bitflags
	REPLAY_READ_BASIC = (1 << 0),
	REPLAY_READ_STAGES = (1 << 1),
	REPLAY_READ_EVENTS = (1 << 2),

	REPLAY_READ_IGNORE_ERRORS = (1 << 2),

	REPLAY_READ_ALL = REPLAY_READ_BASIC | REPLAY_READ_STAGES | REPLAY_READ_EVENTS,
} ReplayReadMode;

struct Replay {
	DYNAMIC_ARRAY(ReplayStage) stages;

	char *name;
	TaiseiVersion game_version;

	struct {
		ReplayGlobalFlags flags;
		SDL_Time start_time;
		SDL_Time finish_time;
		uint64_t final_score;
		uint8_t plr_char;
		uint8_t plr_shot;
		uint8_t difficulty;
	} summary;

	struct {
		// TODO maybe split this off

		uint32_t ofs_chunk_STGs;
		uint32_t ofs_chunk_ZEVT;
		uint16_t legacy_version;
	} parser_meta;
};

struct ReplayStage {
	DYNAMIC_ARRAY(ReplayEvent) events;

	SDL_Time start_time;
	SDL_Time finish_time;

	uint64_t rng_seed;

	uint32_t events_ofs;
	uint32_t events_num;
	ReplayStageFlags flags;

	uint16_t id;
	uint16_t skip_frames;

	cmplx plr_pos;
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
	uint8_t plr_stage_bombs_used_final;
	uint8_t plr_stage_continues_used_final;
	uint8_t plr_stage_lives_used_final;
	uint8_t plr_total_bombs_used;
	uint8_t plr_total_continues_used;
	uint8_t plr_total_lives_used;

	uint8_t difficulty;
};

typedef struct ReplayEvent {
	uint32_t frame;
	uint16_t type;
	uint16_t value;
} ReplayEvent;

void replay_reset(Replay *rpy) attr_nonnull_all;
void replay_destroy_events(Replay *rpy) attr_nonnull_all;

bool replay_write(Replay *rpy, SDL_IOStream *file) attr_nonnull_all;
bool replay_read(Replay *rpy, SDL_IOStream *file, ReplayReadMode mode) attr_nonnull(1, 2);

bool replay_save(Replay *rpy, const char *name) attr_nonnull_all;
bool replay_save_syspath(Replay *rpy, const char *path, uint16_t version) attr_nonnull_all;
bool replay_load(Replay *rpy, const char *name, ReplayReadMode mode) attr_nonnull_all;
bool replay_load_syspath(Replay *rpy, const char *path, ReplayReadMode mode) attr_nonnull_all;
bool replay_load_vfspath(Replay *rpy, const char *path, ReplayReadMode mode) attr_nonnull_all;

int replay_find_stage_idx(Replay *rpy, uint8_t stageid) attr_nonnull_all;

typedef enum ReplayPlayFlags {
	REPLAY_PLAY_DEMO = (1 << 0),
	REPLAY_PLAY_VERIFY = (1 << 1),
} ReplayPlayFlags;

void replay_play(Replay *rpy, int firstidx, ReplayPlayFlags flags, Replay *rerecord, CallChain next) attr_nonnull(1);

/*
 * Update the replay's informational table from its stages.
 * NOTE: this assumes the replay was recorded by the game in a normal way.
 * It will be wrong for hacked frankenreplays.
 * Does nothing if there are no stages.
 */
void replay_update_summary(Replay *rpy);
