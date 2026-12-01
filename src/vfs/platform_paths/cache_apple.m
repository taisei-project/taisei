/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2019, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2019, Andrei Alexeyev <akari@taisei-project.org>.
*/

#include "platform_paths.h"
#include "../syspath_public.h"

#include "platform/syspath.h"
#include "util.h"

#import <Foundation/NSArray.h>
#import <Foundation/NSPathUtilities.h>

const char *vfs_platformpath_cache(void) {
	static char *cached;

	if(!cached) { @autoreleasepool {
		NSArray *array = NSSearchPathForDirectoriesInDomains(NSCachesDirectory, NSUserDomainMask, YES);

		if([array count] > 0) {
			const char *path = [[array objectAtIndex:0] fileSystemRepresentation];

			if(path) {
				cached = syspath_join_alloc(path, "taisei");
			}
		}
	}}

	return cached;
}
