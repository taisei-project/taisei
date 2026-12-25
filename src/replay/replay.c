/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "replay.h"

#include "iostream/iostream_stdiofp.h"
#include "memory/scratch.h"
#include "stage.h"
#include "util/strbuf.h"

void replay_destroy_events(Replay *rpy) {
	dynarray_foreach_elem(&rpy->stages, ReplayStage *stg, {
		replay_stage_destroy_events(stg);
	});
}

void replay_reset(Replay *rpy) {
	replay_destroy_events(rpy);
	dynarray_free_data(&rpy->stages);
	mem_free(rpy->name);
	*rpy = (typeof(*rpy)) {};
	TAISEI_VERSION_GET_CURRENT(&rpy->game_version);
}

static int replay_getpath(const char *name, bool ext, StringBuffer *buf) {
	if(ext) {
		return strbuf_printf(buf, "storage/replays/%s." REPLAY_EXTENSION, name);
	} else {
		return strbuf_printf(buf, "storage/replays/%s", name);
	}
}

bool replay_save(Replay *rpy, const char *name) {
	auto file = WITH_SCRATCH(scratch, ({
		auto buf = STRBUF(scratch);
		replay_getpath(name, !strendswith(name, REPLAY_EXTENSION), &buf);

		char *p = strbuf_commit(&buf);
		log_info("Saving %s", vfs_repr(p, true, &buf));

		vfs_open(p, VFS_MODE_WRITE);
	}));

	if(!file) {
		log_error("VFS error: %s", vfs_get_error());
		return false;
	}

	bool result = replay_write(rpy, file);
	SDL_CloseIO(file);
	vfs_sync(VFS_SYNC_STORE, NO_CALLCHAIN);
	return result;
}

static const char *replay_mode_string(ReplayReadMode mode) {
	if((mode & REPLAY_READ_ALL) == REPLAY_READ_ALL) {
		return "full";
	}

	if(mode & REPLAY_READ_STAGES) {
		return "meta";
	}

	if(mode & REPLAY_READ_EVENTS) {
		return "events";
	}

	log_fatal("Bad mode %i", mode);
}

static bool replay_load_vfspath_scratch(Replay *rpy, const char *path, ReplayReadMode mode, MemArena *scratch) {
	auto buf = STRBUF(scratch);

	char *sp = vfs_repr(path, true, &buf);
	log_info("Loading %s (%s)", sp, replay_mode_string(mode));

	SDL_IOStream *file = vfs_open(path, VFS_MODE_READ);

	if(!file) {
		log_error("VFS error: %s", vfs_get_error());
		return false;
	}

	bool result = replay_read(rpy, file, mode);
	SDL_CloseIO(file);
	return result;
}

bool replay_load_vfspath(Replay *rpy, const char *path, ReplayReadMode mode) {
	return WITH_SCRATCH(s, replay_load_vfspath_scratch(rpy, path, mode, s));
}

bool replay_load(Replay *rpy, const char *name, ReplayReadMode mode) {
	return WITH_SCRATCH(s, ({
		auto buf = STRBUF(s);
		replay_getpath(name, !strendswith(name, REPLAY_EXTENSION), &buf);
		replay_load_vfspath(rpy, buf.start, mode);
	}));
}

bool replay_load_syspath(Replay *rpy, const char *path, ReplayReadMode mode) {
	log_info("Loading %s (%s)", path, replay_mode_string(mode));
	SDL_IOStream *file;

	if(!strcmp(path, "-")) {
		file = iostream_from_fp(stdin, false);
		if(!file) {
			log_sdl_error(LOG_ERROR, "iostream_from_fp");
			return false;
		}
	} else {
		file = SDL_IOFromFile(path, "rb");
		if(!file) {
			log_sdl_error(LOG_ERROR, "SDL_IOFromFile");
			return false;
		}
	}

	bool result = replay_read(rpy, file, mode);
	SDL_CloseIO(file);
	return result;
}

bool replay_save_syspath(Replay *rpy, const char *path, uint16_t version) {
	log_info("Saving %s", path);
	SDL_IOStream *file;

	if(!strcmp(path, "-")) {
		file = iostream_from_fp(stdout, false);
		if(!file) {
			log_sdl_error(LOG_ERROR, "iostream_from_fp");
			return false;
		}
	} else {
		file = SDL_IOFromFile(path, "wb");
		if(!file) {
			log_sdl_error(LOG_ERROR, "SDL_IOFromFile");
			return false;
		}
	}

	bool result = replay_write(rpy, file);
	SDL_CloseIO(file);
	return result;
}

int replay_find_stage_idx(Replay *rpy, uint8_t stageid) {
	dynarray_foreach(&rpy->stages, int i, ReplayStage *stg, {
		if(stg->id == stageid) {
			return i;
		}
	});

	log_warn("Stage %X was not found in the replay", stageid);
	return -1;
}

void replay_update_summary(Replay *rpy) {
	if(UNLIKELY(!rpy->stages.num_elements)) {
		return;
	}

	auto first_stage = dynarray_get_ptr(&rpy->stages, 0);
	auto final_stage = dynarray_get_ptr(&rpy->stages, rpy->stages.num_elements - 1);

	rpy->summary.difficulty = first_stage->difficulty;
	rpy->summary.plr_char = first_stage->plr_char;
	rpy->summary.plr_shot = first_stage->plr_shot;
	rpy->summary.start_time = first_stage->start_time;
	rpy->summary.finish_time = final_stage->finish_time;
	rpy->summary.final_score = final_stage->plr_points_final;
	rpy->summary.flags = REPLAY_GFLAG_CLEAR;

	dynarray_foreach_elem(&rpy->stages, ReplayStage *stg, {
		if(stg->flags & REPLAY_SFLAG_CONTINUES) {
			rpy->summary.flags |= REPLAY_GFLAG_CONTINUES;
		}

		if(stg->flags & REPLAY_SFLAG_CHEATS) {
			rpy->summary.flags |= REPLAY_GFLAG_CHEATS;
		}

		if(!(stg->flags & REPLAY_SFLAG_CLEAR)) {
			rpy->summary.flags &= ~REPLAY_GFLAG_CLEAR;
		}
	});
}
