/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#pragma once
#include "taisei.h"

#include "corruption.h"

#include "stageinfo.h"

extern struct stagex_spells_s {
	// this struct must contain only fields of type AttackInfo
	// order of fields affects the visual spellstage number, but not its real internal ID

	struct {
		AttackInfo stack_smashing;
		AttackInfo fork_bomb;
		AttackInfo heartbleed;
	} midboss;

	struct {
		AttackInfo infinity_network;
		AttackInfo sierpinski;
		AttackInfo mem_copy;
		AttackInfo pipe_dream;
		AttackInfo alignment;
		AttackInfo rings;
		AttackInfo dataflow;
		AttackInfo garbage;
		AttackInfo entropy;
	} boss;

	// required for iteration
	AttackInfo null;
} stagex_spells;

extern StageProcs stagex_procs;
extern StageProcs stagex_spell_procs;
extern StageProcs stagex_yumemi_procs;

Boss *stagex_spawn_yumemi(cmplx pos);
void stagex_draw_yumemi_portrait_overlay(SpriteParams *sp, StageInstance *stage);

DEFINE_TASK_INTERFACE_WITH_BASE(StageXBossAttack, BossAttack, {
	StageXCorruption *corruption;
});

typedef TASK_IFACE_ARGS_TYPE(StageXBossAttack) StageXBossAttackTaskArgs;
Boss *stagex_init_boss_attack(StageXBossAttackTaskArgs *args);
