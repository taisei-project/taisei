/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "legacy.h"

#include "iostream/iostream_zlib.h"
#include "iostream/iostream_zstd.h"
#include "log.h"

uint8_t replay_legacy_magic_header[REPLAY_MAGIC_HEADER_SIZE] = REPLAY_MAGIC_HEADER;

uint32_t replay_legacy_struct_stage_metadata_checksum(LegacyReplayStage *stg, uint16_t version) {
	uint32_t cs = 0;

	cs += stg->stage;
	cs += stg->rng_seed;
	cs += stg->diff;

	if(version >= REPLAY_STRUCT_VERSION_TS104000_REV1) {
		cs += stg->skip_frames;
	}

	cs += stg->plr_points;
	cs += stg->plr_char;
	cs += stg->plr_shot;
	cs += stg->plr_pos_x;
	cs += stg->plr_pos_y;
	cs += stg->plr_power;
	cs += stg->plr_lives;
	cs += stg->plr_life_fragments;
	cs += stg->plr_bombs;
	cs += stg->plr_bomb_fragments;
	cs += stg->plr_inputflags;

	if(!stg->num_events && stg->events.num_elements) {
		cs += (uint16_t)stg->events.num_elements;
	} else {
		cs += stg->num_events;
	}

	if(version >= REPLAY_STRUCT_VERSION_TS104000_REV1) {
		cs += stg->plr_total_lives_used;
		cs += stg->plr_total_continues_used;
	}

	if(version >= REPLAY_STRUCT_VERSION_TS102000_REV1) {
		cs += stg->plr_total_continues_used;
		cs += stg->flags;
	}

	if(version >= REPLAY_STRUCT_VERSION_TS102000_REV2) {
		cs += stg->plr_graze;
	}

	if(version >= REPLAY_STRUCT_VERSION_TS103000_REV0) {
		cs += stg->plr_point_item_value;
	}

	if(version >= REPLAY_STRUCT_VERSION_TS103000_REV3) {
		cs += stg->plr_points_final;
	}

	log_debug("%08x", cs);
	return cs;
}

SDL_IOStream *replay_legacy_wrap_stream_compress(uint16_t version, SDL_IOStream *io, bool autoclose) {
	if((version & ~REPLAY_VERSION_COMPRESSION_BIT) >= REPLAY_STRUCT_VERSION_TS104000_REV1) {
		return iostream_wrap_zstd_writer(io, -1, 22, autoclose);
	} else {
		return iostream_wrap_zlib_writer(io, IOSTREAM_DEFLATE_LEVEL_DEFAULT, autoclose);
	}
}

SDL_IOStream *replay_legacy_wrap_stream_decompress(uint16_t version, SDL_IOStream *io, bool autoclose) {
	if((version & ~REPLAY_VERSION_COMPRESSION_BIT) >= REPLAY_STRUCT_VERSION_TS104000_REV1) {
		return iostream_wrap_zstd_reader(io, -1, autoclose);
	} else {
		return iostream_wrap_zlib_reader(io, -1, autoclose);
	}
}

void replay_legacy_stage_destroy_events(LegacyReplayStage *stg) {
	dynarray_free_data(&stg->events);
}

void replay_legacy_destroy_events(LegacyReplay *rpy) {
	dynarray_foreach_elem(&rpy->stages, LegacyReplayStage *stg, {
		replay_legacy_stage_destroy_events(stg);
	});
}

void replay_legacy_convert_event(const LegacyReplayEvent *src, ReplayEvent *dst) {
	*dst = (ReplayEvent) {
		.frame = src->frame,
		.type = src->type,
		.value = src->value,
	};
}

void replay_legacy_convert_stage(LegacyReplayStage *src, ReplayStage *dst) {
	dst->plr_pos = CMPLX(src->plr_pos_x, src->plr_pos_y);
	dst->start_time = SDL_SECONDS_TO_NS(src->start_time);
	dst->finish_time = dst->start_time;  // no equivalent
	dst->rng_seed = src->rng_seed;
	dst->flags = src->flags;
	dst->id = src->stage;
	dst->skip_frames = src->skip_frames;
	dst->plr_points = src->plr_points;
	dst->plr_points_final = src->plr_points_final;
	dst->plr_graze = src->plr_graze;
	dst->plr_point_item_value = src->plr_point_item_value;
	dst->plr_bomb_fragments = src->plr_bomb_fragments;
	dst->plr_life_fragments = src->plr_life_fragments;
	dst->plr_power = src->plr_power;
	dst->plr_lives = src->plr_lives;
	dst->plr_bombs = src->plr_bombs;
	dst->plr_char = src->plr_char;
	dst->plr_shot = src->plr_shot;
	dst->plr_inputflags = src->plr_inputflags;
	dst->plr_stage_bombs_used_final = src->plr_stage_bombs_used_final;
	dst->plr_stage_continues_used_final = src->plr_stage_continues_used_final;
	dst->plr_stage_lives_used_final = src->plr_stage_lives_used_final;
	dst->plr_total_bombs_used = src->plr_total_bombs_used;
	dst->plr_total_continues_used = src->plr_total_continues_used;
	dst->plr_total_lives_used = src->plr_total_lives_used;
	dst->difficulty = src->diff;

	dynarray_ensure_capacity(&dst->events, src->events.num_elements);
	dynarray_foreach_elem(&src->events, LegacyReplayEvent *evt, {
		replay_legacy_convert_event(evt, dynarray_append(&dst->events));
	});
	dynarray_free_data(&src->events);
}

void replay_legacy_convert(LegacyReplay *src, Replay *dst) {
	dst->name = src->playername;
	src->playername = NULL;

	dst->summary.flags = src->flags;
	dst->game_version = src->game_version;
	dst->parser_meta.legacy_version = src->version;

	dynarray_ensure_capacity(&dst->stages, src->stages.num_elements);
	dynarray_foreach_elem(&src->stages, LegacyReplayStage *stg, {
		replay_legacy_convert_stage(stg, dynarray_append(&dst->stages, {}));
	});
	dynarray_free_data(&src->stages);

	replay_update_summary(dst);
}
