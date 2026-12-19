/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#pragma once
#include "taisei.h"

/*
 * RIFFWire* structs represent data exactly as stored in the file.
 * The other structs are API types.
 *
 * RIFF IDs are 4-byte human-readable character strings.
 * As integers, they are effectively big-endian.
 * The rest of the format is little-endian (thank god).
 */

typedef union attr_packed RIFFWireID {
	char as_bytes[4];	// NOT null-terminated!
	uint32_t as_uint;
} RIFFWireID;

/*
 * Common RIFF chunk header.
 */
typedef struct attr_packed RIFFWireChunk {
	RIFFWireID id;
	uint32_t data_size;			// size of data field only
	alignas(2) char data[0];	// padded with an extra byte if size is odd
} RIFFWireChunk;

/*
 * Type of a RIFF or LIST chunk's data field.
 * Contains subchunks.
 */
typedef struct attr_packed RIFFWireListChunkData {
	RIFFWireID id;
	alignas(2) RIFFWireChunk chunks[0];
} RIFFWireListChunkData;

/*
 * End of on-wire format structs.
 * All API types are native-endian, including the IDs.
 * IDs can be specified with multibyte character constants, e.g. 'RIFF'.
 * Note the single quotes.
 */

typedef uint32_t RIFFID;
typedef char RIFFIDString[5];

#define RIFF_SIZE_UNKNOWN UINT32_MAX

// Converts an integer RIFFID to a null-terminated string.
#define RIFF_ID_STR(_id) ((RIFFIDString) { \
	(char)((_id) >> 24), \
	(char)((_id) >> 16), \
	(char)((_id) >> 8 ), \
	(char)((_id)      ), \
	0 \
})

INLINE RIFFWireID riff_id_to_wire(RIFFID id) {
	return (RIFFWireID) { .as_uint = SDL_Swap32BE(id) };
}

INLINE RIFFID riff_id_from_wire(RIFFWireID id) {
	return SDL_Swap32BE(id.as_uint);
}

INLINE bool riff_id_valid(RIFFID id) {
	return
		isprint((uint8_t)(id >> 24)) &&
		isprint((uint8_t)(id >> 16)) &&
		isprint((uint8_t)(id >>  8)) &&
		isprint((uint8_t)(id      ));
}

INLINE bool riff_id_is_list(RIFFID id) {
	return id == 'LIST' || id == 'RIFF';
}
