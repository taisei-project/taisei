/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2027, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2027, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "stage.h"

#include "plrmodes.h"

ReplayStage *replay_stage_new(Replay *rpy, StageInfo *stage, uint64_t start_time, uint64_t seed, Difficulty diff, Player *plr) {
	ReplayStage *s = dynarray_append(&rpy->stages, {});

	dynarray_ensure_capacity(&s->events, 256);  // TODO tune

	s->id = stage->id;
	s->start_time = start_time;
	s->rng_seed = seed;
	s->difficulty = diff;

	s->plr_pos = plr->pos;
	s->plr_points = plr->points;
	s->plr_char = plr->mode->character->id;
	s->plr_shot = plr->mode->shot_mode;
	s->plr_lives = plr->lives;
	s->plr_life_fragments = plr->life_fragments;
	s->plr_bombs = plr->bombs;
	s->plr_bomb_fragments = plr->bomb_fragments;
	s->plr_power = plr->power_stored;
	s->plr_graze = plr->graze;
	s->plr_point_item_value = plr->point_item_value;
	s->plr_inputflags = plr->inputflags;

	#define _copy_stat(type, statname, statidx) \
		s->stat_initial_##statname = min(plr->stats.total.counters[statidx], (type)~0);

	REPLAY_STATS(_copy_stat)
	#undef _copy_stat

	log_debug("Created a new stage %p in replay %p", (void*)s, (void*)rpy);
	return s;
}

void replay_stage_sync_player_state(ReplayStage *stg, Player *plr) {
	plr->points = stg->plr_points;
	plr->mode = plrmode_find(stg->plr_char, stg->plr_shot);
	plr->pos = stg->plr_pos;
	plr->lives = stg->plr_lives;
	plr->life_fragments = stg->plr_life_fragments;
	plr->bombs = stg->plr_bombs;
	plr->bomb_fragments = stg->plr_bomb_fragments;
	plr->power_stored = stg->plr_power;
	plr->graze = stg->plr_graze;
	plr->point_item_value = stg->plr_point_item_value;
	plr->inputflags = stg->plr_inputflags;

	#define _copy_stat(type, statname, statidx) \
		plr->stats.total.counters[statidx] = stg->stat_initial_##statname;

	REPLAY_STATS(_copy_stat)
	#undef _copy_stat
}

void replay_stage_update_final_stats(ReplayStage *stg, const Stats *stats) {
	#define _copy_stat(type, statname, statidx) \
		stg->stat_delta_##statname = min(stats->stage.counters[statidx], (type)~0);

	REPLAY_STATS(_copy_stat)
	#undef _copy_stat
}

void replay_stage_event(ReplayStage *stg, uint32_t frame, uint8_t type, uint16_t value) {
	dynarray_size_t old_capacity = stg->events.capacity;

	dynarray_append(&stg->events, {
		.frame = frame,
		.type = type,
		.value = value,
	});

	if(stg->events.capacity > old_capacity && stg->events.capacity > UINT16_MAX) {
		log_error("Too many events in replay; saving WILL FAIL!");
	}

	if(type == EV_OVER) {
		log_debug("The replay is OVER");
	}
}

void replay_stage_destroy_events(ReplayStage *stg) {
	dynarray_free_data(&stg->events);
}
