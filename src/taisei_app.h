/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#pragma once
#include "taisei.h"

#include "cli.h"

void taisei_app_init(CLIAction *cli);
void taisei_app_shutdown(void);

void taisei_quit(void);
bool taisei_quit_requested(void);

bool taisei_is_quit_hidden(void);
bool taisei_is_kiosk_mode(void);

void taisei_commit_persistent_data(bool async);
