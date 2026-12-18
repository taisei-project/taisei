/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "writer.h"

#include "log.h"
#include "memory/mempool.h"
#include "util/io.h"
#include "util/miscmath.h"

struct RIFFWriterChunk {
	LIST_INTERFACE(RIFFWriterChunk);
	RIFFWriter *writer;
	int64_t offset;
	uint32_t size;
};

struct RIFFWriter {
	MemArena *arena;
	SDL_IOStream *io;
	MEMPOOL(RIFFWriterChunk) chunk_pool;
	RIFFWriterChunk root, *stack;
};

INLINE const char *writer_ctx(const RIFFWriter *w) {
	return iostream_get_name(w->io);
}

#define WRITER_CTX(w) (_Generic((w), \
	SDL_IOStream*: iostream_get_name, \
	default: writer_ctx \
)(w))

#define riff_writer_error(w, fmt, ...) \
	log_error("%s: " fmt, WRITER_CTX(w), ##__VA_ARGS__)

#define riff_writer_sdl_error(w, funcname) \
	riff_writer_error(w, "%s() failed: %s", funcname, SDL_GetError())

static int64_t riff_writer_io_seek(RIFFWriter *w, int64_t ofs, SDL_IOWhence whence) {
	int64_t new_ofs = SDL_SeekIO(w->io, ofs, whence);

	if(UNLIKELY(new_ofs < 0)) {
		riff_writer_sdl_error(w, "SDL_SeekIO");
		return -1;
	}

	return new_ofs;
}

static bool riff_writer_io_write(RIFFWriter *w, size_t size, const void *data) {
	size_t written = SDL_WriteIO(w->io, data, size);

	if(UNLIKELY(written != size)) {
		riff_writer_sdl_error(w, "SDL_WriteIO");
		return false;
	}

	return true;
}

static bool riff_writer_io_write_at_ofs(
	RIFFWriter *w, int64_t prev_ofs, int64_t ofs, uint32_t size, const void *data
) {
	int64_t new_ofs = riff_writer_io_seek(w, ofs, SDL_IO_SEEK_SET);

	if(UNLIKELY(new_ofs < 0)) {
		return false;
	}

	assert(new_ofs == ofs);
	bool write_ok = riff_writer_io_write(w, size, data);
	new_ofs = riff_writer_io_seek(w, prev_ofs, SDL_IO_SEEK_SET);

	if(UNLIKELY(new_ofs < 0)) {
		return false;
	}

	assert(new_ofs == prev_ofs);
	return write_ok;
}

static bool riff_writer_io_skip(RIFFWriter *w, int64_t ofs, uint32_t size) {
	assert(ofs == SDL_TellIO(w->io));
	int64_t new_ofs = riff_writer_io_seek(w, size, SDL_IO_SEEK_CUR);

	if(UNLIKELY(new_ofs < 0)) {
		return false;
	}

	if(new_ofs == ofs + size) {
		return true;
	}

	// Some iostreams won't seek past EOF, so we have to dump some 0s into them

	if(UNLIKELY(new_ofs != ofs && riff_writer_io_seek(w, ofs, SDL_IO_SEEK_SET) < 0)) {
		return false;
	}

	char buf[min(256, size)];
	memset(buf, 0, sizeof(buf));
	uint32_t to_write = size;

	while(to_write > 0) {
		uint32_t s = min(sizeof(buf), to_write);

		if(!riff_writer_io_write(w, s, buf)) {
			return false;
		}

		to_write -= s;
	}

	return true;
}

static void riff_writer_push_chunk(RIFFWriter *w, RIFFWriterChunk *chunk) {
	assert(chunk->writer == w);
	list_push(&w->stack, chunk);
}

static void riff_writer_pop_chunk(RIFFWriter *w, RIFFWriterChunk *chunk) {
	assert(w->stack == chunk);
	list_pop(&w->stack);
	chunk->next = chunk->prev = NULL;
}

RIFFWriter *riff_writer_begin(MemArena *arena, SDL_IOStream *io) {
	int64_t ofs = SDL_TellIO(io);

	if(UNLIKELY(ofs < 0)) {
		riff_writer_sdl_error(io, "SDL_TellIO");
		return NULL;
	}

	auto w = ARENA_ALLOC(arena, RIFFWriter, {
		.arena = arena,
		.io = io,
		.root = {  // fake "container"
			.offset = ofs - sizeof(RIFFWireChunk),
			.size = RIFF_SIZE_UNKNOWN,
		}
	});

	w->root.writer = w;
	riff_writer_push_chunk(w, &w->root);
	return w;
}

INLINE bool riff_writer_chunk_fits(RIFFWriter *w, int64_t ofs, uint32_t size) {
	auto parent = w->stack;
	assert(ofs >= parent->offset);
	uint32_t head_size = sizeof(RIFFWireChunk);

	return
		parent->size == RIFF_SIZE_UNKNOWN ||
		parent->offset + head_size + parent->size >= ofs + head_size + size + (size & 1);
}

RIFFWriterChunk *riff_writer_begin_chunk(RIFFWriter *writer, RIFFID id, uint32_t size) {
	assert(riff_id_valid(id));

	int64_t ofs = SDL_TellIO(writer->io);

	if(UNLIKELY(ofs < 0)) {
		riff_writer_sdl_error(writer, "SDL_TellIO");
		return NULL;
	}

	if(size != RIFF_SIZE_UNKNOWN && UNLIKELY(!riff_writer_chunk_fits(writer, ofs, size))) {
		riff_writer_error(writer, "Chunk doesn't fit within its parent");
		assert(0);
		return NULL;
	}

	RIFFWireChunk head = {
		.id = riff_id_to_wire(id),
		.data_size = SDL_Swap32LE(size),
	};

	if(UNLIKELY(!riff_writer_io_write(writer, sizeof(head), &head))) {
		return NULL;
	}

	auto chunk = mempool_acquire(&writer->chunk_pool, writer->arena);
	*chunk = (RIFFWriterChunk) {
		.writer = writer,
		.offset = ofs,
		.size = size,
	};

	riff_writer_push_chunk(writer, chunk);
	return chunk;
}

RIFFWriterChunk *riff_writer_begin_list_chunk(RIFFWriter *writer, RIFFID chunk_id, RIFFID list_id, uint32_t size) {
	assert(riff_id_valid(list_id));

	RIFFWireListChunkData list_head = {
		.id = riff_id_to_wire(list_id),
	};

	assert(size == RIFF_SIZE_UNKNOWN || size < RIFF_SIZE_UNKNOWN - sizeof(list_head));

	auto chunk = riff_writer_begin_chunk(writer, chunk_id,
		size == RIFF_SIZE_UNKNOWN ? RIFF_SIZE_UNKNOWN : sizeof(list_head) + size);

	if(UNLIKELY(!chunk)) {
		return NULL;
	}

	if(UNLIKELY(!riff_writer_io_write(writer, sizeof(list_head), &list_head))) {
		return NULL;
	}

	return chunk;
}

bool riff_writer_end_chunk(RIFFWriterChunk *chunk) {
	auto w = chunk->writer;
	int64_t cur_pos = SDL_TellIO(w->io);

	if(UNLIKELY(cur_pos < 0)) {
		riff_writer_sdl_error(w, "SDL_TellIO");
		return false;
	}

	int64_t ofs_size = chunk->offset + offsetof(RIFFWireChunk, data_size);
	int64_t ofs_data = chunk->offset + offsetof(RIFFWireChunk, data);

	if(UNLIKELY(cur_pos < ofs_data)) {
		riff_writer_error(w, "Stream is positioned before chunk data");
		return false;
	}

	uint32_t data_size = ({
		auto temp = cur_pos - ofs_data;
		assert(temp >= 0 && temp < RIFF_SIZE_UNKNOWN);
		(uint32_t)temp;
	});

	if(chunk->size != RIFF_SIZE_UNKNOWN && UNLIKELY(chunk->size != data_size)) {
		riff_writer_error(w, "Actual size %u disagrees with declared size %u", data_size, chunk->size);
		assert(0);
		return false;
	}

	riff_writer_pop_chunk(w, chunk);

	if(data_size & 1) {
		// RIFF chunks must be aligned to 2 bytes; pad with a 0 byte
		if(UNLIKELY(!riff_writer_io_write(w, 1, ""))) {
			return false;
		}

		++cur_pos;
	}

	if(chunk->size != RIFF_SIZE_UNKNOWN) {
		return true;
	}

	// We wrote a placeholder size into the chunk header.
	// Seek back and replace it with the real one.

	if(UNLIKELY(!riff_writer_chunk_fits(w, chunk->offset, data_size))) {
		riff_writer_error(w, "Chunk doesn't fit within its parent");
		assert(0);
		return false;
	}

	chunk->size = data_size;
	data_size = SDL_Swap32LE(data_size);

	return riff_writer_io_write_at_ofs(
		w, cur_pos, ofs_size, sizeof(data_size), &data_size);
}

bool riff_writer_add_chunk(RIFFWriter *w, RIFFID id, uint32_t size, const void *data) {
	assert(size != RIFF_SIZE_UNKNOWN);

	int64_t ofs = SDL_TellIO(w->io);

	if(UNLIKELY(ofs < 0)) {
		riff_writer_sdl_error(w, "SDL_TellIO");
		return false;
	}

	if(UNLIKELY(!riff_writer_chunk_fits(w, ofs, size))) {
		riff_writer_error(w, "Chunk doesn't fit within its parent");
		assert(0);
		return false;
	}

	RIFFWireChunk head = {
		.id = riff_id_to_wire(id),
		.data_size = SDL_Swap32LE(size),
	};

	if(UNLIKELY(!riff_writer_io_write(w, sizeof(head), &head))) {
		return false;
	}

	bool ok = riff_writer_io_write(w, size, data);

	if(ok && (size & 1)) {
		ok = riff_writer_io_write(w, 1, "");
	}

	return ok;
}

RIFFWriterChunk *riff_writer_reserve_chunk(RIFFWriter *w, RIFFID id, uint32_t size) {
	assert(size > 0 && size != RIFF_SIZE_UNKNOWN);
	auto chunk = riff_writer_begin_chunk(w, id, size);

	if(UNLIKELY(!chunk)) {
		return NULL;
	}

	int64_t ofs = SDL_TellIO(w->io);

	if(UNLIKELY(ofs < 0)) {
		riff_writer_sdl_error(w, "SDL_TellIO");
		return NULL;
	}

	bool ok = riff_writer_io_skip(w, ofs, size);

	if(ok && (size & 1)) {
		ok = riff_writer_io_write(w, 1, "");
	}

	riff_writer_pop_chunk(w, chunk);

	// failure leaks chunk, but who cares. this is not recoverable anyway, and caller will clean up the arena.
	return LIKELY(ok) ? chunk : NULL;
}

bool riff_writer_replace_chunk(RIFFWriterChunk *chunk, uint32_t size, const void *data) {
	auto w = NOT_NULL(chunk->writer);
	assert(chunk->size == size);

	int64_t prev_ofs = SDL_TellIO(w->io);

	if(UNLIKELY(prev_ofs < 0)) {
		riff_writer_sdl_error(w, "SDL_TellIO");
		return false;
	}

	int64_t ofs = chunk->offset + offsetof(RIFFWireChunk, data);
	return riff_writer_io_write_at_ofs(w, prev_ofs, ofs, size, data);
}

void riff_writer_release_chunk(RIFFWriterChunk *chunk) {
	auto w = NOT_NULL(chunk->writer);
	assert(!chunk->next && !chunk->prev);
	mempool_release(&w->chunk_pool, chunk);
}
