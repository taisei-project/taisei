/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "dialog.h"

#include "gamesession.h"
#include "i18n/i18n.h"
#include "portrait.h"
#include "resource/font.h"
#include "stage.h"

enum {
	DIALOG_TITLE_TIMEOUT = 720,
};

void dialog_init(Dialog *d) {
	*d = (typeof(*d)) {};
	d->state = DIALOG_STATE_IDLE;
	d->text.current = &d->text.buffers[0];
	d->text.fading_out = &d->text.buffers[1];
	COEVENT_INIT_ARRAY(d->events);
}

void dialog_deinit(Dialog *d) {
	COEVENT_CANCEL_ARRAY(d->events);

	for(DialogActor *a = d->actors.first; a; a = a->next) {
		if(a->composite.tex) {
			r_texture_destroy(a->composite.tex);
		}
	}
}

void dialog_add_actor(Dialog *d, DialogActor *a, const char *name, DialogSide side) {
	*a = (typeof(*a)) {
		.name = name,
		.face = "normal",
		.side = side,
		.target_opacity = 1,
		.composite_dirty = true,
		.speech_color = (side == DIALOG_SIDE_RIGHT) ? RGB(0.6, 0.6, 1.0) : RGB(1.0, 1.0, 1.0),
	};

	alist_append(&d->actors, a);
}

void dialog_actor_set_face(DialogActor *a, const char *face) {
	log_debug("[%s] %s --> %s", a->name, a->face, face);
	if(a->face != face) {
		a->face = face;
		a->composite_dirty = true;
	}
}

void dialog_actor_set_variant(DialogActor *a, const char *variant) {
	log_debug("[%s] %s --> %s", a->name, a->variant, variant);
	if(a->variant != variant) {
		a->variant = variant;
		a->composite_dirty = true;
	}
}

void dialog_update(Dialog *d) {
	if(d->text.current->text) {
		fapproach_p(&d->text.current->opacity, 1, 1/120.0f);
	} else {
		d->text.current->opacity = 0;
	}

	if(d->text.fading_out->text) {
		fapproach_p(&d->text.fading_out->opacity, 0, 1/60.0f);
	} else {
		d->text.fading_out->opacity = 0;
	}

	if(
		d->state == DIALOG_STATE_FADEOUT ||
		(
			d->text.current->opacity == 0 &&
			d->text.fading_out->opacity < 0.25
		)
	) {
		fapproach_asymptotic_p(&d->opacity, 0, 0.1, 1e-3);
	} else {
		fapproach_asymptotic_p(&d->opacity, 1, 0.05, 1e-3);
	}

	const float offset_per_actor = 32;
	float target_offsets[2] = {};

	for(DialogActor *a = d->actors.last; a; a = a->prev) {
		fapproach_asymptotic_p(&a->offset.x, target_offsets[a->side], 0.10, 1e-3);
		target_offsets[a->side] += offset_per_actor;

		if(d->state == DIALOG_STATE_FADEOUT) {
			fapproach_asymptotic_p(&a->opacity, 0, 0.12, 1e-3);
		} else {
			fapproach_asymptotic_p(&a->opacity, a->target_opacity, 0.04, 1e-3);
		}

		fapproach_asymptotic_p(&a->focus, a->target_focus, 0.12, 1e-3);
	}

	if(d->title.activated_time > 0) {
		int timeout = d->title.activated_time - STAGE.frames + DIALOG_TITLE_TIMEOUT;

		if(timeout > 0 && d->state != DIALOG_STATE_FADEOUT) {
			fapproach_asymptotic_p(&d->title.main_alpha, 1.0f, 0.02f, 1e-3f);
			if(d->title.main_alpha >= 0.6f ) {
				fapproach_asymptotic_p(&d->title.sub_alpha, 1.0f, 0.015f, 1e-3f);
			}
		} else {
			if(d->title.sub_alpha <= 0.8f) {
				fapproach_asymptotic_p(&d->title.main_alpha, 0.0f, 0.01f, 1e-3f);
			}
			fapproach_asymptotic_p(&d->title.sub_alpha, 0.0f, 0.01f, 1e-3f);

			if(d->title.main_alpha == 0.0f && d->title.sub_alpha == 0.0f) {
				d->title.activated_time = 0;
			}
		}
	}
}

void dialog_skippable_wait(Dialog *d, int timeout) {
	CoEventSnapshot snap = coevent_snapshot(&d->events.skip_requested);

	assert(d->state == DIALOG_STATE_IDLE);
	d->state = DIALOG_STATE_WAITING_FOR_SKIP;

	while(timeout > 0) {
		dialog_update(d);

		--timeout;
		YIELD;

		if(coevent_poll(&d->events.skip_requested, &snap) != CO_EVENT_PENDING) {
			log_debug("Skipped with %i remaining", timeout);
			break;
		}
	}

	assert(d->state == DIALOG_STATE_WAITING_FOR_SKIP);
	d->state = DIALOG_STATE_IDLE;

	if(timeout == 0) {
		log_debug("Timed out");
	}
}

int dialog_util_estimate_wait_timeout_from_text(const char *text) {
	return 1800;
}

static void dialog_set_text(Dialog *d, const char *text, const Color *clr) {
	DialogTextBuffer *temp = d->text.current;
	d->text.current = d->text.fading_out;
	d->text.fading_out = temp;

	d->text.current->color = *clr;
	d->text.current->text = text;
}

void dialog_focus_actor(Dialog *d, DialogActor *actor) {
	for(DialogActor *a = d->actors.first; a; a = a->next) {
		a->target_focus = 0;
	}

	actor->target_focus = 1;

	// make focused actor drawn on top of everyone else
	alist_unlink(&d->actors, actor);
	alist_append(&d->actors, actor);
}

void dialog_message_ex(Dialog *d, const DialogMessageParams *params) {
	assume(params->actor != NULL);
	assume(params->text != NULL);


	dialog_set_text(d, params->text, &params->actor->speech_color);
	dialog_focus_actor(d, params->actor);

	if(params->implicit_wait) {
		assume(params->wait_timeout > 0);

		if(params->wait_skippable) {
			dialog_skippable_wait(d, params->wait_timeout);
		} else {
			WAIT(params->wait_timeout);
		}
	}
}

static void _dialog_message(Dialog *d, DialogActor *actor, const char *text, bool skippable, int delay) {
	DialogMessageParams p = {};
	p.actor = actor;
	p.text = text;
	p.implicit_wait = true;
	p.wait_skippable = skippable;
	p.wait_timeout = delay;
	dialog_message_ex(d, &p);
}

void dialog_message(Dialog *d, DialogActor *actor, const char *text) {
	_dialog_message(d, actor, text, true, dialog_util_estimate_wait_timeout_from_text(text));
}

void dialog_message_unskippable(Dialog *d, DialogActor *actor, const char *text, int delay) {
	_dialog_message(d, actor, text, false, delay);
}

void dialog_end(Dialog *d) {
	d->state = DIALOG_STATE_FADEOUT;
	coevent_signal(&d->events.fadeout_began);

	for(DialogActor *a = d->actors.first; a; a = a->next) {
		a->target_opacity = 0;
	}

	wait_for_fadeout: {
		if(d->opacity > 0) {
			YIELD;
			goto wait_for_fadeout;
		}

		for(DialogActor *a = d->actors.first; a; a = a->next) {
			if(a->opacity > 0) {
				YIELD;
				goto wait_for_fadeout;
			}
		}
	}

	coevent_signal(&d->events.fadeout_ended);
	dialog_deinit(d);
}

static void dialog_actor_update_composite(DialogActor *a) {
	assume(a->name != NULL);
	assume(a->face != NULL);

	if(!a->composite_dirty) {
		return;
	}

	log_debug("%s (%p) is dirty; face=%s; variant=%s", a->name, (void*)a, a->face, a->variant);

	if(a->composite.tex != NULL) {
		log_debug("destroyed texture at %p", (void*)a->composite.tex);
		r_texture_destroy(a->composite.tex);
	}

	portrait_render_byname(a->name, a->variant, a->face, &a->composite);
	log_debug("created texture at %p", (void*)a->composite.tex);
	a->composite_dirty = false;
}

void dialog_show_title(Dialog *dialog, DialogActor *actor, char *name, char *title) {
	dialog->title.name = name;
	dialog->title.text = title;
	dialog->title.activated_time = STAGE.frames;
}

static void dialog_title_draw(Dialog *dialog, StageInstance *stage) {
	auto main_font = res_font("big");
	auto sub_font = res_font("standard");
	const char *title_name = _(dialog->title.name);
	const char *title_text = _(dialog->title.text);
	float main_width = text_width(main_font, title_name, 0);
	float sub_width = text_width(sub_font, title_text, 0);

	float a = (stage->frames - dialog->title.activated_time) / (float)DIALOG_TITLE_TIMEOUT;
	a = tanhf(2.0f * a);

	FloatRect title_bg_rect = {
		.extent = { max(main_width, sub_width) * 1.5f, VIEWPORT_H / 8 },
		.offset = { VIEWPORT_W / 2 + 200 - 50 * a, VIEWPORT_H / 2 + 150 - 25 * a },
	};

	Sprite *bg = res_sprite("part/smoke");
	float bg_opacity = 0.2f * dialog->opacity * dialog->title.main_alpha;
	Color bg_color = RGBA_MUL_ALPHA(1, 1, 1, bg_opacity);

	r_mat_mv_push();
	r_mat_mv_translate(title_bg_rect.x, title_bg_rect.y, 0);
	r_mat_mv_scale(1.5 * title_bg_rect.w / bg->w, 1.5 * title_bg_rect.h / bg->h, 1);
	r_mat_mv_push();
	r_mat_mv_rotate(stage->frames * 1 * DEG2RAD, 0, 0, 1);
	SpriteParams bgsp = {
		.sprite = bg,
		.color = bg_color,
		.shader = res_shader("sprite_default"),
	};
	r_draw_sprite(&bgsp);
	r_mat_mv_pop();
	r_mat_mv_rotate(stage->frames * 0.5 * -1.133 * DEG2RAD, 0, 0, 1);
	r_draw_sprite(&bgsp);
	r_mat_mv_pop();

	Color clr = RGB(1, 1, 1);
	ShaderCustomParams sp = {{ dialog->opacity * dialog->title.main_alpha, 0 }};

	TextParams p = {
		.shader_ptr = res_shader("text_stagetext"),
		.shader_params = &sp,
		.aux_textures = { res_texture("titletransition") },
		.color = clr,
		.pos = { title_bg_rect.x, title_bg_rect.y - title_bg_rect.h * 0.2 },
		.align = ALIGN_CENTER,
		.font_ptr = main_font,
		.overlay_projection = &title_bg_rect,
	};

	text_draw(title_name, &p);
	p.pos.y += font_get_lineskip(main_font) * 0.75;
	p.font_ptr = sub_font;
	sp.vector[0] = dialog->opacity * dialog->title.sub_alpha;
	text_draw(title_text, &p);
}

void dialog_draw(Dialog *dialog, StageInstance *stage) {
	if(dialog == NULL) {
		return;
	}

	for(DialogActor *a = dialog->actors.first; a; a = a->next) {
		dialog_actor_update_composite(a);
	}

	r_state_push();
	r_state_push();
	r_shader("sprite_default");

	r_mat_mv_push();
	r_mat_mv_translate(VIEWPORT_X, 0, 0);

	const double dialog_width = VIEWPORT_W * 1.2;

	r_mat_mv_push();
	r_mat_mv_translate(dialog_width/2.0, 64, 0);

	for(DialogActor *a = dialog->actors.first; a; a = a->next) {
		if(a->opacity <= 0) {
			continue;
		}

		dialog_actor_update_composite(a);
		Sprite *portrait = &a->composite;
		assume(portrait->tex != NULL);

		r_mat_mv_push();

		if(a->side == DIALOG_SIDE_LEFT) {
			r_cull(CULL_FRONT);
			r_mat_mv_scale(-1, 1, 1);
		} else {
			r_cull(CULL_BACK);
		}

		if(a->opacity < 1) {
			r_mat_mv_translate(120 * (1 - a->opacity), 0, 0);
		}

		float ofs = 10 * (1 - a->focus);
		r_mat_mv_translate(ofs, ofs, 0);
		float brightness = 0.5 + 0.5 * a->focus;

		SpriteParams sp = {
			.blend = BLEND_PREMUL_ALPHA,
			.color = color_mul_scalar(RGB(brightness, brightness, brightness), a->opacity),
			.pos.x = (dialog_width - portrait->w) / 2 + 32 + a->offset.x,
			.pos.y = VIEWPORT_H - portrait->h / 2 + a->offset.y,
			.sprite = portrait,
		};

		// r_flush_sprites();
		r_draw_sprite(&sp);

		if(a->draw_dynamic_overlay) {
			a->draw_dynamic_overlay(&sp, stage);
		}

		r_mat_mv_pop();
	}

	r_mat_mv_pop();
	r_state_pop();

	FloatRect dialog_bg_rect = {
		.extent = { VIEWPORT_W-40, 110 },
		.offset = { VIEWPORT_W/2, VIEWPORT_H-55 },
	};

	r_mat_mv_push();

	if(dialog->opacity < 1) {
		r_mat_mv_translate(0, 100 * (1 - dialog->opacity), 0);
	}
	r_color4(0, 0, 0, 0.8 * dialog->opacity);
	r_mat_mv_push();
	r_mat_mv_translate(dialog_bg_rect.x, dialog_bg_rect.y, 0);
	r_mat_mv_scale(dialog_bg_rect.w, dialog_bg_rect.h, 1);
	r_shader_standard_notex();
	r_draw_quad();
	r_mat_mv_pop();

	Font *font = res_font("standard");

	r_mat_tex_push();

	dialog_bg_rect.w = VIEWPORT_W * 0.86;
	dialog_bg_rect.x -= dialog_bg_rect.w * 0.5;
	dialog_bg_rect.y -= dialog_bg_rect.h * 0.5;

	if(dialog->text.fading_out->opacity > 0) {
		text_draw_wrapped(_(dialog->text.fading_out->text), dialog_bg_rect.w, &(TextParams) {
			.shader = "text_dialog",
			.aux_textures = { res_texture("cell_noise") },
			.shader_params = &(ShaderCustomParams) {{
			 	dialog->opacity * (1.0 - (0.2 + 0.8 * (1 - dialog->text.fading_out->opacity))), 1
			}},
			.color = color_mul_scalar(dialog->text.fading_out->color, dialog->opacity),
			.pos = { VIEWPORT_W/2, VIEWPORT_H-110 + font_get_lineskip(font) },
			.align = ALIGN_CENTER,
			.font_ptr = font,
			.overlay_projection = &dialog_bg_rect,
		});
	}

	if(dialog->text.current->opacity > 0) {
		text_draw_wrapped(_(dialog->text.current->text), dialog_bg_rect.w, &(TextParams) {
			.shader = "text_dialog",
			.aux_textures = { res_texture("cell_noise") },
			.shader_params = &(ShaderCustomParams) {{ dialog->opacity * dialog->text.current->opacity, 0 }},
			.color = color_mul_scalar(dialog->text.current->color, dialog->opacity),
			.pos = { VIEWPORT_W/2, VIEWPORT_H-110 + font_get_lineskip(font) },
			.align = ALIGN_CENTER,
			.font_ptr = font,
			.overlay_projection = &dialog_bg_rect,
		});
	}

	if(dialog->title.activated_time > 0) {
		dialog_title_draw(dialog, stage);
	}

	r_mat_tex_pop();
	r_mat_mv_pop();
	r_mat_mv_pop();
	r_state_pop();
}

bool dialog_page(Dialog *d) {
	if(d->state == DIALOG_STATE_WAITING_FOR_SKIP) {
		coevent_signal(&d->events.skip_requested);
		return true;
	}

	return false;
}

bool dialog_is_active(Dialog *d) {
	return d && d->state != DIALOG_STATE_FADEOUT;
}

void dialog_preload(ResourceGroup *rg) {
	res_group_preload(rg, RES_SHADER_PROGRAM, RESF_DEFAULT, "text_dialog", NULL);
}
