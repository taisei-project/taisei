/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#pragma once
#include "taisei.h"

#include "../replay.h"
#include "struct.h"

uint32_t replay_legacy_struct_stage_metadata_checksum(LegacyReplayStage *stg, uint16_t version);

SDL_IOStream *replay_legacy_wrap_stream_compress(uint16_t version, SDL_IOStream *io, bool autoclose);
SDL_IOStream *replay_legacy_wrap_stream_decompress(uint16_t version, SDL_IOStream *io, bool autoclose);

void replay_legacy_stage_destroy_events(LegacyReplayStage *stg);
void replay_legacy_destroy_events(LegacyReplay *rpy);

bool replay_legacy_read(LegacyReplay *rpy, SDL_IOStream *file, ReplayReadMode mode);
bool replay_legacy_write(LegacyReplay *rpy, SDL_IOStream *file, uint16_t version);

void replay_legacy_convert(LegacyReplay *src, Replay *dst);
void replay_legacy_convert_stage(LegacyReplayStage *src, ReplayStage *dst);
void replay_legacy_convert_event(const LegacyReplayEvent *src, ReplayEvent *dst);

extern uint8_t replay_legacy_magic_header[REPLAY_MAGIC_HEADER_SIZE];
