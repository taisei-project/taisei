/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2027, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2027, Andrei Alexeyev <akari@taisei-project.org>.
 */

#pragma once
#include "taisei.h"

typedef struct Stats Stats;

typedef enum StatID {
	STAT_LIVES_USED,
	STAT_BOMBS_USED,
	STAT_CONTINUES_USED,
	STAT_DEATHBOMBS_USED,
	STAT_SURGES_ACTIVATED,
	STAT_SURGES_BROKEN,
	STAT_SPELLS_SEEN,
	STAT_SPELLS_CAPTURED,

	NUM_STATS,
} StatID;

typedef struct StatCounters {
	uint32_t counters[NUM_STATS];
} StatCounters;

struct Stats {
	StatCounters total, stage;
};

void stats_init(Stats *stats) attr_nonnull(1);
void stats_track_counter(Stats *stats, StatID id) attr_nonnull(1);
void stats_stage_reset(Stats *stats) attr_nonnull(1);

const char *stat_name(StatID id) attr_returns_nonnull;
