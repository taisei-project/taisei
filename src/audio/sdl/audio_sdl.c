/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "../backend.h"
#include "../stream/mixer.h"

#include "events.h"
#include "memory/scratch.h"
#include "config.h"
#include "util/env.h"
#include "util/random.h"
#include "video.h"

#define AUDIO_FREQ 48000
#define AUDIO_FORMAT SDL_AUDIO_F32
#define AUDIO_CHANNELS 2

#define SAMPLES_PER_FRAME (AUDIO_FREQ / FPS)

struct SFXImpl {
	MixerSFXImpl msfx;
};

struct BGM {
	MixerBGMImpl mbgm;
};

static struct {
	Mixer *mixer;
	SDL_AudioStream *sink;
	SDL_Mutex *lock;
	SDL_IOStream *dump_dest;
	SDL_Semaphore *sem;
	Thread *mixer_thread;
	uint8_t silence;
	bool shutting_down;
} audio;

// BEGIN MISC

INLINE void lock_audio(void) {
	SDL_LockMutex(audio.lock);
}

INLINE void unlock_audio(void) {
	SDL_UnlockMutex(audio.lock);
}

#define WITH_AUDIO_LOCK(...) ({ \
	lock_audio(); \
	auto _result = __VA_ARGS__; \
	unlock_audio(); \
	_result; \
})

static void SDLCALL mixer_callback(
	void *ignore, SDL_AudioStream *sink, int additional_amount, int total_amount
) {
	if(additional_amount > 0) {
		uint8_t data[additional_amount];
		memset(data, audio.silence, additional_amount);
		lock_audio();
		mixer_process(audio.mixer, additional_amount, data, INT_MAX);
		unlock_audio();
		SDL_PutAudioStreamData(sink, data, additional_amount);
	}
}

static void *mixer_thread(void *arg) {
	float mix_buffer[SAMPLES_PER_FRAME * AUDIO_CHANNELS];

	const int bytes_per_frame = sizeof(float) * SAMPLES_PER_FRAME * AUDIO_CHANNELS;
	int min_frame_latency = env_get("TAISEI_AUDIO_SYNC_MIN_FRAME_LATENCY", 2);
	int max_frame_latency = env_get("TAISEI_AUDIO_SYNC_MAX_FRAME_LATENCY", 4);

	min_frame_latency = max(min_frame_latency, 0);
	max_frame_latency = max(max_frame_latency, min_frame_latency + 1);

	const int max_queued_bytes = sizeof(mix_buffer) * max_frame_latency;
	const int min_queued_bytes = sizeof(mix_buffer) * min_frame_latency;

	// Mixer is not yet initialized
	SDL_WaitSemaphore(audio.sem);

	int clock = 0;

	RandomState fuck;
	rng_init(&fuck, 0);

	while(true) {
		int game_clock = audio_get_game_clock();

		if(game_clock < clock) {
			clock = game_clock;
		}

		memset(mix_buffer, audio.silence, sizeof(mix_buffer));
		(void)WITH_AUDIO_LOCK((mixer_process(audio.mixer, sizeof(mix_buffer), mix_buffer, clock - 1), 0));

		++clock;

		if(audio.dump_dest) {
			auto written = SDL_WriteIO(audio.dump_dest, mix_buffer, sizeof(mix_buffer));
			if(written != sizeof(mix_buffer)) {
				log_sdl_error(LOG_ERROR, "SDL_WriteIO");
			}
		}

		if(audio.sink) {
			int queued_bytes = SDL_GetAudioStreamQueued(audio.sink);
			if(queued_bytes <= max_queued_bytes) {
				SDL_PutAudioStreamData(audio.sink, mix_buffer, sizeof(mix_buffer));
			} else {
				log_warn("Dropped audio frame, queued bytes %i > %i", queued_bytes, max_queued_bytes);
			}

			queued_bytes = SDL_GetAudioStreamQueued(audio.sink);
			if(queued_bytes < min_queued_bytes) {
				attr_unused double num_frames = (double)(queued_bytes - min_queued_bytes) / bytes_per_frame;
				log_debug("Buffer fill level too low, catching up (approx. %f frames)", num_frames);
				SDL_TryWaitSemaphore(audio.sem);
				continue;
			}
		}

		if(audio.shutting_down) {
			if(clock < audio_get_game_clock()) {
				// Don't want to lose any frames in case we're dumping and running behind
				continue;
			} else {
				break;
			}
		}

		SDL_WaitSemaphore(audio.sem);
	}

	return NULL;
}

static bool init_sdl_audio(void) {
	uint num_drivers = SDL_GetNumAudioDrivers();

	StringBuffer buf = { acquire_scratch_arena() };
	strbuf_printf(&buf, "Available audio drivers:");

	for(uint i = 0; i < num_drivers; ++i) {
		const char *driver = SDL_GetAudioDriver(i);
		strbuf_printf(&buf, " %s", STRORNULL(driver));
	}

	log_info("%s", buf.start);
	release_scratch_arena(buf.arena);

	if(!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
		log_sdl_error(LOG_ERROR, "SDL_InitSubSystem");
		return false;
	}

	log_info("Using driver '%s'", SDL_GetCurrentAudioDriver());
	return true;
}

static bool audio_frame_event_handler(SDL_Event *event, void *arg) {
	SDL_SignalSemaphore(audio.sem);
	return false;
}

static bool init_audio_device(SDL_AudioSpec *spec, SDL_AudioStreamCallback callback) {
	int want_bufsize = config_get_int(CONFIG_MIXER_CHUNKSIZE);

	char buf[32];
	snprintf(buf, sizeof(buf), "%d", want_bufsize);
	SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, buf);

	audio.sink = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, spec, callback, NULL);

	if(!audio.sink) {
		log_sdl_error(LOG_ERROR, "SDL_OpenAudioDeviceStream");
		return false;
	}

	return true;
}

static bool audio_sdl_init_sync(void) {
	audio.sem = SDL_CreateSemaphore(0);

	if(!audio.sem) {
		log_sdl_error(LOG_ERROR, "SDL_CreateSemaphore");
		return false;
	}

	audio.mixer_thread = thread_create("mixer", mixer_thread, NULL, THREAD_PRIO_NORMAL);

	if(!audio.mixer_thread) {
		SDL_DestroySemaphore(audio.sem);
		return false;
	}

	events_register_handler(&(EventHandler) {
		.proc = audio_frame_event_handler,
		.event_type = MAKE_TAISEI_EVENT(TE_FRAME),
		.priority = EPRIO_SYSTEM,
	});

	return true;
}

static bool audio_sdl_shutdown(void);

static bool audio_sdl_init(void) {
	audio = (typeof(audio)) {};

	if(!init_sdl_audio()) {
		return false;
	}

	audio.lock = SDL_CreateMutex();

	if(UNLIKELY(!audio.lock)) {
		log_sdl_error(LOG_ERROR, "SDL_CreateMutex");
	}

	bool disable_output = env_get("TAISEI_AUDIO_NO_OUTPUT", false);
	bool syncronous = env_get("TAISEI_AUDIO_SYNC", false);
	const char *dump_filename = env_get("TAISEI_AUDIO_DUMP_FILE", "");

	if(*dump_filename) {
		audio.dump_dest = SDL_IOFromFile(dump_filename, "wb");

		if(audio.dump_dest) {
			syncronous = true;
		} else {
			log_sdl_error(LOG_ERROR, "SDL_IOFromFile");
		}
	}

	if(syncronous) {
		syncronous = audio_sdl_init_sync();
	}

	SDL_AudioSpec aspec = {
		.channels = AUDIO_CHANNELS,
		.format = AUDIO_FORMAT,
		.freq = AUDIO_FREQ,
	};

	if(disable_output) {
		log_info("Not opening audio device: output disabled by environment");
	} else if(!init_audio_device(&aspec, syncronous ? NULL : mixer_callback)) {
		audio_sdl_shutdown();
		return false;
	}

	audio.silence = SDL_GetSilenceValueForFormat(aspec.format);

	AudioStreamSpec mspec = astream_spec(aspec.format, aspec.channels, aspec.freq);
	audio.mixer = ALLOC(typeof(*audio.mixer));

	if(!mixer_init(audio.mixer, &mspec)) {
		audio_sdl_shutdown();
		return false;
	}

	SDL_ResumeAudioDevice(SDL_GetAudioStreamDevice(audio.sink));

	if(syncronous) {
		log_info("Audio subsystem initialized (SDL), synchronous mode");
	} else {
		log_info("Audio subsystem initialized (SDL)");
	}

	if(audio.dump_dest) {
		log_info("Dumping raw PCM into %s", dump_filename);
	}

	return true;
}

static bool audio_sdl_shutdown(void) {
	audio.shutting_down = true;
	events_unregister_handler(audio_frame_event_handler);

	if(audio.mixer_thread) {
		SDL_SignalSemaphore(audio.sem);
		thread_wait(audio.mixer_thread);
		audio.mixer_thread = NULL;
	}

	if(audio.dump_dest) {
		SDL_FlushIO(audio.dump_dest);
		SDL_CloseIO(audio.dump_dest);
		audio.dump_dest = NULL;
	}

	if(audio.sink) {
		SDL_PauseAudioDevice(SDL_GetAudioStreamDevice(audio.sink));
		SDL_DestroyAudioStream(audio.sink);
		audio.sink = NULL;
	}

	if(audio.sem) {
		SDL_DestroySemaphore(audio.sem);
		audio.sem = NULL;
	}

	if(audio.lock) {
		SDL_DestroyMutex(audio.lock);
		audio.lock = NULL;
	}

	SDL_QuitSubSystem(SDL_INIT_AUDIO);

	if(audio.mixer) {
		mixer_shutdown(audio.mixer);
		mem_free(audio.mixer);
		audio.mixer = NULL;
	}

	log_info("Audio subsystem deinitialized (SDL)");
	return true;
}

static bool audio_sdl_output_works(void) {
	if(audio.dump_dest) {
		// file dump should be a "working output" as far as the game is concerned
		// otherwise it won't schedule sfx at all
		return true;
	}

	if(!audio.sink) {
		return false;
	}

	SDL_AudioDeviceID dev = SDL_GetAudioStreamDevice(audio.sink);

	if(!dev) {
		return false;
	}

	return !SDL_AudioDevicePaused(dev);
}

static const char *const *audio_sdl_get_supported_exts(uint *numexts) {
	return mixer_get_supported_exts(numexts);
}

// END MISC

// BEGIN GROUP

static bool audio_sdl_group_get_channels_range(AudioChannelGroup group, int *first, int *last) {
	return mixer_group_get_channels_range(group, first, last);
}

static bool audio_sdl_group_pause(AudioChannelGroup group) {
	return WITH_AUDIO_LOCK(mixer_group_pause(audio.mixer, group));
}

static bool audio_sdl_group_resume(AudioChannelGroup group) {
	return WITH_AUDIO_LOCK(mixer_group_resume(audio.mixer, group));
}

static bool audio_sdl_group_stop(AudioChannelGroup group, double fadeout) {
	return WITH_AUDIO_LOCK(mixer_group_stop(audio.mixer, group, fadeout));
}

static bool audio_sdl_group_set_volume(AudioChannelGroup group, double vol) {
	return WITH_AUDIO_LOCK(mixer_group_set_volume(audio.mixer, group, vol));
}

// END GROUP

// BEGIN BGM

static BGMStatus audio_sdl_bgm_status(void) {
	return WITH_AUDIO_LOCK(mixer_bgm_status(audio.mixer));
}

static bool audio_sdl_bgm_play(BGM *bgm, bool loop, double position, double fadein) {
	return WITH_AUDIO_LOCK(mixer_bgm_play(
		audio.mixer, &bgm->mbgm, loop, position, fadein
	));
}

static bool audio_sdl_bgm_stop(double fadeout) {
	return WITH_AUDIO_LOCK(mixer_bgm_stop(audio.mixer, fadeout));
}

static bool audio_sdl_bgm_looping(void) {
	return WITH_AUDIO_LOCK(mixer_bgm_looping(audio.mixer));
}

static bool audio_sdl_bgm_pause(void) {
	return WITH_AUDIO_LOCK(mixer_bgm_pause(audio.mixer));
}

static bool audio_sdl_bgm_resume(void) {
	return WITH_AUDIO_LOCK(mixer_bgm_resume(audio.mixer));
}

static double audio_sdl_bgm_seek(double pos) {
	return WITH_AUDIO_LOCK(mixer_bgm_seek(audio.mixer, pos));
}

static double audio_sdl_bgm_tell(void) {
	return WITH_AUDIO_LOCK(mixer_bgm_tell(audio.mixer));
}

static BGM *audio_sdl_bgm_current(void) {
	return (BGM*)WITH_AUDIO_LOCK(mixer_bgm_current(audio.mixer));
}

// END BGM

// BEGIN BGM OBJECT

static const char *audio_sdl_obj_bgm_get_title(BGM *bgm) {
	return mixerbgm_get_title(&bgm->mbgm);
}

static const char *audio_sdl_obj_bgm_get_artist(BGM *bgm) {
	return mixerbgm_get_artist(&bgm->mbgm);
}

static const char *audio_sdl_obj_bgm_get_comment(BGM *bgm) {
	return mixerbgm_get_comment(&bgm->mbgm);
}

static double audio_sdl_obj_bgm_get_duration(BGM *bgm) {
	return mixerbgm_get_duration(&bgm->mbgm);
}

static double audio_sdl_obj_bgm_get_loop_start(BGM *bgm) {
	return mixerbgm_get_loop_start(&bgm->mbgm);
}

// END BGM OBJECT

// BEGIN SFX

static AudioBackendChannel audio_sdl_sfx_play(
	SFXImpl *sfx, AudioChannelGroup group, AudioBackendChannel chan, bool loop
) {
	int scheduled_frame;

	if(group == CHANGROUP_SFX_GAME)  {
		scheduled_frame = audio_get_game_clock();
	} else {
		scheduled_frame = -1;
	}

	return WITH_AUDIO_LOCK(mixer_sfx_play(
		audio.mixer, &sfx->msfx, group, chan, loop, scheduled_frame
	));
}

static bool audio_sdl_chan_stop(AudioBackendChannel chan, double fadeout) {
	return WITH_AUDIO_LOCK(mixer_chan_stop(audio.mixer, chan, fadeout));
}

static bool audio_sdl_chan_unstop(AudioBackendChannel chan, double fadein) {
	return WITH_AUDIO_LOCK(mixer_chan_unstop(audio.mixer, chan, fadein));
}

// END SFX

// BEGIN SFX OBJECT

static bool audio_sdl_obj_sfx_set_volume(SFXImpl *sfx, double vol) {
	return mixersfx_set_volume(&sfx->msfx, vol);
}

// END SFX OBJECT

// BEGIN LOAD

static BGM *audio_sdl_bgm_load(const char *vfspath) {
	return (BGM*)mixerbgm_load(vfspath);
}

static void audio_sdl_bgm_unload(BGM *bgm) {
	WITH_AUDIO_LOCK((mixer_notify_bgm_unload(audio.mixer, &bgm->mbgm), 0));
	mixerbgm_unload(&bgm->mbgm);
}

static SFXImpl *audio_sdl_sfx_load(const char *vfspath) {
	return (SFXImpl*)mixersfx_load(vfspath, &audio.mixer->spec);
}

static void audio_sdl_sfx_unload(SFXImpl *sfx) {
	WITH_AUDIO_LOCK((mixer_notify_sfx_unload(audio.mixer, &sfx->msfx), 0));
	mixersfx_unload(&sfx->msfx);
}

// END LOAD

AudioBackend _a_backend_sdl = {
	.name = "sdl",
	.funcs = {
		.bgm_current = audio_sdl_bgm_current,
		.bgm_load = audio_sdl_bgm_load,
		.bgm_looping = audio_sdl_bgm_looping,
		.bgm_pause = audio_sdl_bgm_pause,
		.bgm_play = audio_sdl_bgm_play,
		.bgm_resume = audio_sdl_bgm_resume,
		.bgm_seek = audio_sdl_bgm_seek,
		.bgm_status = audio_sdl_bgm_status,
		.bgm_stop = audio_sdl_bgm_stop,
		.bgm_tell = audio_sdl_bgm_tell,
		.bgm_unload = audio_sdl_bgm_unload,
		.chan_stop = audio_sdl_chan_stop,
		.chan_unstop = audio_sdl_chan_unstop,
		.get_supported_bgm_exts = audio_sdl_get_supported_exts,
		.get_supported_sfx_exts = audio_sdl_get_supported_exts,
		.group_get_channels_range = audio_sdl_group_get_channels_range,
		.group_pause = audio_sdl_group_pause,
		.group_resume = audio_sdl_group_resume,
		.group_set_volume = audio_sdl_group_set_volume,
		.group_stop = audio_sdl_group_stop,
		.init = audio_sdl_init,
		.output_works = audio_sdl_output_works,
		.sfx_load = audio_sdl_sfx_load,
		.sfx_play = audio_sdl_sfx_play,
		.sfx_unload = audio_sdl_sfx_unload,
		.shutdown = audio_sdl_shutdown,

		.object = {
			.bgm = {
				.get_artist = audio_sdl_obj_bgm_get_artist,
				.get_comment = audio_sdl_obj_bgm_get_comment,
				.get_duration = audio_sdl_obj_bgm_get_duration,
				.get_loop_start = audio_sdl_obj_bgm_get_loop_start,
				.get_title = audio_sdl_obj_bgm_get_title,
			},

			.sfx = {
				.set_volume = audio_sdl_obj_sfx_set_volume,
			},
		},
	}
};
