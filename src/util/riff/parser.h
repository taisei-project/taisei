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

typedef struct RIFFParser RIFFParser;
typedef struct RIFFParserList RIFFParserList;

typedef struct RIFFParserChunk {
	RIFFID id;                  // FourCC id of this chunk
	uint32_t data_size;         // Size of this chunk's data in bytes (excluding padding byte)
	int64_t chunk_offset;       // Absolute offset of this chunk's header in the stream
	int64_t next_chunk_offset;  // Absolute offset of the next chunk's header

	// To obtain data offsets, add sizeof(RIFFWireChunk) to chunk offsets.

	// NOTE: data_size may be the special value RIFF_SIZE_UNKNOWN.
	// In that case the chunk is assumed to extend until the end of its container.
	// If all of its parents are also RIFF_SIZE_UNKNOWN and the stream has no known size,
	// next_chunk_offset will be INT64_MAX.
} RIFFParserChunk;

typedef enum RIFFParserStatus {
	RIFF_PARSER_OK = 0,         // Success
	RIFF_PARSER_END,            // End of current list or file
	RIFF_PARSER_ERROR,          // Error, not recoverable
} RIFFParserStatus;

/*
 * Begin parsing a RIFF stream. Initializes a RIFFParser instance, storing the `arena` and `io`
 * pointers there. Both must be live while the parser is in use.
 *
 * `io` must be able to tell its position and seek forward. `iostream_wrap_segment()` can be
 * used to adapt an unseekable pipe stream. Size reporting is optional: if `SDL_GetIOSize`
 * fails, the stream is assumed to be unbounded.
 *
 * Returns NULL if SDL_TellIO() fails for the stream.
 * A forward seek failure is not detected here.
 *
 * The stream position is not advanced after this call.
 *
 * Call riff_parser_next_chunk() to begin processing. For a conventional RIFF file, this will
 * usually return a RIFF chunk, which you'll have to enter with riff_parser_enter_list, but it's
 * possible to process any arbitrary number of chunks without a RIFF root, too.
 */
RIFFParser *riff_parser_begin(MemArena *arena, SDL_IOStream *io)
	attr_nonnull(1, 2) attr_nodiscard;

/*
 * Every parser call that may fail updates the parser's internal status field.
 * This function returns the latest status.
 */
RIFFParserStatus riff_parser_status(const RIFFParser *parser)
	attr_nonnull(1) attr_nodiscard;

/*
 * Seek the stream forward to the next chunk's header, read and validate it, fill out `chunk`.
 *
 * If the stream is already at the next chunk's position, no seeking is done.
 *
 * If the stream is already beyond the next chunk's position, RIFF_PARSER_ERROR is returned and
 * nothing else is done.
 *
 * If there are no more chunks in the current list or file, RIFF_PARSER_END is returned, and the
 * stream is positioned at the end of the list or file.
 *
 * If the current chunk's size, as well as that of its parents, is unbounded (RIFF_SIZE_UNKNOWN),
 * and the stream itself has no known size, RIFF_PARSER_END is returned without advancing the
 * stream position.
 *
 * After a successful return, the stream is positioned at the beginning of the chunk's data.
 * You can read from it directly, but you must not advance the stream beyond the chunk boundary.
 * If you want to skip this chunk, simply call riff_parser_next_chunk() again.
 */
RIFFParserStatus riff_parser_next_chunk(RIFFParser *parser, RIFFParserChunk *chunk)
	attr_nonnull(1, 2) attr_nodiscard;

/*
 * Like riff_parser_next_chunk, but returns RIFF_PARSER_ERROR if the chunk's ID doesn't match
 * an expected value. It still advances the stream and fills out `chunk` in that case.
 *
 * This function will not return RIFF_PARSER_END; a premature end of list or file is treated as
 * an error.
 */
RIFFParserStatus riff_parser_expect_chunk(RIFFParser *parser, RIFFID id, RIFFParserChunk *chunk)
	attr_nonnull(1, 3) attr_nodiscard;

RIFFParserStatus riff_parser_expect_chunk_min_size(
	RIFFParser *parser, RIFFID id, RIFFParserChunk *chunk, uint32_t min_size
) attr_nonnull(1, 3) attr_nodiscard;

RIFFParserStatus riff_parser_expect_chunk_exact_size(
	RIFFParser *parser, RIFFID id, RIFFParserChunk *chunk, uint32_t exact_size
) attr_nonnull(1, 3) attr_nodiscard;

RIFFParserStatus riff_parser_skip_to_chunk(RIFFParser *parser, RIFFID id, RIFFParserChunk *chunk)
	attr_nonnull(1, 3) attr_nodiscard;

RIFFParserStatus riff_parser_skip_to_chunk_min_size(
	RIFFParser *parser, RIFFID id, RIFFParserChunk *chunk, uint32_t min_size
) attr_nonnull(1, 3) attr_nodiscard;

RIFFParserStatus riff_parser_skip_to_chunk_exact_size(
	RIFFParser *parser, RIFFID id, RIFFParserChunk *chunk, uint32_t exact_size
) attr_nonnull(1, 3) attr_nodiscard;

/*
 * Enter a list chunk to begin processing its subchunks.
 *
 * `chunk` must have been obtained by a prior call to riff_parser_next_chunk() and not modified.
 * The stream must already be positioned at the beginning of the chunk's data. This will be the
 * case after a call to riff_parser_next_chunk().
 *
 * This function does not validate that the chunk is an actual list, you must do it yourself (
 * e.g. with riff_parser_chunk_is_list()) before calling it.
 *
 * If successful, returns an opaque RIFFParserList pointer, and fills `list_id` with the list
 * ID from the chunk's data. The parser's status is set to RIFF_PARSER_OK.
 *
 * To read the subchunks, simply call riff_parser_next_chunk() until it returns RIFF_PARSER_END.
 *
 * When done with the list, call riff_parser_leave_list() with the pointer you got from this
 * function. This can be done even if there are unprocessed subchunks left.
 *
 * On failure, returns NULL and sets the parser's status to RIFF_PARSER_ERROR.
 *
 * This function never sets the parser status to RIFF_PARSER_END.
 */
RIFFParserList *riff_parser_enter_list(
	RIFFParser *parser, const RIFFParserChunk *chunk, RIFFID *list_id
) attr_nonnull(1, 2, 3) attr_nodiscard;

/*
 * Convenience wrapper: combine riff_parser_expect_chunk() with riff_parser_enter_list().
 *
 * `chunk_id` is the type of the list chunk to expect, usually 'RIFF' or 'LIST'.
 * `list_id` is ID contained within the list chunk to expect.
 *
 * `chunk` may be NULL if you don't need information about the list chunk itself.
 */
RIFFParserList *riff_parser_expect_and_enter_list(
	RIFFParser *parser, RIFFParserChunk *chunk, RIFFID chunk_id, RIFFID list_id
) attr_nonnull(1);

RIFFParserList *riff_parser_skip_to_and_enter_list(
	RIFFParser *parser, RIFFParserChunk *chunk, RIFFID chunk_id, RIFFID list_id
) attr_nonnull(1);

/*
 * Stop processing a list entered by riff_parser_enter_list().
 *
 * You can then continue processing the list's siblings with riff_parser_next_chunk().
 *
 * `list` must be the most recently entered list. This is enforced with an assertion only.
 *
 * This function does not update the parser's status.
 */
void riff_parser_leave_list(RIFFParser *parser, RIFFParserList *list)
	attr_nonnull(1, 2);

/*
 * Returns true if the chunk is a list chunk that can be entered with riff_parser_enter_list().
 */
attr_nonnull(1) attr_nodiscard
INLINE bool riff_parser_chunk_is_list(const RIFFParserChunk *chunk) {
	return riff_id_is_list(chunk->id);
}
