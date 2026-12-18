/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#pragma once
#include "taisei.h"

#include "riff.h"

#include "memory/arena.h"

typedef struct RIFFWriter RIFFWriter;
typedef struct RIFFWriterChunk RIFFWriterChunk;

/*
 * Begin writing a RIFF container to a stream.
 *
 * Initializes a RIFFWriter instance, storing the `arena` and `io` pointers there. Both must
 * be live while the writer is in use.
 *
 * `io` must be able to tell its position. `iostream_wrap_segment()` can be used to adapt an
 * unseekable pipe stream. If RIFF_SIZE_UNKNOWN or riff_writer_replace_chunk() are used, the
 * stream must also be able to seek backwards.
 *
 * Returns NULL if SDL_TellIO() fails.
 */
RIFFWriter *riff_writer_begin(MemArena *arena, SDL_IOStream *io)
	attr_nonnull(1, 2) attr_nodiscard;

/*
 * Begin writing a RIFF chunk.
 *
 * This writes a chunk header with the specified FourCC ID and size.
 * You can then write the chunk data directly into the stream.
 *
 * `size` may be RIFF_SIZE_UNKNOWN, in which case a placeholder size will be written and
 * later patched when the real size is known. The stream must be able to seek backwards if
 * this is used.
 *
 * If `size` is any other value, then exactly `size` bytes must be written into the stream
 * before riff_writer_end_chunk() is called.
 *
 * `RIFF_SIZE_UNKNOWN` may also be used to stream an indeterminate amount of data into a
 * pipe, without ever calling riff_writer_end_chunk(). Backwards seeks are not required in
 * this case, but note that this is not a standard RIFF feature and some parsers may choke
 * on it. Specifically, not calling riff_writer_end_chunk() leaves 0xFFFFFFFF in the size
 * field. Our parser interprets that value as "until the end of the container". It's not
 * recommended to rely on this for non-streaming use cases.
 *
 * On success, returns an opaque RIFFWriterChunk pointer, which should later be passed to
 * riff_writer_end_chunk() after writing is finished.
 *
 * Chunks can be nested, and this function can be used to write a standard RIFF list chunk,
 * but you typically should use riff_writer_begin_list_chunk() for that purpose instead. Use
 * riff_writer_add_chunk() to write a simple chunk of predetermined size in one go. You only
 * really need to use riff_writer_begin_chunk() to write a non-standard container chunk.
 */
RIFFWriterChunk *riff_writer_begin_chunk(RIFFWriter *writer, RIFFID id, uint32_t size)
	attr_nonnull(1) attr_nodiscard;

/*
 * Begin writing a RIFF list chunk.
 *
 * This writes a chunk header with the specified FourCC IDs and size.
 * `chunk_id` is the ID of the list chunk itself, typically 'RIFF' or 'LIST'.
 * `list_id` specifies the type of list this is.
 *
 * You can then write nested subchunks (including other lists) into the stream.
 * If `size` is not RIFF_SIZE_UNKNOWN, it must be equal to the total size of all subchunks
 * you intend to write, including their headers. You can use sizeof(RIFFWireChunk) to get
 * the size of a chunk header.
 *
 * If `size` is RIFF_SIZE_UNKNOWN, a placeholder size is written, and the real size will be
 * patched in later when it's known. The stream must be able to seek backwards to use this,
 * unless streaming into a pipe (see the riff_writer_begin_chunk() comment).
 *
 * On success, returns an opaque RIFFWriterChunk pointer, which should later be passed to
 * riff_writer_end_chunk() after all subchunks have been written.
 *
 * This function is a thin wrapper for riff_writer_begin_chunk().
 */
RIFFWriterChunk *riff_writer_begin_list_chunk(
	RIFFWriter *writer, RIFFID chunk_id, RIFFID list_id, uint32_t size
) attr_nonnull(1) attr_nodiscard;

/*
 * End writing a RIFF chunk.
 *
 * The stream must be positioned directly after the chunk data.
 *
 * If the chunk had an unknown size, this function will seek backwards and rewrite the
 * placeholder size with the true value. If the chunk already had a predetermined size,
 * it will assert that exactly the declared amount has been written.
 *
 * Returns true on success and false on error.
 */
bool riff_writer_end_chunk(RIFFWriterChunk *chunk)
	attr_nonnull(1) attr_nodiscard;

/*
 * Write a RIFF chunk of fixed size in one go.
 *
 * This function is simpler and slightly more efficient than riff_writer_begin_chunk()/
 * riff_writer_end_chunk(). Use it when you already have the data in memory.
 *
 * Returns true on success and false on error.
 */
bool riff_writer_add_chunk(RIFFWriter *writer, RIFFID id, uint32_t size, const void *data)
	attr_nonnull(1, 4) attr_nodiscard;

/*
 * Reserve space for a fixed-size RIFF chunk to be overwritten later.
 *
 * This function seeks ahead or writes zeros into the stream. It returns an opaque
 * RIFFWriterChunk pointer, which must be used to replace the placeholder hole with real
 * data later.
 *
 * Do *not* pass the returned pointer to riff_writer_end_chunk().
 * Instead, call riff_writer_replace_chunk() when you have the data.
 */
RIFFWriterChunk *riff_writer_reserve_chunk(RIFFWriter *writer, RIFFID id, uint32_t size)
	attr_nonnull(1) attr_nodiscard;

/*
 * Replace a previously written RIFF chunk with new data.
 *
 * `size` must be exactly the same as that of the previously written chunk.
 * The stream must be able to seek backwards to use this function.
 *
 * This function is intended for replacing the riff_writer_reserve_chunk() placeholders.
 * However, it can be used to replace a chunk written with riff_writer_begin_chunk() too,
 * if the corresponding riff_writer_end_chunk() was called.
 *
 * You can call this function at any time, as long as you have a valid RIFFWriterChunk*.
 *
 * NOTE: if you're using this to replace a list chunk, keep in mind that it'll overwrite
 * its 4-byte list ID as well, which is just a part of the chunk's data.
 */
bool riff_writer_replace_chunk(RIFFWriterChunk *chunk, uint32_t size, const void *data)
	attr_nonnull(1, 3) attr_nodiscard;

/*
 * Invalidate a RIFFWriterChunk pointer.
 *
 * Each function returning RIFFWriterChunk* allocates a small object from a pool backed by
 * the writer's arena. This function releases chunks back into the pool, allowing them to
 * be reused.
 *
 * Call it when you're done with the chunk, i.e. after a riff_writer_end_chunk() or
 * riff_writer_replace_chunk(). The pointer becomes invalid after the call.
 *
 * Calling this function is optional, and not doing so will not leak memory, as long as
 * something cleans up the arena later. It is useful to limit growth within the arena
 * itself however, and is recommended when dealing with large RIFF containers with many
 * lists and/or placeholder chunks.
 */
void riff_writer_release_chunk(RIFFWriterChunk *chunk)
	attr_nonnull(1);
