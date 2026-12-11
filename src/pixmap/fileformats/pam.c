/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "fileformats.h"

#include "log.h"
#include "memory/scratch.h"

static const uint8_t pam_magic[] = { 'P', '7', '\n' };

static bool px_pam_probe(SDL_IOStream *stream) {
	uint8_t magic[sizeof(pam_magic)] = {};
	SDL_ReadIO(stream, magic, sizeof(magic));
	return !memcmp(magic, pam_magic, sizeof(magic));
}

static const char *tupletype(PixmapLayout layout) {
	switch(layout) {
		case PIXMAP_LAYOUT_R:		return "GRAYSCALE";
		case PIXMAP_LAYOUT_RG:		return "GRAYSCALE_ALPHA";
		case PIXMAP_LAYOUT_RGB:		return "RGB";
		case PIXMAP_LAYOUT_RGBA:	return "RGB_ALPHA";
	}

	UNREACHABLE;
}

static bool px_pam_save(
	SDL_IOStream *stream, const Pixmap *src_pixmap, const PixmapSaveOptions *base_opts
) {
	if(
		pixmap_format_is_compressed(src_pixmap->format) ||
		pixmap_format_is_float(src_pixmap->format) ||
		pixmap_format_depth(src_pixmap->format) > 16
	) {
		log_error("Can't write %s image to PAM", pixmap_format_name(src_pixmap->format));
		return false;
	}

	WITH_SCRATCH(s) {
		auto buf = STRBUF(s);
		strbuf_reserve(&buf, 64);
		strbuf_ncat(&buf, sizeof(pam_magic), (char*)pam_magic);
		strbuf_printf(&buf, "WIDTH %u\n", src_pixmap->width);
		strbuf_printf(&buf, "HEIGHT %u\n", src_pixmap->height);
		strbuf_printf(&buf, "DEPTH %u\n", pixmap_format_layout(src_pixmap->format));
		strbuf_printf(&buf, "MAXVAL %u\n", (1u << pixmap_format_depth(src_pixmap->format)) - 1);
		strbuf_printf(&buf, "TUPLTYPE %s\n", tupletype(pixmap_format_layout(src_pixmap->format)));
		strbuf_cat(&buf, "ENDHDR\n");

		size_t header_size = strbuf_ofs(&buf);
		size_t written = SDL_WriteIO(stream, buf.start, header_size);

		if(UNLIKELY(written != header_size)) {
			log_sdl_error(LOG_ERROR, "SDL_WriteIO");
			return false;
		}
	}

	void *to_write = src_pixmap->data.untyped;
	uint16_t *swapped = NULL;
	bool swap_needed = (pixmap_format_depth(src_pixmap->format) > 8 && SDL_BYTEORDER != SDL_BIG_ENDIAN);

	if(swap_needed) {
		to_write = swapped = mem_alloc(src_pixmap->data_size);
		size_t n = src_pixmap->data_size / sizeof(*swapped);

		for(size_t i = 0; i < n; ++i) {
			swapped[i] = SDL_Swap16BE(src_pixmap->data.r16[i].r);
		}
	}

	size_t written = SDL_WriteIO(stream, to_write, src_pixmap->data_size);
	mem_free(swapped);

	if(UNLIKELY(written != src_pixmap->data_size)) {
		log_sdl_error(LOG_ERROR, "SDL_WriteIO");
		return false;
	}

	return true;
}

PixmapFileFormatHandler pixmap_fileformat_pam = {
	.probe = px_pam_probe,
	.save = px_pam_save,
	.filename_exts = (const char*[]) { "pam", NULL },
	.name = "PAM",
};
