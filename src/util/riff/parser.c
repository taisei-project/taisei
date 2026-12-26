/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "parser.h"

#include "log.h"
#include "util/io.h"
#include "memory/mempool.h"
#include "util/miscmath.h"

struct RIFFParserList {
	LIST_INTERFACE(RIFFParserList);
	int64_t begin_ofs;
	int64_t next_ofs;
	int64_t end_ofs;
};

struct RIFFParser {
	MemArena *arena;
	MEMPOOL(RIFFParserList) list_pool;
	SDL_IOStream *io;
	RIFFParserList root, *stack;
	RIFFParserStatus status;
};

RIFFParserStatus riff_parser_status(const RIFFParser *parser) {
	return parser->status;
}

INLINE const char *parser_ctx(const RIFFParser *w) {
	return iostream_get_name(w->io);
}

#define riff_parser_error(p, fmt, ...) ({ \
	RIFFParser *_p = (p); \
	log_error("%s: " fmt, parser_ctx(_p), ##__VA_ARGS__); \
	_p->status = RIFF_PARSER_ERROR; \
})

#define riff_parser_sdl_error(p, funcname) \
	riff_parser_error(p, "%s() failed: %s", funcname, SDL_GetError())

#define riff_parser_warn(p, fmt, ...) ({ \
	RIFFParser *_p = (p); \
	log_warn("%s: " fmt, parser_ctx(_p), ##__VA_ARGS__); \
})

static RIFFParserList *riff_parser_list_push(RIFFParser *p, RIFFParserList *l) {
	auto head = NOT_NULL(p->stack);
	assert(l->end_ofs <= head->end_ofs);
	assert(l->begin_ofs >= head->begin_ofs + sizeof(RIFFWireListChunkData));
	return list_push(&p->stack, l);
}

static void riff_parser_list_pop(RIFFParser *p, RIFFParserList *l) {
	assert(p->stack && p->stack == l);
	list_pop(&p->stack);
}

static int64_t riff_parser_io_seek(RIFFParser *p, int64_t ofs, SDL_IOWhence whence) {
	int64_t pos = SDL_SeekIO(p->io, ofs, whence);

	if(UNLIKELY(pos < 0)) {
		riff_parser_sdl_error(p, "SDL_SeekIO");
		return -1;
	}

	return pos;
}

static int64_t riff_parser_io_seek_checked(RIFFParser *p, int64_t ofs, SDL_IOWhence whence) {
	int64_t pos = riff_parser_io_seek(p, ofs, whence);

	if(UNLIKELY(pos < 0)) {
		return pos;
	}

	auto bounds = NOT_NULL(p->stack);

	if(UNLIKELY(pos < bounds->begin_ofs || pos > bounds->end_ofs)) {
		riff_parser_error(p, "Inconsistent stream position");
		return -1;
	}

	return pos;
}

static int64_t riff_parser_io_tell(RIFFParser *p) {
	return riff_parser_io_seek(p, 0, SDL_IO_SEEK_CUR);
}

static int64_t riff_parser_io_tell_checked(RIFFParser *p) {
	return riff_parser_io_seek_checked(p, 0, SDL_IO_SEEK_CUR);
}

INLINE RIFFParserStatus ensure_error(RIFFParser *parser) {
	assert(parser->status == RIFF_PARSER_ERROR);
	return RIFF_PARSER_ERROR;
}

RIFFParser *riff_parser_begin(MemArena *arena, SDL_IOStream *io) {
	auto p = ARENA_ALLOC(arena, RIFFParser, {
		.arena = arena,
		.io = io,
		.status = RIFF_PARSER_OK,
	});

	int64_t pos = riff_parser_io_tell(p);

	if(UNLIKELY(pos < 0)) {
		ensure_error(p);
		marena_free(arena, p, sizeof(*p));
		return NULL;
	}

	p->root.begin_ofs = pos;
	p->root.next_ofs = pos;
	p->root.end_ofs = SDL_GetIOSize(io);

	if(p->root.end_ofs < 0) {
		log_debug("%s: SDL_GetIOSize() failed: %s", parser_ctx(p), SDL_GetError());
		p->root.end_ofs = INT64_MAX;
	}

	p->stack = &p->root;
	return p;
}

static RIFFParserStatus riff_parser_io_read_error(RIFFParser *p) {
	auto status = SDL_GetIOStatus(p->io);

	if(status == SDL_IO_STATUS_EOF) {
		riff_parser_error(p, "Unexpected EOF");
	} else if(status == SDL_IO_STATUS_ERROR) {
		riff_parser_sdl_error(p, "SDL_ReadIO");
	} else if(status == SDL_IO_STATUS_WRITEONLY) {
		riff_parser_error(p, "Write-only stream");
	} else {
		riff_parser_error(p, "Unexpected IO status: %i", status);
	}

	return (p->status = RIFF_PARSER_ERROR);
}

static bool riff_parser_io_read(RIFFParser *p, size_t size, void *buf) {
	size_t read_size = SDL_ReadIO(p->io, buf, size);

	if(read_size != size) {
		riff_parser_io_read_error(p);
		return false;
	}

	return true;
}

INLINE bool riff_parser_check_range(RIFFParser *p, int64_t ofs, uint32_t size) {
	auto bounds = NOT_NULL(p->stack);
	return ofs >= bounds->begin_ofs && ofs + size <= bounds->end_ofs;
}

static RIFFParserStatus riff_parser_next_chunk_internal(
	RIFFParser *parser, RIFFParserChunk *chunk
) {
	int64_t pos = riff_parser_io_tell_checked(parser);

	if(UNLIKELY(pos < 0)) {
		return ensure_error(parser);
	}

	auto bounds = NOT_NULL(parser->stack);

	if(bounds->next_ofs == INT64_MAX) {
		// The current chunk and all its parents, as well as the stream, are unbounded.
		// There is no next chunk to skip to, so just report END without advancing the stream.
		return (parser->status = RIFF_PARSER_END);
	}

	if(pos < bounds->next_ofs) {
		pos = riff_parser_io_seek_checked(parser, bounds->next_ofs, SDL_IO_SEEK_SET);

		if(UNLIKELY(pos < 0)) {
			return ensure_error(parser);
		}

		if(UNLIKELY(pos < bounds->next_ofs)) {
			return riff_parser_error(parser, "Truncated stream");
		}

		assert(pos == bounds->next_ofs);
	} else if(UNLIKELY(pos > bounds->next_ofs)) {
		return riff_parser_error(parser,
			"Stream position is beyond the next chunk offset: %"PRIi64" > %"PRIi64,
			pos, bounds->next_ofs);
	}

	RIFFWireChunk head;
	int64_t chunk_ofs = pos;
	int64_t data_ofs = chunk_ofs + sizeof(head);

	if(data_ofs > parser->stack->end_ofs) {
		return (parser->status = RIFF_PARSER_END);
	}

	size_t read_size = SDL_ReadIO(parser->io, &head, sizeof(head));

	if(read_size == 0 && SDL_GetIOStatus(parser->io) == SDL_IO_STATUS_EOF) {
		return (parser->status = RIFF_PARSER_END);
	}

	if(UNLIKELY(read_size != sizeof(head))) {
		return riff_parser_io_read_error(parser);
	}

	RIFFID id = riff_id_from_wire(head.id);

	if(UNLIKELY(!riff_id_valid(id))) {
		return riff_parser_error(parser, "Chunk at %"PRIi64" is invalid", chunk_ofs);
	}

	uint32_t data_size = SDL_Swap32LE(head.data_size);
	int64_t next_ofs;

	if(data_size == RIFF_SIZE_UNKNOWN) {
		next_ofs = parser->stack->end_ofs;
	} else {
		if(UNLIKELY(!riff_parser_check_range(parser, data_ofs, data_size))) {
			return riff_parser_error(parser,
				"Chunk at %"PRIi64" has invalid size %u", pos, data_size);
		}

		next_ofs = data_ofs + data_size + (data_size & 1);

		// the pad byte may be missing on the last chunk
		next_ofs = min(next_ofs, parser->stack->end_ofs);
	}

	assert(next_ofs > parser->stack->next_ofs);

	parser->stack->next_ofs = next_ofs;
	parser->status = RIFF_PARSER_OK;

	*chunk = (RIFFParserChunk) {
		.id = id,
		.data_size = data_size,
		.chunk_offset = chunk_ofs,
		.next_chunk_offset = next_ofs,
	};

	return RIFF_PARSER_OK;
}

RIFFParserStatus riff_parser_next_chunk(RIFFParser *parser, RIFFParserChunk *chunk) {
	return riff_parser_next_chunk_internal(parser, chunk);
}

RIFFParserStatus riff_parser_expect_chunk(
	RIFFParser *parser, RIFFID id, RIFFParserChunk *chunk
) {
	auto status = riff_parser_next_chunk_internal(parser, chunk);
	assert(riff_id_valid(id));

	if(UNLIKELY(status != RIFF_PARSER_OK)) {
		if(status == RIFF_PARSER_END) {
			return riff_parser_error(parser,
				"Expected a '%s' chunk, got end of list", RIFF_ID_STR(id));
		}

		return status;
	}

	if(UNLIKELY(chunk->id != id)) {
		return riff_parser_error(parser, "Expected a '%s' chunk, got '%s'",
			RIFF_ID_STR(id), RIFF_ID_STR(chunk->id));
	}

	return status;
}

static RIFFParserStatus riff_parser_check_min_size(
	RIFFParser *parser, const RIFFParserChunk *chunk, uint32_t min_size
) {
	if(UNLIKELY(chunk->data_size < min_size)) {
		return riff_parser_error(parser, "Chunk '%s' is too small: %u < %u",
			RIFF_ID_STR(chunk->id), chunk->data_size, min_size);
	}

	return RIFF_PARSER_OK;
}

static RIFFParserStatus riff_parser_check_exact_size(
	RIFFParser *parser, const RIFFParserChunk *chunk, uint32_t exact_size
) {
	if(UNLIKELY(chunk->data_size != exact_size)) {
		return riff_parser_error(parser, "Chunk '%s' is of wrong size: %u != %u",
			RIFF_ID_STR(chunk->id), chunk->data_size, exact_size);
	}

	return RIFF_PARSER_OK;
}

RIFFParserStatus riff_parser_expect_chunk_min_size(
	RIFFParser *parser, RIFFID id, RIFFParserChunk *chunk, uint32_t min_size
) {
	RIFFParserChunk local_chunk;
	chunk = chunk ?: &local_chunk;
	auto status = riff_parser_expect_chunk(parser, id, chunk);
	return LIKELY(status == RIFF_PARSER_OK) ?
		riff_parser_check_min_size(parser, chunk, min_size) : status;
}

RIFFParserStatus riff_parser_expect_chunk_exact_size(
	RIFFParser *parser, RIFFID id, RIFFParserChunk *chunk, uint32_t exact_size
) {
	RIFFParserChunk local_chunk;
	chunk = chunk ?: &local_chunk;
	auto status = riff_parser_expect_chunk(parser, id, chunk);
	return LIKELY(status == RIFF_PARSER_OK) ?
		riff_parser_check_exact_size(parser, chunk, exact_size) : status;
}

RIFFParserStatus riff_parser_skip_to_chunk(RIFFParser *parser, RIFFID id, RIFFParserChunk *chunk) {
	assert(riff_id_valid(id));

	for(;;) {
		auto status = riff_parser_next_chunk_internal(parser, chunk);

		if(UNLIKELY(status != RIFF_PARSER_OK)) {
			if(status == RIFF_PARSER_END) {
				return riff_parser_error(parser,
					"Expected a '%s' chunk, got end of list", RIFF_ID_STR(id));
			}

			return status;
		}

		if(LIKELY(chunk->id == id)) {
			break;
		}

		riff_parser_warn(parser,
			"Skipped chunk '%s' (%u bytes at %"PRIi64") while looking for '%s'",
			RIFF_ID_STR(chunk->id), chunk->data_size, chunk->chunk_offset, RIFF_ID_STR(id));
	}

	return RIFF_PARSER_OK;
}

RIFFParserStatus riff_parser_skip_to_chunk_min_size(
	RIFFParser *parser, RIFFID id, RIFFParserChunk *chunk, uint32_t min_size
) {
	RIFFParserChunk local_chunk;
	chunk = chunk ?: &local_chunk;
	auto status = riff_parser_skip_to_chunk(parser, id, chunk);
	return LIKELY(status == RIFF_PARSER_OK) ?
		riff_parser_check_min_size(parser, chunk, min_size) : status;
}

RIFFParserStatus riff_parser_skip_to_chunk_exact_size(
	RIFFParser *parser, RIFFID id, RIFFParserChunk *chunk, uint32_t exact_size
) {
	RIFFParserChunk local_chunk;
	chunk = chunk ?: &local_chunk;
	auto status = riff_parser_skip_to_chunk(parser, id, chunk);
	return LIKELY(status == RIFF_PARSER_OK) ?
		riff_parser_check_exact_size(parser, chunk, exact_size) : status;
}

RIFFParserList *riff_parser_enter_list(
	RIFFParser *parser, const RIFFParserChunk *chunk, RIFFID *list_id
) {
	int64_t pos = riff_parser_io_tell_checked(parser);

	if(UNLIKELY(pos < 0)) {
		ensure_error(parser);
		return NULL;
	}

	if(UNLIKELY(pos != chunk->chunk_offset + sizeof(RIFFWireChunk))) {
		riff_parser_error(parser, "Stream position is not at chunk data offset: %"PRIi64" != %"PRIi64,
			pos, chunk->chunk_offset + sizeof(RIFFWireChunk));
		return NULL;
	}

	RIFFWireListChunkData list_head;

	if(UNLIKELY(chunk->data_size < sizeof(list_head))) {
		riff_parser_error(parser, "List chunk at %"PRIi64" is too small", pos);
		return NULL;
	}

	if(UNLIKELY(!riff_parser_io_read(parser, sizeof(list_head), &list_head))) {
		ensure_error(parser);
		return NULL;
	}

	RIFFID id = riff_id_from_wire(list_head.id);

	if(UNLIKELY(!riff_id_valid(id))) {
		riff_parser_error(parser, "List chunk at %"PRIi64" has an invalid ID 0x%08x", pos, id);
		return NULL;
	}

	*list_id = id;

	pos += sizeof(list_head);
	parser->status = RIFF_PARSER_OK;

	auto list = mempool_acquire(&parser->list_pool, parser->arena);
	*list = (typeof(*list)) {
		.begin_ofs = pos,
		.next_ofs = pos,
		.end_ofs = chunk->next_chunk_offset,
	};

	return riff_parser_list_push(parser, list);
}

void riff_parser_leave_list(RIFFParser *parser, RIFFParserList *list) {
	riff_parser_list_pop(parser, list);
	mempool_release(&parser->list_pool, list);
}

RIFFParserList *riff_parser_expect_and_enter_list(
	RIFFParser *parser, RIFFParserChunk *chunk, RIFFID chunk_id, RIFFID list_id
) {
	RIFFParserChunk local_chunk;
	chunk = chunk ?: &local_chunk;

	auto status = riff_parser_expect_chunk(parser, chunk_id, chunk);

	if(UNLIKELY(status != RIFF_PARSER_OK)) {
		ensure_error(parser);
		return NULL;
	}

	RIFFID actual_list_id;
	auto list = riff_parser_enter_list(parser, chunk, &actual_list_id);

	if(UNLIKELY(!list)) {
		ensure_error(parser);
		return NULL;
	}

	if(UNLIKELY(actual_list_id != list_id)) {
		riff_parser_leave_list(parser, list);
		riff_parser_error(parser, "Expected a '%s' LIST chunk, got '%s'",
			RIFF_ID_STR(list_id), RIFF_ID_STR(actual_list_id));
		return NULL;
	}

	return list;
}

RIFFParserList *riff_parser_skip_to_and_enter_list(
	RIFFParser *parser, RIFFParserChunk *chunk, RIFFID chunk_id, RIFFID list_id
) {
	RIFFParserChunk local_chunk;
	chunk = chunk ?: &local_chunk;

	for(;;) {
		auto status = riff_parser_skip_to_chunk(parser, chunk_id, chunk);

		if(UNLIKELY(status != RIFF_PARSER_OK)) {
			ensure_error(parser);
			return NULL;
		}

		RIFFID this_list_id;
		auto list = riff_parser_enter_list(parser, chunk, &this_list_id);

		if(UNLIKELY(!list)) {
			ensure_error(parser);
			return NULL;
		}

		if(LIKELY(this_list_id == list_id)) {
			return list;
		}

		riff_parser_leave_list(parser, list);
		riff_parser_warn(parser,
			"Skipped %s chunk '%s' (%u bytes at %"PRIi64") while looking for %s '%s'",
			RIFF_ID_STR(chunk->id), RIFF_ID_STR(this_list_id),
			chunk->data_size, chunk->chunk_offset,
			RIFF_ID_STR(chunk_id), RIFF_ID_STR(list_id));
	}

	UNREACHABLE;
}
