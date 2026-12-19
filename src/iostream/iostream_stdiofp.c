/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "iostream_stdiofp.h"
#include <SDL3/SDL_error.h>

#include <errno.h>
#include <stdio.h>

// NOTE: Copypasted from https://github.com/libsdl-org/SDL/blob/0aa1022358e09e6bb22a1087c51a10c954a8ab18/docs/README-migration.md

typedef struct IOStreamStdioFPData {
	FILE *fp;
	bool autoclose;
} IOStreamStdioFPData;

static Sint64 SDLCALL stdio_seek(void *userdata, Sint64 offset, SDL_IOWhence whence)
{
	FILE *fp = ((IOStreamStdioFPData *) userdata)->fp;
	int stdiowhence;

	switch (whence) {
		case SDL_IO_SEEK_SET:
			stdiowhence = SEEK_SET;
			break;
		case SDL_IO_SEEK_CUR:
			stdiowhence = SEEK_CUR;
			break;
		case SDL_IO_SEEK_END:
			stdiowhence = SEEK_END;
			break;
		default:
			SDL_SetError("Unknown value for 'whence'");
			return -1;
	}

	if (fseek(fp, offset, stdiowhence) == 0) {
		const Sint64 pos = ftell(fp);
		if (pos < 0) {
			SDL_SetError("Couldn't get stream offset");
			return -1;
		}
		return pos;
	}
	SDL_SetError("Seek error");
	return -1;
}

static size_t SDLCALL stdio_read(void *userdata, void *ptr, size_t size, SDL_IOStatus *status)
{
	FILE *fp = ((IOStreamStdioFPData *) userdata)->fp;
	const size_t bytes = fread(ptr, 1, size, fp);
	if (bytes == 0 && ferror(fp)) {
		*status = SDL_IO_STATUS_ERROR;
		SDL_SetError("Read error");
	} else if (feof(fp)) {
		*status = SDL_IO_STATUS_EOF;
	}
	return bytes;
}

static size_t SDLCALL stdio_write(void *userdata, const void *ptr, size_t size, SDL_IOStatus *status)
{
	FILE *fp = ((IOStreamStdioFPData *) userdata)->fp;
	const size_t bytes = fwrite(ptr, 1, size, fp);
	if (bytes == 0 && ferror(fp)) {
		*status = SDL_IO_STATUS_ERROR;
		SDL_SetError("Write error");
	}
	return bytes;
}

static bool SDLCALL stdio_close(void *userdata)
{
	IOStreamStdioFPData *fpdata = (IOStreamStdioFPData *) userdata;
	bool status = true;
	if (fpdata->autoclose) {
		if (fclose(fpdata->fp) != 0) {
			status = SDL_SetError("Write error");
		}
	}
	SDL_free(fpdata);
	return status;
}

static bool stdio_flush(void *userdata, SDL_IOStatus *status) {
	IOStreamStdioFPData *fpdata = (IOStreamStdioFPData *) userdata;

	if (fflush(fpdata->fp) != 0) {
		if (errno == EAGAIN) {
			*status = SDL_IO_STATUS_NOT_READY;
			return false;
		} else {
			return SDL_SetError("Error flushing datastream: %s", strerror(errno));
		}
	}

	return true;
}

SDL_IOStream *iostream_from_fp(FILE *fp, bool autoclose)
{
	SDL_IOStreamInterface iface;
	IOStreamStdioFPData *fpdata;
	SDL_IOStream *io;

	fpdata = (IOStreamStdioFPData *) SDL_malloc(sizeof (*fpdata));
	if (!fpdata) {
		return NULL;
	}

	SDL_INIT_INTERFACE(&iface);
	/* There's no stdio_size because SDL_GetIOSize emulates it the same way we'd do it for stdio anyhow. */
	iface.seek = stdio_seek;
	iface.read = stdio_read;
	iface.write = stdio_write;
	iface.close = stdio_close;
	iface.flush = stdio_flush;

	fpdata->fp = fp;
	fpdata->autoclose = autoclose;

	io = SDL_OpenIO(&iface, fpdata);
	if (!io) {
		iface.close(fpdata);
	}

	SDL_PropertiesID props = SDL_GetIOProperties(io);
	assume(props != 0);
	SDL_SetPointerProperty(props, SDL_PROP_IOSTREAM_STDIO_FILE_POINTER, fp);

	return io;
}
