/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "iostream/iostream_zstd.h"
#include "legacy/legacy.h"
#include "replay.h"
#include "util/byteswap.h"
#include "wireformat.h"

#include "iostream/iostream_segment.h"
#include "log.h"
#include "memory/scratch.h"
#include "util/io.h"
#include "util/riff/parser.h"

DIAGNOSTIC_CLANG(ignored "-Wgnu-variable-sized-type-not-at-end")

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
	ReplayReadMode mode;
	uint32_t num_events_expected;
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

#define MAX_EVENTS (UINT32_MAX / (4 * sizeof(uint16_t)))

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
		char id[sizeof(REPLAY_TAISEI_GAME_ID) - 1];
	} data;

	RIFFParserChunk chunk;

	CHECK(riff_parser_expect_chunk(ctx->parser, 'GAME', &chunk,
		&(RIFFParserExpectParams) { .size = sizeof(data.head), }) == RIFF_PARSER_OK);

	CHECK_OR(chunk.data_size == sizeof(data),
		replay_read_error(ctx, "Replay is for a different game"));

	CHECK(replay_read_io_read(ctx, sizeof(data), &data));

	CHECK_OR(!memcmp(&data.id, REPLAY_TAISEI_GAME_ID, sizeof(data.id)),
		replay_read_error(ctx, "Replay is for a different game"));

	ctx->rpy->game_version = taisei_version_from_u64(SDL_Swap64LE(data.head.version));

	return true;
}

static bool replay_read_NAME(ReplayReadContext *ctx) {
	const uint max_len = 255;
	RIFFParserChunk chunk;

	CHECK(riff_parser_expect_chunk(ctx->parser, 'NAME', &chunk,
		&(RIFFParserExpectParams) { .skip = true }) == RIFF_PARSER_OK);

	if(UNLIKELY(chunk.data_size > max_len)) {
		replay_read_warn(ctx, "Name is too long, truncating to %u bytes", max_len);
	}

	uint len = min(max_len, chunk.data_size);
	ctx->rpy->name = mem_realloc(ctx->rpy->name, len + 1);
	CHECK(replay_read_io_read(ctx, len, ctx->rpy->name));
	ctx->rpy->name[len] = 0;
	// TODO maybe validate UTF-8

	return true;
}

static bool replay_read_STGD(ReplayReadContext *ctx, uint idx, RIFFParserStatus *status) {
	ReplayWireChunk_STGD data = {};
	RIFFParserChunk chunk;

	*status = riff_parser_expect_chunk(ctx->parser, 'STGD', &chunk,
		&(RIFFParserExpectParams) {
			.size = offsetof(typeof(data), _marker_min_size),
			.end_ok = true,
			.skip = true,
		});

	CHECK(*status != RIFF_PARSER_ERROR);

	if(*status == RIFF_PARSER_END) {
		return true;
	}

	uint expect_size = sizeof(data);
	uint read_size = min(expect_size, chunk.data_size);

	if(UNLIKELY(expect_size != chunk.data_size)) {
		replay_read_warn(ctx, "Stage #%i data has unexpected size: %u != %u", idx, expect_size, chunk.data_size);
	}

	CHECK(replay_read_io_read(ctx, read_size, &data));

	cmplx plr_pos = replay_cmplx_from_wire(data.plr_pos);

	if(UNLIKELY(!isfinite(re(plr_pos)) || !isfinite(im(plr_pos)))) {
		replay_read_error(ctx, "Invalid player position in Stage #%i", idx);
		return false;
	}

	uint32_t num_events = LE(data.num_events);
	uint32_t num_events_capacity = MAX_EVENTS - ctx->num_events_expected;

	if(UNLIKELY(num_events_capacity > num_events_capacity)) {
		replay_read_error(ctx, "Too many events in replay");
		return false;
	}

	ctx->num_events_expected += num_events;

	*dynarray_append(&ctx->rpy->stages) = (ReplayStage) {
		.start_time = replay_time_from_wire(data.start_time),
		.finish_time = replay_time_from_wire(data.finish_time),
		.rng_seed = LE(data.rng_seed),
		.events_num = num_events,
		.flags = LE(data.flags),
		.id = LE(data.id),
		.skip_frames = LE(data.skip_frames),
		.plr_pos = plr_pos,
		.plr_points = LE(data.plr_points),
		.plr_points_final = LE(data.plr_points_final),
		.plr_point_item_value = LE(data.plr_point_item_value),
		.plr_graze = LE(data.plr_graze),
		.plr_power = LE(data.plr_power),
		.plr_life_fragments = LE(data.plr_life_fragments),
		.plr_bomb_fragments = LE(data.plr_bomb_fragments),
		.plr_lives = LE(data.plr_lives),
		.plr_bombs = LE(data.plr_bombs),
		.plr_char = LE(data.plr_char),
		.plr_shot = LE(data.plr_shot),
		.plr_inputflags = LE(data.plr_inputflags),
		.plr_stage_bombs_used_final = LE(data.plr_stage_bombs_used_final),
		.plr_stage_continues_used_final = LE(data.plr_stage_continues_used_final),
		.plr_stage_lives_used_final = LE(data.plr_stage_lives_used_final),
		.plr_total_bombs_used = LE(data.plr_total_bombs_used),
		.plr_total_continues_used = LE(data.plr_total_continues_used),
		.plr_total_lives_used = LE(data.plr_total_lives_used),
		.difficulty = LE(data.difficulty),
	};

	return true;
}

static bool replay_parse_STGs(ReplayReadContext *ctx) {
	RIFFParserStatus status;
	for(uint i = 0;; ++i) {
		CHECK(replay_read_STGD(ctx, i, &status));

		if(status == RIFF_PARSER_END) {
			break;
		}
	}

	return true;
}

static bool replay_read_STGs(ReplayReadContext *ctx) {
	RIFFParserChunk chunk;
	auto list = CHECK(riff_parser_expect_and_enter_list(
		ctx->parser, &chunk, 'LIST', 'STGs', &(RIFFParserExpectParams) {
			.skip = true,
		}));

	// May be wrong if the replay's STGD chunks are of a different size,
	// but that's ok, this is just a dynarray reservation hint.
	uint num_stages_guessed = min(64, chunk.data_size / sizeof(ReplayWireChunk_STGD));

	assert(ctx->rpy->stages.num_elements == 0);
	dynarray_ensure_capacity(&ctx->rpy->stages, num_stages_guessed);

	bool ok = replay_parse_STGs(ctx);
	riff_parser_leave_list(ctx->parser, list);
	CHECK(ok);

	if(UNLIKELY(ctx->rpy->stages.num_elements == 0)) {
		replay_read_error(ctx, "No stages in replay");
		return false;
	}

	return true;
}

static bool replay_parse_ZEVT(
	ReplayReadContext *ctx, uint32_t num_events, size_t buffer_size, uint16_t *buffer
) {
	CHECK(replay_read_io_read(ctx, buffer_size, buffer));

	uint32_t e = 0;
	uint32_t prev_frame = 0;
	size_t stride = num_events;

	dynarray_foreach_elem(&ctx->rpy->stages, ReplayStage *stg, {
		stg->events.num_elements = 0;
		dynarray_ensure_capacity(&stg->events, stg->events_num);

		while(stg->events.num_elements < stg->events_num) {
			assert(e < num_events);

			uint16_t dframe_hi = LE(buffer[e + 0 * stride]);
			uint16_t dframe_lo = LE(buffer[e + 1 * stride]);
			uint16_t e_type    = LE(buffer[e + 2 * stride]);
			uint16_t e_value   = LE(buffer[e + 3 * stride]);

			uint32_t e_frame = prev_frame + ((dframe_hi << 16) | dframe_lo);
			prev_frame = e_frame;

			dynarray_append(&stg->events, (ReplayEvent) {
				.frame = e_frame,
				.type = e_type,
				.value = e_value,
			});

			++e;
		}
	});

	return true;
}

static bool replay_read_ZEVT(ReplayReadContext *ctx) {
	ReplayWireChunk_ZEVT data;
	RIFFParserChunk chunk;

	CHECK(riff_parser_expect_chunk(ctx->parser, 'ZEVT', &chunk,
		&(RIFFParserExpectParams) {
			.size = sizeof(data),
			.skip = true,
			.skip_silent = !(ctx->mode & REPLAY_READ_META),
		}) == RIFF_PARSER_OK);

	CHECK(replay_read_io_read(ctx, sizeof(data), &data));
	data.num_events = LE(data.num_events);

	if(UNLIKELY(data.num_events != ctx->num_events_expected)) {
		replay_read_error(ctx, "Expected %u events, got %u",
			ctx->num_events_expected, data.num_events);
		return false;
	}

	size_t buffer_size = 4 * data.num_events * sizeof(uint16_t);
	uint16_t *buffer = mem_alloc(buffer_size);

	auto prev_io = ctx->io;
	ctx->io = iostream_wrap_zstd_reader(ctx->io, buffer_size, false);
	bool ok = replay_parse_ZEVT(ctx, data.num_events, buffer_size, buffer);
	SDL_CloseIO(ctx->io);
	ctx->io = prev_io;
	mem_free(buffer);
	CHECK(ok);

	return true;
}

static bool replay_read_riff_parse(ReplayReadContext *ctx) {
	if(ctx->mode & REPLAY_READ_META) {
		CHECK(replay_read_GAME(ctx));
		CHECK(replay_read_NAME(ctx));
		CHECK(replay_read_STGs(ctx));
	} else {
		assert(ctx->rpy->stages.data != NULL);

		dynarray_foreach_elem(&ctx->rpy->stages, ReplayStage *stg, {
			ctx->num_events_expected += stg->events_num;
		});
	}

	if(ctx->mode & REPLAY_READ_EVENTS) {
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
	auto riff = riff_parser_expect_and_enter_list(ctx.parser, &riff_chunk, 'RIFF', REPLAY_RIFF_ID, NULL);
	CHECK_OR(riff != NULL, { return READ_NOT_RIFF; });
	bool ok = replay_read_riff_parse(&ctx);
	riff_parser_leave_list(ctx.parser, riff);

	replay_update_summary(rpy);

	if(UNLIKELY(!ok)) {
		return READ_ERROR;
	}

	return READ_OK;
}

bool replay_read(Replay *rpy, SDL_IOStream *file, ReplayReadMode mode) {
	int64_t init_ofs = SDL_TellIO(file);

	if(UNLIKELY(init_ofs < 0)) {
		auto wrapper = iostream_wrap_segment(file, 0, -1, false);  // RIFF parser expects TellIO to work
		ReadStatus status = WITH_SCRATCH(s, replay_read_riff(s, rpy, wrapper, mode));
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

	if((mode & REPLAY_READ_EVENTS) && !(mode & REPLAY_READ_META)) {
		mode |= REPLAY_READ_META;
		replay_reset(rpy);
	}

	bool ok = replay_legacy_read(&lrpy, file, mode);

	if(ok) {
		replay_legacy_convert(&lrpy, rpy);
	}

	return ok;
}
