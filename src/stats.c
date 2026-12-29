/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "stats.h"

#include "log.h"

const char *stat_name(StatID id) {
	static const char *names[] = {
		[STAT_LIVES_USED]               = "lives used",
		[STAT_BOMBS_USED]               = "bombs used",
		[STAT_CONTINUES_USED]           = "continues used",
		[STAT_DEATHBOMBS_USED]          = "deathbombs used",
		[STAT_SURGES_ACTIVATED]         = "surges activated",
		[STAT_SURGES_BROKEN]            = "surges broken",
		[STAT_SPELLS_SEEN]              = "spell cards seen",
		[STAT_SPELLS_CAPTURED]          = "spell cards captured",
	};

	static_assert(countof(names) == NUM_STATS);

	uint idx = id;
	assume(idx < countof(names));
	return NOT_NULL(names[idx]);
}

void stats_init(Stats *stats) {
	*stats = (typeof(*stats)) {};
}

void stats_track_counter(Stats *stats, StatID id) {
	uint idx = id;
	assume(idx < NUM_STATS);

	stats->total.counters[idx]++;
	stats->stage.counters[idx]++;

	const char *name = stat_name(id);
	log_info("%s (total): %d", name, stats->total.counters[idx]);
	log_info("%s (stage): %d", name, stats->stage.counters[idx]);
}

void stats_stage_reset(Stats *stats) {
	stats->stage = (typeof(stats->stage)) {};
	log_debug("statistics reset");
}
