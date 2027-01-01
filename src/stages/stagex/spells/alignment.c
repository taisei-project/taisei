/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2024, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2024, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "spells.h"

#define GRID_W 32
#define GRID_H (int)(((real)VIEWPORT_H/VIEWPORT_W) * (GRID_W + 0.5))

TASK(laser_sfx, { BoxedLaser laser; }) {
	TASK_BIND(ARGS.laser);
	play_sfx_ex("laser1", 0, true);
}

static Laser *make_grid_laser(cmplx a, cmplx b) {
	auto l = create_laserline_ab(a, b, 10, 140, 200, RGBA(1, 0.0, 0, 0));
	play_sfx("boon");
	INVOKE_TASK_DELAYED(120, laser_sfx, ENT_BOX(l));
	l->width_exponent = 0;
	return l;
}

TASK(grid_lasers_axis, { BoxedLaserArray *lasers; int count; real ofs; cmplx a; cmplx b; }) {
	for(int x = 0; x < ARGS.count; ++x) {
		cmplx a = ARGS.a * (x + ARGS.ofs) / ARGS.count;
		cmplx b = a + ARGS.b;
		ENT_ARRAY_ADD(ARGS.lasers, make_grid_laser(a, b));
		WAIT(1);
	}
}

TASK(grid_lasers, { BoxedBoss boss; }) {
	auto boss = TASK_BIND(ARGS.boss);
	common_charge(120, &boss->pos, 0, RGBA(2, 1, 0.5, 0.5));

	DECLARE_ENT_ARRAY(Laser, lasers, GRID_W + GRID_H);
	INVOKE_SUBTASK(grid_lasers_axis, &lasers, GRID_W/2, 0.25, VIEWPORT_W, I*VIEWPORT_H);
	INVOKE_SUBTASK_DELAYED(60, grid_lasers_axis, &lasers, GRID_W/2, 0.75, VIEWPORT_W, I*VIEWPORT_H);
	INVOKE_SUBTASK(grid_lasers_axis, &lasers, GRID_H/2, 0.25, VIEWPORT_H*I, VIEWPORT_W);
	INVOKE_SUBTASK_DELAYED(60, grid_lasers_axis, &lasers, GRID_H/2, 0.75, VIEWPORT_H*I, VIEWPORT_W);

	for(;;YIELD) {
		int alive = 0;

		ENT_ARRAY_FOREACH(&lasers, Laser *l, {
			++alive;

			l->color = color_lerp(RGBA(0.7, 0, 0, 0), RGBA(1, 0.7, 0, 0), (l->width - 3) / 7);

			if(l->collision_active) {
				auto rd = NOT_NULL(laser_get_ruledata_linear(l));
				cmplx q = rd->velocity * l->timespan;
				real w = 0.5*VIEWPORT_W/GRID_W;
				cmplx expand = -conj(I * w * cnormalize(q));

				Rect hurtbox = {
					.top_left = l->pos - expand,
					.bottom_right = l->pos + q + expand,
				};

				for(Projectile *p = STAGE.projs.first, *next; p; p = next) {
					next = p->next;

					if(p->type != PROJ_ENEMY || !point_in_rect(p->pos, hurtbox)) {
						continue;
					}

					cmplx v = 0;
					real g;

					if(re(expand)) {  // vertical
						g = 2 * ((re(p->pos) - hurtbox.left) / (hurtbox.right - hurtbox.left) - 0.5);
					} else {  // horizontal
						g = 2 * ((im(p->pos) - hurtbox.top) / (hurtbox.bottom - hurtbox.top) - 0.5);
					}

					g = copysign(1 - fabs(g), g);

					if(g) {
						p->pos += g * expand;

						cmplx d = GAME.plr.pos - p->pos;
						real xdist = fabs(re(d));
						real ydist = fabs(im(d));
						if(xdist < ydist) {
							v = im(d)*I;
						} else {
							v = re(d);
						}

						if(p->proto != pp_pointer) {
							projectile_set_prototype(p, pp_pointer);
							spawn_projectile_highlight_effect(p);
							play_sfx("redirect");
							p->color = RGB(0.2, 0.4, 2);
						}

						p->move.velocity = cabs(p->move.velocity) * cnormalize(v);
						p->move.retention = 1;
						p->move.acceleration = 0;
						p->angle = carg(p->move.velocity);
						p->flags |= PFLAG_MANUALANGLE;
					}
				}
			}
		});

		if(alive == 0) {
			return;
		}
	}

	AWAIT_SUBTASKS;
}

TASK(spam, { BoxedBoss boss; }) {
	auto boss = TASK_BIND(ARGS.boss);

	cmplx dir = -I;
	cmplx r = cdir(M_TAU/43);

	real p = 0;

	for(;;) {
		for(int q = -1; q < 2; q += 2) for(int s = -1; s < 2; s += 2) {
			PROJECTILE(
				.pos = boss->pos + dir * s * 64 * sin(-p) + dir * q * s * 64*I,
				.proto = pp_wave,
				.color = RGB(1, 0.4, 0.2),
				.move = move_asymptotic_simple(dir * s, 2),
			);
		}

		dir *= r;
		p += 0.14315;

		WAIT(4);
		play_sfx_loop("shot1_loop");
	}
}

DEFINE_EXTERN_TASK(stagex_spell_alignment) {
	Boss *boss = INIT_BOSS_ATTACK(&ARGS);
	boss->move = move_towards(boss->move.velocity, BOSS_DEFAULT_GO_POS, 0.02);
	BEGIN_BOSS_ATTACK(&ARGS);

	INVOKE_SUBTASK_DELAYED(60, spam, ENT_BOX(boss));

	for(;;) {
		INVOKE_SUBTASK(grid_lasers, ENT_BOX(boss));
		WAIT(360);
	}
}
