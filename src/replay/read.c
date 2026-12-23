/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "replay.h"
#include "legacy/legacy.h"

bool replay_read(Replay *rpy, SDL_IOStream *file, ReplayReadMode mode) {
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
