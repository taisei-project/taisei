/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#pragma once
#include "taisei.h"

#define REPLAY_STATS(X) \
	X(uint8_t,  lives_used,          STAT_LIVES_USED) \
	X(uint8_t,  bombs_used,          STAT_BOMBS_USED) \
	X(uint8_t,  continues_used,      STAT_CONTINUES_USED) \
	X(uint8_t,  deathbombs_used,     STAT_DEATHBOMBS_USED) \
	X(uint16_t, surges_activated,    STAT_SURGES_ACTIVATED) \
	X(uint16_t, surges_broken,       STAT_SURGES_BROKEN) \
	X(uint8_t,  spells_seen,         STAT_SPELLS_SEEN) \
	X(uint8_t,  spells_captured,     STAT_SPELLS_CAPTURED)
