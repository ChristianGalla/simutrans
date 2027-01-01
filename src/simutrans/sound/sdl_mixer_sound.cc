/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

// Sound with SDL_mixer.dll (not changing the volume of other programs)

#include <SDL.h>
#include <SDL_mixer.h>
#include <string.h>
#include "sound.h"
#include "../simdebug.h"


/*
 * flag if sound module should be used
 */
static int use_sound = 0;

/* this list contains all the samples
 */
static Mix_Chunk *samples[64];

/* all samples are stored chronologically there
 */
static int samplenumber = 0;

static unsigned int voice_count = 0;


/**
 * Sound initialisation routine
 */
bool dr_init_sound()
{
	int sound_ok = 0;
	if(use_sound!=0) {
		return true; // avoid init twice
	}
	use_sound = 1;

	// initialize SDL sound subsystem
	if (SDL_InitSubSystem(SDL_INIT_AUDIO) != -1) {

		// open an audio channel

		int freq = 22050;
		int channels = 1;
		unsigned short int format = AUDIO_S16SYS;
		int samples = 1024;

		if (Mix_OpenAudio(freq, format, channels, samples) != -1) {
			Mix_QuerySpec(&freq, &format,  &channels);
			// check if we got the right audio format
			if (format == AUDIO_S16SYS) {
				// finished initializing
				sound_ok = 1;

				// start playing sounds
				Mix_ResumeMusic();

			}
			else {
				dbg->error("dr_init_sound()","Open audio channel doesn't meet requirements. Muting");
				Mix_CloseAudio();
				SDL_QuitSubSystem(SDL_INIT_AUDIO);
			}


		}
		else {
			dbg->error("dr_init_sound()","Could not open required audio channel. Muting");
			SDL_QuitSubSystem(SDL_INIT_AUDIO);
		}
	}
	else {
		dbg->error("dr_init_sound()","Could not initialize sound system. Muting");
	}

	use_sound = sound_ok ? 1: -1;
	return sound_ok;
}



/*
 * loads a sample
 *
 * @param filename
 * @return a handle for that sample or -1 on failure
 */
int dr_load_sample(const char *filename)
{
	if(use_sound>0  &&  samplenumber<64) {

		Mix_Chunk *smp;

		/* load the sample */
		smp = Mix_LoadWAV(filename);
		if (smp == NULL) {
			dbg->warning("dr_load_sample()", "could not load wav (%s)", SDL_GetError());
			return -1;
		}

		samples[samplenumber] = smp;
		dbg->message("dr_load_sample()", "Loaded %s to sample %i.", filename, samplenumber);

		return samplenumber++;
	}
	if(  use_sound > 0  &&  samplenumber >= 64  ) {
		dbg->warning("dr_load_sample()", "Could not load '%s': sample limit reached", filename);
	}
	return -1;
}


void dr_set_voice_count(const unsigned int count)
{
	if(  use_sound <= 0  ) {
		return;
	}
	SDL_LockAudio();
	voice_count = (unsigned int)Mix_AllocateChannels((int)count);
	SDL_UnlockAudio();
}


bool dr_start_sample(const unsigned int voice, const int sample_number, const int volume)
{
	if(  use_sound <= 0  ||  voice >= voice_count  ||  sample_number < 0  ||  sample_number >= samplenumber  ) {
		return false;
	}
	SDL_LockAudio();
	Mix_Volume((int)voice, (volume * MIX_MAX_VOLUME) / 256);
	const int played = Mix_PlayChannel((int)voice, samples[sample_number], 0);
	SDL_UnlockAudio();
	return played >= 0;
}


bool dr_voice_busy(const unsigned int voice)
{
	if(  use_sound <= 0  ||  voice >= voice_count  ) {
		return false;
	}
	SDL_LockAudio();
	const bool busy = Mix_Playing((int)voice) != 0;
	SDL_UnlockAudio();
	return busy;
}
