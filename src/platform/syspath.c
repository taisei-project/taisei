/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "syspath.h"

char *syspath_normalize_inplace(char *path) {
	syspath_normalize(path, strlen(path) + 1, path);
	return path;
}

char *syspath_normalize_buffer(const char *path, StringBuffer *buf) {
	char temp[strlen(path)+1];
	syspath_normalize(temp, sizeof(temp), path);
	int n = strbuf_cat(buf, temp);
	return buf->pos - n;
}

char *syspath_join_alloc(const char *parent, const char *child) {
	char buf[strlen(parent) + strlen(child) + 2];
	syspath_join(buf, sizeof(buf), parent, child);
	return mem_strdup(buf);
}
