/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "legacy/legacy.h"
#include "replay.h"
#include "wireformat.h"

#include "iostream/iostream_segment.h"
#include "log.h"
#include "memory/scratch.h"
#include "util/io.h"
#include "util/riff/parser.h"

DIAGNOSTIC(ignored "-Wgnu-variable-sized-type-not-at-end")

typedef enum {
	READ_OK,
	READ_NOT_RIFF,
	READ_ERROR,
} ReadStatus;

typedef struct ReplayReadContext {
	MemArena *arena;
	SDL_IOStream *io;
	Replay *rpy;
	RIFFParser *parser;
	int64_t base_ofs;
	ReplayReadMode mode;
} ReplayReadContext;

#define CHECK_OR(expr, onfail) ({ \
	auto _result = (expr); \
	if(UNLIKELY(!_result)) { onfail; return false; } \
	_result; \
})

#define CHECK(expr) CHECK_OR((expr), (void)0)

#define replay_read_log(lvl, ctx, fmt, ...) \
	log_custom((lvl), "%s: " fmt, iostream_get_name((ctx)->io), ##__VA_ARGS__) \

#define replay_read_error(ctx, fmt, ...) replay_read_log(LOG_ERROR, ctx, fmt, ##__VA_ARGS__)
#define replay_read_warn(ctx, fmt, ...)  replay_read_log(LOG_WARN,  ctx, fmt, ##__VA_ARGS__)

static bool replay_read_io_seek(ReplayReadContext *ctx, uint32_t ofs) {
	int64_t base = ctx->base_ofs;
	int64_t target = base + ofs;
	int64_t pos = SDL_SeekIO(ctx->io, target, SDL_IO_SEEK_SET);

	if(UNLIKELY(pos < 0)) {
		replay_read_error(ctx, "SDL_SeekIO() failed: %s", SDL_GetError());
		return false;
	}

	if(UNLIKELY(pos != target)) {
		replay_read_error(ctx, "Unexpected position after seek: %"PRIi64" != %"PRIi64, pos, target);
		return false;
	}

	return true;
}

#define replay_read_io_seek_to_chunk(ctx, chunk_ofs) ({ \
	assert((chunk_ofs) != 0); \
	replay_read_io_seek((ctx), (chunk_ofs)); \
})

static bool replay_read_io_read(ReplayReadContext *ctx, size_t size, void *buf) {
	size_t read = SDL_ReadIO(ctx->io, buf, size);

	if(LIKELY(read == size)) {
		return true;
	}

	auto status = SDL_GetIOStatus(ctx->io);

	switch(status) {
		case SDL_IO_STATUS_ERROR:
			replay_read_error(ctx, "SDL_ReadIO() failed: %s", SDL_GetError());
			break;

		case SDL_IO_STATUS_EOF:
			replay_read_error(ctx, "Unexpected EOF");
			break;

		default:
			replay_read_error(ctx, "Read %zu bytes, %zu expected; status = %u", read, size, status);
			break;
	}

	return false;
}

static bool replay_read_GAME(ReplayReadContext *ctx) {
	struct {
		ReplayWireChunk_GAME head;
		char id[sizeof(REPLAY_TAISEI_GAME_ID)];
	} data;

	RIFFParserChunk chunk;
	CHECK(riff_parser_expect_chunk_min_size(
		ctx->parser, 'GAME', &chunk, sizeof(data.head))  == RIFF_PARSER_OK);
	CHECK_OR(chunk.data_size != sizeof(data),
		replay_read_error(ctx, "Replay is for a different game"));
	CHECK(replay_read_io_read(ctx, sizeof(data), &data));
	CHECK_OR(memcmp(&data.id, REPLAY_TAISEI_GAME_ID, sizeof(data.id)),
		replay_read_error(ctx, "Replay is for a different game"));
	ctx->rpy->game_version = taisei_version_from_u64(SDL_Swap64LE(data.head.version));

	return true;
}

static bool replay_read_CIDX(ReplayReadContext *ctx) {
	ReplayWireChunk_CIDX data = {};
	RIFFParserChunk chunk;

	CHECK(riff_parser_expect_chunk_min_size(ctx->parser, 'CIDX', &chunk,
		offsetof(typeof(data), _marker_min_size)) == RIFF_PARSER_OK);

	if(UNLIKELY(chunk.data_size) != sizeof(data)) {
		replay_read_warn(ctx, "Unexpected chunk index size: %u != %u",
			chunk.data_size, (uint)sizeof(data));
	}

	uint32_t read_size = min(sizeof(data), chunk.data_size);
	CHECK(replay_read_io_read(ctx, read_size, &data));

	ctx->rpy->parser_meta.ofs_chunk_STGs = SDL_Swap32LE(data.ofs_chunk_STGs);
	ctx->rpy->parser_meta.ofs_chunk_ZEVT = SDL_Swap32LE(data.ofs_chunk_ZEVT);

	return true;
}

static bool replay_read_SUMM(ReplayReadContext *ctx) {
	ReplayWireChunk_SUMM data = {};
	RIFFParserChunk chunk;

	CHECK(riff_parser_expect_chunk_min_size(ctx->parser, 'SUMM', &chunk,
		offsetof(typeof(data), _marker_min_size)) == RIFF_PARSER_OK);

	if(UNLIKELY(chunk.data_size) != sizeof(data)) {
		replay_read_warn(ctx, "Unexpected summary size: %u != %u",
			chunk.data_size, (uint)sizeof(data));
	}

	uint32_t read_size = min(sizeof(data), chunk.data_size);
	CHECK(replay_read_io_read(ctx, read_size, &data));

	ctx->rpy->summary = (typeof(ctx->rpy->summary)) {
		.flags = SDL_Swap32LE(data.flags),
		.start_time = replay_time_from_wire(data.start_time),
		.finish_time = replay_time_from_wire(data.finish_time),
		.final_score = SDL_Swap32LE(data.final_score),
		.plr_char = data.plr_char,
		.plr_shot = data.plr_shot,
		.difficulty = data.difficulty,
	};

	return true;
}

static bool replay_read_NAME(ReplayReadContext *ctx) {
	const uint max_len = 255;
	RIFFParserChunk chunk;

	CHECK(riff_parser_expect_chunk(ctx->parser, 'NAME', &chunk) == RIFF_PARSER_OK);

	if(UNLIKELY(chunk.data_size) > max_len) {
		replay_read_warn(ctx, "Name is too long, truncating to %u bytes", max_len);
	}

	uint len = min(max_len, chunk.data_size);
	ctx->rpy->name = mem_realloc(ctx->rpy->name, len + 1);
	CHECK(replay_read_io_read(ctx, len, ctx->rpy->name));
	// TODO maybe validate UTF-8

	return true;
}

static bool replay_read_StID(ReplayReadContext *ctx) {
	ReplayWireChunk_StID *data;
	RIFFParserChunk chunk;

	CHECK(riff_parser_expect_chunk(ctx->parser, 'StID', &chunk) == RIFF_PARSER_OK);

	const size_t id_size = sizeof(data->stage_id[0]);
	uint num_stages = chunk.data_size / id_size;

	CHECK_OR(chunk.data_size == num_stages * id_size,
		replay_read_error(ctx, "Invalid stage IDs chunk size: %u", chunk.data_size));
	CHECK_OR(num_stages > 0,
		replay_read_error(ctx, "No stages in replay"));
	CHECK_OR(num_stages < INT16_MAX,
		replay_read_error(ctx, "Too many stages in replay: %u", num_stages));

	data = marena_alloc_array(ctx->arena, num_stages, id_size);
	CHECK(replay_read_io_read(ctx, num_stages * id_size, data));

	ctx->rpy->stages.num_elements = 0;
	dynarray_ensure_capacity(&ctx->rpy->stages, num_stages);

	for(uint i = 0; i < num_stages; ++i) {
		auto stg = dynarray_append(&ctx->rpy->stages);
		stg->id = SDL_Swap16LE(data->stage_id[i]);
	}

	return true;
}

static bool replay_read_STGD(ReplayReadContext *ctx, uint idx, ReplayStage *stg) {
	ReplayWireChunk_STGD data = {};
	RIFFParserChunk chunk;

	CHECK(riff_parser_expect_chunk_min_size(ctx->parser, 'STGD', &chunk,
		offsetof(typeof(data), _marker_min_size)) == RIFF_PARSER_OK);

	uint expect_size = sizeof(data);
	uint read_size = min(expect_size, chunk.data_size);

	if(UNLIKELY(expect_size != chunk.data_size)) {
		replay_read_warn(ctx, "Stage #%i data has unexpected size: %u != %u", idx, expect_size, chunk.data_size);
	}

	CHECK(replay_read_io_read(ctx, read_size, &data));

	assert(!stg->events.data);
	dynarray_free_data(&stg->events);

	*stg = (ReplayStage) {
		.id = stg->id,

		.plr_pos = replay_cmplx_from_wire(data.plr_pos),

		.finish_time = replay_time_from_wire(data.finish_time),
		.start_time = replay_time_from_wire(data.start_time),

		.plr_points = SDL_Swap64LE(data.plr_points),
		.plr_points_final = SDL_Swap64LE(data.plr_points_final),
		.rng_seed = SDL_Swap64LE(data.rng_seed),

		.events_num = SDL_Swap32LE(data.events_num),
		.events_ofs = SDL_Swap32LE(data.events_offset),
		.flags = SDL_Swap32LE(data.flags),
		.plr_graze = SDL_Swap32LE(data.plr_graze),
		.plr_point_item_value = SDL_Swap32LE(data.plr_point_item_value),

		.plr_bomb_fragments = SDL_Swap16LE(data.plr_bomb_fragments),
		.plr_life_fragments = SDL_Swap16LE(data.plr_life_fragments),
		.plr_power = SDL_Swap16LE(data.plr_power),
		.skip_frames = SDL_Swap16LE(data.skip_frames),

		.difficulty = data.difficulty,
		.plr_bombs = data.plr_bombs,
		.plr_char = data.plr_char,
		.plr_inputflags = data.plr_inputflags,
		.plr_lives = data.plr_lives,
		.plr_shot = data.plr_shot,
		.plr_stage_bombs_used_final = data.plr_stage_bombs_used_final,
		.plr_stage_continues_used_final = data.plr_stage_continues_used_final,
		.plr_stage_lives_used_final = data.plr_stage_lives_used_final,
		.plr_total_bombs_used = data.plr_total_bombs_used,
		.plr_total_continues_used = data.plr_total_continues_used,
		.plr_total_lives_used = data.plr_total_lives_used,
	};

	if(UNLIKELY(!isfinite(re(stg->plr_pos)) || !isfinite(re(stg->plr_pos)))) {
		replay_read_error(ctx, "Invalid player position in Stage #%i", idx);
		return false;
	}

	return true;
};

static bool replay_read_STGs(ReplayReadContext *ctx) {
	auto list = CHECK(riff_parser_expect_and_enter_list(ctx->parser, NULL, 'LIST', 'STGs'));
	uint num_stages = ctx->rpy->stages.num_elements;

	for(uint i = 0; i < num_stages; ++i) {
		CHECK(replay_read_STGD(ctx, i, dynarray_get_ptr(&ctx->rpy->stages, i)));
	}

	RIFFParserChunk ch;
	auto status = riff_parser_next_chunk(ctx->parser, &ch);
	riff_parser_leave_list(ctx->parser, list);

	CHECK(status != RIFF_PARSER_ERROR);

	if(UNLIKELY(status != RIFF_PARSER_END)) {
		replay_read_warn(ctx, "Excess data in stage details list ignored");
	}

	return true;
}

static bool replay_read_ZEVT(ReplayReadContext *ctx) {
	replay_read_error(ctx, "TODO not implemented");
	return false;
}

static bool replay_read_basic(ReplayReadContext *ctx) {
	if(ctx->mode & REPLAY_READ_BASIC) {
		CHECK(replay_read_GAME(ctx));
		CHECK(replay_read_CIDX(ctx));
		CHECK(replay_read_SUMM(ctx));
		CHECK(replay_read_NAME(ctx));
		CHECK(replay_read_StID(ctx));
	}

	return true;
}

static bool replay_read_indexed(ReplayReadContext *ctx) {
	if(ctx->mode & REPLAY_READ_STAGES) {
		assert(ctx->rpy->stages.data != NULL);
		CHECK(replay_read_io_seek_to_chunk(ctx, ctx->rpy->parser_meta.ofs_chunk_STGs));
		ctx->parser = NOT_NULL(riff_parser_begin(ctx->arena, ctx->io));
		CHECK(replay_read_STGs(ctx));
	}

	if(ctx->mode & REPLAY_READ_EVENTS) {
		CHECK(replay_read_io_seek_to_chunk(ctx, ctx->rpy->parser_meta.ofs_chunk_ZEVT));
		ctx->parser = NOT_NULL(riff_parser_begin(ctx->arena, ctx->io));
		CHECK(replay_read_ZEVT(ctx));
	}

	return true;
}

static ReadStatus replay_read_riff(
	MemArena *arena, Replay *rpy, SDL_IOStream *io, ReplayReadMode mode
) {
	ReplayReadContext ctx = {
		.arena = arena,
		.io = io,
		.rpy = rpy,
		.mode = mode,
		.parser = NOT_NULL(riff_parser_begin(arena, io)),
	};

	RIFFParserChunk riff_chunk;
	auto riff = riff_parser_expect_and_enter_list(ctx.parser, &riff_chunk, 'RIFF', REPLAY_RIFF_ID);
	CHECK_OR(riff != NULL, { return READ_NOT_RIFF; });
	ctx.base_ofs = riff_chunk.chunk_offset;
	CHECK_OR(replay_read_basic(&ctx), { return READ_ERROR; });
	riff_parser_leave_list(ctx.parser, riff);
	CHECK_OR(replay_read_indexed(&ctx), { return READ_ERROR; });

	return true;
}

bool replay_read(Replay *rpy, SDL_IOStream *file, ReplayReadMode mode) {
	int64_t init_ofs = SDL_TellIO(file);

	if(UNLIKELY(init_ofs < 0)) {
		auto wrapper = iostream_wrap_segment(file, 0, -1, false);  // RIFF parser expects TellIO to work
		ReadStatus status = WITH_SCRATCH(s, replay_read_riff(s, rpy, file, mode));
		SDL_CloseIO(wrapper);

		switch(status) {
			case READ_OK:
				return true;

			case READ_NOT_RIFF:
				log_error("%s: Not a RIFF file", iostream_get_name(file));
				// We can't seek backwards here, don't try legacy format
				SDL_FALLTHROUGH;

			case READ_ERROR:
				return false;
		}

		UNREACHABLE;
	}

	if(mode & REPLAY_READ_BASIC) {
		mode |= REPLAY_READ_STAGES;
	}

	ReadStatus status = WITH_SCRATCH(s, replay_read_riff(s, rpy, file, mode));

	switch(status) {
		case READ_OK:
			return true;

		case READ_ERROR:
			return false;

		case READ_NOT_RIFF:
			// May be a pre-v1.5 replay, try the legacy format.
			break;
	}

	int64_t ofs = SDL_SeekIO(file, init_ofs, SDL_IO_SEEK_SET);

	if(UNLIKELY(ofs < 0)) {
		log_sdl_error(LOG_ERROR, "SDL_SeekIO");
		return false;
	}

	LegacyReplay lrpy = {};

	if((mode & REPLAY_READ_EVENTS) && !(mode & REPLAY_READ_STAGES)) {
		mode |= REPLAY_READ_STAGES;
		replay_reset(rpy);
	}

	bool ok = replay_legacy_read(&lrpy, file, mode);

	if(ok) {
		replay_legacy_convert(&lrpy, rpy);
	}

	return ok;
}
