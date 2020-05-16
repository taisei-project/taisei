/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2024, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2024, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "stagex.h"
#include "yumemi.h"
#include "draw.h"
#include "stagex.h"

#include "renderer/api.h"
#include "util/glm.h"
#include "config.h"
#include "dialog.h"
#include "enemy.h"
#include "gamesession.h"
#include "item.h"
#include "lasers/laser.h"
#include "projectile.h"
#include "random.h"
#include "stage.h"
#include "stageinfo.h"
#include "video.h"
#include "gfx/graphics.h"
#include "gfx/fbutil.h"

static void draw_yumemi_slave(EntityInterface *ent, StageInstance *stage) {
	YumemiSlave *slave = ENT_CAST(ent, YumemiSlave);

	float time = stage->frames - slave->spawn_time;
	float s = slave->rotation_factor;
	float opacity;
	float scale;

	if(stagex_drawing_into_glitchmask()) {
		opacity = lerpf(2.0f, 80.0f, slave->glitch_strength);
		scale = 1.1f;
	} else {
		opacity = slave->alpha;
		scale = 1.0f + 6.0f * glm_ease_elast_in(1.0f - slave->alpha);
	}

	scale *= 0.5f;

	SpriteParams sp = {
		.pos.as_cmplx = slave->pos,
		.scale = scale,
		.color = color_mul_scalar(RGBA(1, 1, 1, 0.5), opacity),
	};

	sp.sprite = slave->sprites.frame;
	sp.rotation.angle = -M_PI/73 * time * s;
	r_draw_sprite(&sp);

	sp.sprite = slave->sprites.outer;
	sp.rotation.angle = +M_PI/73 * time * s;
	r_draw_sprite(&sp);

	sp.sprite = slave->sprites.core;
	sp.rotation.angle = 0;
	sp.color = color_mul_scalar(RGBA(0.4, 0.4, 0.4, 0.1), opacity);
	sp.pos.as_cmplx += 3 * cdir(M_PI/72 * time * s);
	r_draw_sprite(&sp);
}

Boss *stagex_spawn_yumemi(cmplx pos) {
	Boss *yumemi = create_boss("Okazaki Yumemi", "yumemi", pos - 400 * I);
	boss_set_portrait(yumemi, "yumemi", NULL, "normal");
	yumemi->shadowcolor = RGBA(0.5, 0.0, 0.22, 1);
	yumemi->glowcolor = RGBA(0.30, 0.0, 0.12, 0);
	yumemi->move = move_towards(pos, 0.01);
	yumemi->pos = pos;

	return yumemi;
}

void stagex_init_yumemi_slave(YumemiSlave *slave, cmplx pos, int type) {
	slave->pos = pos;
	slave->ent.draw_func = draw_yumemi_slave;
	slave->ent.draw_layer = LAYER_BOSS - 1;
	slave->spawn_time = STAGE.frames;

	switch(type) {
		case 0:
			slave->sprites.core = res_sprite("stagex/yumemi_slaves/zero_core");
			slave->sprites.frame = res_sprite("stagex/yumemi_slaves/zero_frame");
			slave->sprites.outer = res_sprite("stagex/yumemi_slaves/zero_outer");
			slave->rotation_factor = 1;
			break;

		case 1:
			slave->sprites.core = res_sprite("stagex/yumemi_slaves/one_core");
			slave->sprites.frame = res_sprite("stagex/yumemi_slaves/one_frame");
			slave->sprites.outer = res_sprite("stagex/yumemi_slaves/one_outer");
			slave->rotation_factor = -1;
			break;

		default: UNREACHABLE;
	}
}

TASK(yumemi_slave_fadein, { BoxedYumemiSlave slave; }) {
	YumemiSlave *slave = TASK_BIND(ARGS.slave);

	slave->alpha = 0;
	slave->glitch_strength = 1;

	while(
		fapproach_p(&slave->alpha,           1.0f, 1.0f/60.0f) < 0.0f ||
		fapproach_p(&slave->glitch_strength, 0.0f, 1.0f/80.0f) > 0.0f
	) {
		YIELD;
	}
}

TASK(yumemi_slave_fader, { BoxedYumemiSlave slave; }) {
	YumemiSlave *slave = NOT_NULL(ENT_UNBOX(ARGS.slave));
	YumemiSlave *fader = TASK_HOST_ENT(YumemiSlave);

	fader->ent.draw_func = draw_yumemi_slave;
	fader->ent.draw_layer = LAYER_BOSS - 1;
	fader->sprites = slave->sprites;
	fader->spawn_time = slave->spawn_time;
	fader->rotation_factor = slave->rotation_factor;
	fader->alpha = slave->alpha;
	fader->pos = slave->pos;
	fader->glitch_strength = 1;

	slave = NULL;

	while(fapproach_p(&fader->alpha, 0.0f, 1.0f / 60.0f) > 0) {
		YIELD;
	}
}

YumemiSlave *stagex_host_yumemi_slave(cmplx pos, int type) {
	YumemiSlave *slave = TASK_HOST_ENT(YumemiSlave);
	TASK_HOST_EVENTS(slave->events);
	stagex_init_yumemi_slave(slave, pos, type);
	INVOKE_TASK(yumemi_slave_fadein, ENT_BOX(slave));
	INVOKE_TASK_AFTER(&slave->events->despawned, yumemi_slave_fader, ENT_BOX(slave));
	return slave;
}

void stagex_despawn_yumemi_slave(YumemiSlave *slave) {
	coevent_signal_once(&slave->events->despawned);
}

void stagex_draw_yumemi_portrait_overlay(SpriteParams *sp, StageInstance *stage) {
	StageXDrawData *draw_data = stagex_get_draw_data();

	sp->sprite = res_sprite("dialog/yumemi_misc_code_mask");
	sp->shader = res_shader("sprite_yumemi_overlay");
	sp->aux_textures[0] = res_texture("stageex/code");
	sp->shader_params = (SpriteShaderCustomParams) {
		stage->frames / 60.0,
		draw_data->codetex_aspect[0],
		draw_data->codetex_aspect[1],
		draw_data->codetex_num_segments,
	};

	r_draw_sprite(sp);
}

static void render_spellbg_mask(Framebuffer *fb, int frames) {
	r_state_push();
	r_framebuffer(fb);
	r_blend(BLEND_NONE);
	r_clear(CLEAR_COLOR, RGBA(0, 0, 0, 1), 1);
	r_shader("yumemi_spellbg_voronoi");
	r_mat_mv_push();
	r_mat_mv_scale(VIEWPORT_W, VIEWPORT_H, 1);
	r_mat_mv_translate(0.5, 0.5, 0);
	r_uniform_float("time", frames / 60.0f);
	r_uniform_vec4("color", 0.1, 0.2, 0.05, 1.0);
	r_draw_quad();
	r_mat_mv_pop();
	r_state_pop();
}

void stagex_draw_yumemi_spellbg_voronoi(Boss *boss, int time) {
	StageXDrawData *draw_data = stagex_get_draw_data();
	render_spellbg_mask(draw_data->fb.spell_background_lq, time + boss->current->starttime);

	r_state_push();
	r_blend(BLEND_NONE);
	r_clear(CLEAR_COLOR, RGBA(0, 0, 0, 1), 1);
	r_shader("yumemi_spellbg_voronoi_compose");
	r_uniform_sampler("tex2", r_framebuffer_get_attachment(draw_data->fb.spell_background_lq, FRAMEBUFFER_ATTACH_COLOR0));
	// fbutil_draw_tex(draw_data->fb.spell_background_lq, VIEWPORT_W, VIEWPORT_H);
	fill_viewport(0, time/700.0+0.5, 0, "stageex/bg");
	r_state_pop();
}
