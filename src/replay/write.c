/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "iostream/iostream_zstd.h"
#include "replay.h"
#include "wireformat.h"

#include "log.h"
#include "memory/scratch.h"
#include "util/riff/writer.h"

DIAGNOSTIC(ignored "-Wgnu-variable-sized-type-not-at-end")

#define CHECK_OR(expr, onfail) ({ \
	auto _result = (expr); \
	if(UNLIKELY(!_result)) { onfail; return false; } \
	_result; \
})

#define CHECK(expr) CHECK_OR((expr), (void)0)

INLINE void release_chunk(RIFFWriterChunk **chunk) {
	riff_writer_release_chunk(*chunk);
	*chunk = NULL;
}

static bool replay_write_stage(RIFFWriter *w, ReplayStage *stg, uint events_offset) {
	ReplayWireChunk_STGD cdata_STGD = {
		.start_time = stg->start_time,
		.finish_time = stg->finish_time,
		.rng_seed = stg->rng_seed,
		.events_offset = events_offset,
		.events_num = stg->events.num_elements,
		.flags = stg->flags,
		.skip_frames = stg->skip_frames,
		.difficulty = stg->difficulty,
		.plr_pos = replay_cmplx_to_wire(stg->plr_pos),
		.plr_points = stg->plr_points,
		.plr_points_final = stg->plr_points_final,
		.plr_point_item_value = stg->plr_point_item_value,
		.plr_graze = stg->plr_graze,
		.plr_power = stg->plr_power,
		.plr_life_fragments = stg->plr_life_fragments,
		.plr_bomb_fragments = stg->plr_bomb_fragments,
		.plr_lives = stg->plr_lives,
		.plr_bombs = stg->plr_bombs,
		.plr_char = stg->plr_char,
		.plr_shot = stg->plr_shot,
		.plr_inputflags = stg->plr_inputflags,
		.plr_stage_bombs_used_final = stg->plr_stage_bombs_used_final,
		.plr_stage_continues_used_final = stg->plr_stage_continues_used_final,
		.plr_stage_lives_used_final = stg->plr_stage_lives_used_final,
		.plr_total_bombs_used = stg->plr_total_bombs_used,
		.plr_total_continues_used = stg->plr_total_continues_used,
		.plr_total_lives_used = stg->plr_total_lives_used,
	};

	return riff_writer_add_chunk(w, 'STGD', sizeof(cdata_STGD), &cdata_STGD);
}

static bool replay_write_events(SDL_IOStream *io, Replay *rpy, uint num_events) {
	size_t stride = num_events;
	size_t buffer_size = 4 * stride * sizeof(uint16_t);

	if(UNLIKELY(buffer_size >= INT32_MAX)) {
		log_error("Too many events in replay");
		assert(0);
		return false;
	}

	uint16_t *buffer = mem_alloc(buffer_size);

	uint32_t prev_frame = 0;
	uint i = 0;

	dynarray_foreach_elem(&rpy->stages, ReplayStage *stg, {
		dynarray_foreach_elem(&stg->events, ReplayEvent *evt, {
			uint32_t dframe = evt->frame - prev_frame;

			buffer[i + 0 * stride] = SDL_Swap16LE((uint16_t)(dframe >> 16));
			buffer[i + 1 * stride] = SDL_Swap16LE((uint16_t)(dframe & 0xffff));
			buffer[i + 2 * stride] = SDL_Swap16LE(evt->type);
			buffer[i + 3 * stride] = SDL_Swap16LE(evt->value);

			prev_frame = evt->frame;
			++i;
		});
	});

	int64_t p0 = SDL_TellIO(io);

	auto ok = iostream_write_zstd(io, 22, buffer_size, buffer);
	mem_free(buffer);

	int64_t p1 = SDL_TellIO(io);
	uint32_t csize = p1 - p0;

	log_debug("%u / %u = %.2f%% compression ratio",
		csize, (uint32_t)buffer_size, (100.0 * csize) / buffer_size
	);

	return ok;
}

static bool replay_write_internal(MemArena *arena, Replay *rpy, SDL_IOStream *io) {
	uint num_stages = rpy->stages.num_elements;
	CHECK_OR(num_stages > 0, log_error("Replay is empty"));

	int64_t base_ofs = SDL_TellIO(io);
	CHECK_OR(base_ofs >= 0, log_sdl_error(LOG_ERROR, "SDL_TellIO"));

	auto w = CHECK(riff_writer_begin(arena, io));
	auto main = CHECK(riff_writer_begin_list_chunk(w, 'RIFF', REPLAY_RIFF_ID, RIFF_SIZE_UNKNOWN));

	struct {
		ReplayWireChunk_GAME head;
		char id[sizeof(REPLAY_TAISEI_GAME_ID)];
	} cdata_GAME = {
		.head.version = SDL_Swap64LE(taisei_version_to_u64(&rpy->game_version)),
		.id = REPLAY_TAISEI_GAME_ID,
	};

	CHECK(riff_writer_add_chunk(w, 'GAME', sizeof(cdata_GAME), &cdata_GAME));

	ReplayWireChunk_CIDX cdata_CIDX = {};
	auto c_CIDX = CHECK(riff_writer_reserve_chunk(w, 'CIDX', sizeof(cdata_CIDX)));

	ReplayWireChunk_SUMM cdata_SUMM = {
		.flags = SDL_Swap32LE(rpy->summary.flags),
		.start_time = replay_time_to_wire(rpy->summary.start_time),
		.finish_time = replay_time_to_wire(rpy->summary.finish_time),
		.final_score = SDL_Swap64LE(rpy->summary.final_score),
		.difficulty = rpy->summary.difficulty,
		.plr_char = rpy->summary.plr_char,
		.plr_shot = rpy->summary.plr_shot,
	};

	CHECK(riff_writer_add_chunk(w, 'SUMM', sizeof(cdata_SUMM), &cdata_SUMM));
	CHECK(riff_writer_add_chunk(w, 'NAME', strlen(rpy->name), rpy->name));

	auto ids = ARENA_ALLOC_ARRAY(arena, num_stages, uint16_t);
	dynarray_foreach(&rpy->stages, uint i, ReplayStage *stg, {
		ids[i] = SDL_Swap16LE(stg->id);
	});
	CHECK(riff_writer_add_chunk(w, 'StID', num_stages * sizeof(uint16_t), ids));

	int64_t stgs_ofs = SDL_TellIO(io);
	CHECK_OR(stgs_ofs >= 0, log_sdl_error(LOG_ERROR, "SDL_TellIO"));

	auto c_STGs = CHECK(riff_writer_begin_list_chunk(w, 'LIST', 'STGs', RIFF_SIZE_UNKNOWN));

	uint64_t total_num_events = 0;
	dynarray_foreach_elem(&rpy->stages, ReplayStage *stg, {
		CHECK(replay_write_stage(w, stg, total_num_events));
		total_num_events += stg->events.num_elements;
	});

	if(UNLIKELY(total_num_events >= INT32_MAX)) {
		log_error("Too many events in replay");
		return false;
	}

	CHECK(riff_writer_end_chunk(c_STGs));
	release_chunk(&c_STGs);

	int64_t zevt_ofs = SDL_TellIO(io);
	CHECK_OR(zevt_ofs >= 0, log_sdl_error(LOG_ERROR, "SDL_TellIO"));

	auto c_ZEVT = CHECK(riff_writer_begin_chunk(w, 'ZEVT', RIFF_SIZE_UNKNOWN));
	CHECK(SDL_WriteU32LE(io, total_num_events));
	CHECK(replay_write_events(io, rpy, total_num_events));
	CHECK(riff_writer_end_chunk(c_ZEVT));

	CHECK(riff_writer_end_chunk(main));

	cdata_CIDX.ofs_chunk_STGs = SDL_Swap32LE((uint32_t)(stgs_ofs - base_ofs));
	cdata_CIDX.ofs_chunk_ZEVT = SDL_Swap32LE((uint32_t)(zevt_ofs - base_ofs));
	CHECK(riff_writer_replace_chunk(c_CIDX, sizeof(cdata_CIDX), &cdata_CIDX));

	SDL_FlushIO(io);
	return true;
}

bool replay_write(Replay *rpy, SDL_IOStream *file) {
	return WITH_SCRATCH(s, replay_write_internal(s, rpy, file));
}
