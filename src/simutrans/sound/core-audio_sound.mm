/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

/*
 * Apple OSX Core Audio MIDI routine added by Leopard
 */
#include "sound.h"

#import <Foundation/NSArray.h>
#import <Foundation/NSString.h>
#import <QTKit/QTMovie.h>
#import <stdio.h>


static NSMutableArray *sound_files;
static NSMutableArray *voice_movies;


bool dr_init_sound()
{
	printf("Sound system Initialise\n");
	printf("Wave File database\n");
	sound_files = [[NSMutableArray alloc] initWithCapacity: 128];
	voice_movies = [[NSMutableArray alloc] init];
	printf("Sound system Initialisation complete\n");
	return true;
}


int dr_load_sample(char const* const filename)
{
	NSString* const s = [NSString stringWithUTF8String: filename];
	QTMovie*  const m = [QTMovie movieWithFile: s error: nil];
	if (!m) {
		printf("** Warning, unable to open wav file %s\n", filename);
		return -1;
	}

	@synchronized(sound_files) {
		[sound_files addObject: s];
	}

	int const i = [sound_files count] - 1;
	printf("Load WAV (%d): %s\n", i, filename);
	return i;
}


void dr_set_voice_count(const unsigned int count)
{
	@synchronized(voice_movies) {
		while ([voice_movies count] > count) {
			id const movie = [voice_movies lastObject];
			if (movie != [NSNull null]) {
				[movie stop];
			}
			[voice_movies removeLastObject];
		}
		while ([voice_movies count] < count) {
			[voice_movies addObject: [NSNull null]];
		}
	}
}


bool dr_start_sample(const unsigned int voice, const int key, const int volume)
{
	if (key < 0 || key >= (int)[sound_files count] || voice >= [voice_movies count]) {
		return false;
	}

	NSString *const filename = [sound_files objectAtIndex: key];
	QTMovie *const movie = [QTMovie movieWithFile: filename error: nil];
	if (!movie) {
		return false;
	}
	[movie setVolume: (volume < 0 ? 0 : volume > 255 ? 255 : volume) / 255.f];
	[movie play];

	@synchronized(voice_movies) {
		id const old_movie = [voice_movies objectAtIndex: voice];
		if (old_movie != [NSNull null]) {
			[old_movie stop];
		}
		[voice_movies replaceObjectAtIndex: voice withObject: movie];
	}
	return true;
}


bool dr_voice_busy(const unsigned int voice)
{
	@synchronized(voice_movies) {
		if (voice >= [voice_movies count]) {
			return false;
		}
		id const movie = [voice_movies objectAtIndex: voice];
		return movie != [NSNull null]  &&  [movie rate] != 0;
	}
}
