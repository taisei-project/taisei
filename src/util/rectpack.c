/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#include "rectpack.h"
#include "log.h"
#include "util.h"

/*
 *  This implements a slightly modified Guillotine rect-packing algorithm.
 *  All subdivisions are tracked with a tree data structure, which enables fairly
 *  efficient deallocation.
 */

// #define RP_DEBUG

#if defined RP_DEBUG
	#undef RP_DEBUG
	#define RP_DEBUG(...) log_debug(__VA_ARGS__)
#else
	#define RP_DEBUG(...) ((void)0)
#endif

static inline bool section_is_unused(RectPackSection *s) {
	return s->unused_list_ref.node != NULL;
}

static void node_push(RectPackSectionListNode *node, RectPackSection *s) {
	assert(node->num_occupied < RECTPACK_SECTIONS_PER_NODE);

	double w = rect_width(s->rect);
	double h = rect_height(s->rect);
	uint slot = node->num_occupied++;

	node->widths[slot] = w;
	node->heights[slot] = h;
	node->sections[slot] = s;
	node->width = max(node->width, w);
	node->height = max(node->height, h);
	++node->num_live;

	s->unused_list_ref.node = node;
	s->unused_list_ref.slot = slot;
}

INLINE uint area_bucket(double area) {
	return clamp(ilogb(area),
		RECTPACK_BUCKET_MIN, RECTPACK_BUCKET_MAX) - RECTPACK_BUCKET_MIN;
}

INLINE uint section_bucket(RectPackSection *s) {
	return area_bucket(rect_area(s->rect));
}

static void unused_push(RectPack *rp, RectPackSectionSource secsrc, RectPackSection *s) {
	assert(!section_is_unused(s));
	uint b = section_bucket(s);
	RectPackSectionListNode *node = rp->buckets[b];

	if(!node || node->num_occupied == RECTPACK_SECTIONS_PER_NODE) {
		node = mempool_acquire(secsrc.node_pool, secsrc.arena);
		node->bucket = b;
		list_push(&rp->buckets[b], node);
	}

	node_push(node, s);
}

// Remove holes left by removed sections, keeping order
static void node_compact(RectPackSectionListNode *node) {
	uint n = 0;
	double bw = 0, bh = 0;

	for(uint i = 0; i < node->num_occupied; ++i) {
		RectPackSection *s = node->sections[i];

		if(!s) {
			continue;
		}

		node->widths[n] = node->widths[i];
		node->heights[n] = node->heights[i];
		node->sections[n] = s;

		s->unused_list_ref.slot = n++;

		bw = max(bw, node->widths[i]);
		bh = max(bh, node->heights[i]);
	}

	node->num_occupied = n;
	node->width = bw;
	node->height = bh;
}

static void node_merge(
	RectPack *rp, RectPackSectionListNodePool *pool,
	RectPackSectionListNode *src, RectPackSectionListNode *dst
) {
	assert(src->next == dst);
	assert(src != &rp->root_node);
	assert(src->num_live + dst->num_live <= RECTPACK_SECTIONS_PER_NODE);

	node_compact(dst);

	for(uint i = 0; i < src->num_occupied; ++i) {
		RectPackSection *s = src->sections[i];

		if(!s) {
			continue;
		}

		uint slot = dst->num_occupied++;

		dst->widths[slot] = src->widths[i];
		dst->heights[slot] = src->heights[i];
		dst->sections[slot] = s;
		dst->width = max(dst->width, src->widths[i]);
		dst->height = max(dst->height, src->heights[i]);

		s->unused_list_ref.node = dst;
		s->unused_list_ref.slot = slot;
	}

	dst->num_live += src->num_live;
	mempool_release(pool, list_unlink(&rp->buckets[src->bucket], src));
}

static inline void section_make_used(
	RectPack *rp, RectPackSectionListNodePool *pool, RectPackSection *s
) {
	RP_DEBUG("MAKE USED: %p", s);
	assert(section_is_unused(s));

	auto node = s->unused_list_ref.node;
	uint slot = s->unused_list_ref.slot;
	s->unused_list_ref.node = NULL;

	node->widths[slot] = -1;
	node->heights[slot] = -1;
	node->sections[slot] = NULL;

	while(node->num_occupied > 0 && !node->sections[node->num_occupied - 1]) {
		--node->num_occupied;
	}

	if(--node->num_live == 0) {
		assert(node->num_occupied == 0);

		if(node == &rp->root_node) {
			node->width = node->height = 0;
		} else {
			list_unlink(&rp->buckets[node->bucket], node);
			mempool_release(pool, node);
		}

		return;
	}

	auto prev = node->prev;
	auto next = node->next;
	const uint cap = RECTPACK_SECTIONS_PER_NODE;

	if(prev && prev->num_live + node->num_live <= cap) {
		node_merge(rp, pool, prev, node);
	} else if(next && next->num_live + node->num_live <= cap) {
		node_merge(rp, pool, node, next);
	} else if(node->num_occupied - node->num_live >= cap / 2) {
		node_compact(node);
	}
}

static RectPackSection *acquire_section(RectPackSectionSource secsrc) {
	return mempool_acquire(secsrc.pool, secsrc.arena);
}

static void release_section(RectPackSectionSource secsrc, RectPackSection *s) {
	mempool_release(secsrc.pool, s);
}

void rectpack_init(RectPack *rp, double width, double height) {
	*rp = (RectPack) {
		.root.rect = {
			.top_left = CMPLX(0, 0),
			.bottom_right = CMPLX(width, height),
		},
		.root_node.bucket = area_bucket(width * height),
	};

	list_push(&rp->buckets[rp->root_node.bucket], &rp->root_node);
	node_push(&rp->root_node, &rp->root);

	RP_DEBUG("root: %gx%g %p", width, height, &rp->root);

	assert(section_is_unused(&rp->root));
	assert(rectpack_is_empty(rp));
}

bool rectpack_is_empty(RectPack *rp) {
	return section_is_unused(&rp->root);
}

void rectpack_reclaim(RectPack *rp, RectPackSectionSource secsrc, RectPackSection *s) {
	assume(s->children[0] == NULL);
	assume(s->children[1] == NULL);

	double attr_unused w = rect_width(s->rect);
	double attr_unused h = rect_height(s->rect);

	RP_DEBUG("BEGIN RECLAIM %p[%gx%g]", (void*)s, w, h);

	if(s->sibling && section_is_unused(s->sibling)) {
		RP_DEBUG("has free sibling; merging and reclaiming parent");

		RectPackSection *parent = s->parent;
		assume(parent != NULL);
		assume(s->sibling->parent == parent);
		assert(!section_is_unused(s->parent));
		assert(!section_is_unused(s));

		section_make_used(rp, secsrc.node_pool, s->sibling);

		// NOTE: the following frees s->sibling and s, in unspecified order

		release_section(secsrc, parent->children[0]);
		parent->children[0] = NULL;

		release_section(secsrc, parent->children[1]);
		parent->children[1] = NULL;

		rectpack_reclaim(rp, secsrc, parent);
		RP_DEBUG("done reclaiming parent of %p", (void*)s);
	} else {
		RP_DEBUG("added to free list");
		unused_push(rp, secsrc, s);
		assert(s != &rp->root || rectpack_is_empty(rp));
	}

	RP_DEBUG("END RECLAIM %p[%gx%g]", (void*)s, w, h);
}

static RectPackSection *select_fittest_section(
	RectPack *rp, double *width, double *height, bool allow_rotation
) {
	RectPackSection *best = NULL;
	double best_fitness = DBL_MAX;
	double w = *width, h = *height;
	double area = w * h;
	bool rotated = false;

	RP_DEBUG("trying to fit %gx%g...", w, h);

	for(uint b = area_bucket(area); b < RECTPACK_NUM_BUCKETS && !best; ++b) {
		RP_DEBUG("bucket: %i  head: %p", b, rp->buckets[b]);

		for(auto node = rp->buckets[b]; node; node = node->next) {
			RP_DEBUG("node: %p", node);

			if(!(
				(w <= node->width && h <= node->height) ||
				(allow_rotation && h <= node->width && w <= node->height)
			)) {
				RP_DEBUG("doesn't fit bounding box");
				continue;
			}

			for(uint i = node->num_occupied; i--;) {
				double sw = node->widths[i];
				double sh = node->heights[i];
				RP_DEBUG("section %i: %gx%g", i, sw, sh);

				bool fits = w <= sw && h <= sh;
				bool fits_rotated = allow_rotation && h <= sw && w <= sh;

				if(!fits && !fits_rotated) {
					RP_DEBUG("doesn't fit section");
					continue;
				}

				// best area fit
				double fitness = sw * sh - area;

				if(fitness < best_fitness) {
					best = NOT_NULL(node->sections[i]);
					best_fitness = fitness;
					rotated = !fits;

					RP_DEBUG("fitness: %g", fitness);

					if(fitness == 0) {
						goto done;
					}
				}
			}
		}
	}

done:
	if(best) {
		RP_DEBUG("fitness for %gx%g: %f (%gx%g)",
			w, h, best_fitness, rect_width(best->rect), rect_height(best->rect));
	} else {
		RP_DEBUG("%gx%g doesn't fit at all", w, h);
	}

	if(rotated) {
		SWAP(*width, *height);
	}

	return best;
}

static RectPackSection *split_horizontal(
	RectPack *rp, RectPackSectionSource secsrc, RectPackSection *s, double width, double height);
static RectPackSection *split_vertical(
	RectPack *rp, RectPackSectionSource secsrc, RectPackSection *s, double width, double height);

static RectPackSection *split_horizontal(
	RectPack *rp, RectPackSectionSource secsrc,  RectPackSection *s, double width, double height
) {
	RP_DEBUG("splitting section %p of size %gx%g for rect %gx%g", (void*)s, rect_width(s->rect), rect_height(s->rect), width, height);

	assert(rect_width(s->rect) >= width);
	assert(rect_height(s->rect) >= height);

	if(rect_height(s->rect) == height) {
		assert(rect_width(s->rect) > width);
		RP_DEBUG("delegated to vertical split");
		return split_vertical(rp, secsrc, s, width, height);
	}

	auto sub = acquire_section(secsrc);
	rect_set_xywh(&sub->rect,
		rect_x(s->rect),
		rect_y(s->rect),
		rect_width(s->rect),
		height
	);

	assert(!section_is_unused(sub));

	sub->parent = s;
	s->children[0] = sub;
	s->children[1] = acquire_section(secsrc);
	rect_set_xywh(&s->children[1]->rect,
		rect_x(s->rect),
		rect_y(s->rect) + height,
		rect_width(s->rect),
		rect_height(s->rect) - height
	);
	s->children[1]->parent = s;
	sub->sibling = s->children[1];
	s->children[1]->sibling = sub;
	unused_push(rp, secsrc, s->children[1]);

	attr_unused auto s0 = s->children[0];
	attr_unused auto s1 = s->children[1];

	RP_DEBUG("made new subsections from %p: %p[%gx%g]; %p[%gx%g]",
		s,
		s0, rect_width(s0->rect), rect_height(s0->rect),
		s1, rect_width(s1->rect), rect_height(s1->rect)
	);

	if(rect_width(sub->rect) != width) {
		sub = split_vertical(rp, secsrc, sub, width, height);
	}

	return sub;
}

static RectPackSection *split_vertical(
	RectPack *rp, RectPackSectionSource secsrc, RectPackSection *s, double width, double height
) {
	assert(rect_width(s->rect) >= width);
	assert(rect_height(s->rect) >= height);

	RP_DEBUG("splitting section %p of size %gx%g for rect %gx%g", (void*)s, rect_width(s->rect), rect_height(s->rect), width, height);

	if(rect_width(s->rect) == width) {
		assert(rect_height(s->rect) > height);
		RP_DEBUG("delegated to horizontal split");
		return split_horizontal(rp, secsrc, s, width, height);
	}

	auto sub = acquire_section(secsrc);
	rect_set_xywh(&sub->rect,
		rect_x(s->rect),
		rect_y(s->rect),
		width,
		rect_height(s->rect)
	);

	assert(!section_is_unused(sub));

	sub->parent = s;
	s->children[0] = sub;
	s->children[1] = acquire_section(secsrc);
	rect_set_xywh(&s->children[1]->rect,
		rect_x(s->rect) + width,
		rect_y(s->rect),
		rect_width(s->rect) - width,
		rect_height(s->rect)
	);
	s->children[1]->parent = s;
	sub->sibling = s->children[1];
	s->children[1]->sibling = sub;
	unused_push(rp, secsrc, s->children[1]);

	attr_unused auto s0 = s->children[0];
	attr_unused auto s1 = s->children[1];

	RP_DEBUG("made new subsections from %p: %p[%gx%g]; %p[%gx%g]",
		s,
		s0, rect_width(s0->rect), rect_height(s0->rect),
		s1, rect_width(s1->rect), rect_height(s1->rect)
	);

	if(rect_height(sub->rect) != height) {
		sub = split_horizontal(rp, secsrc, sub, width, height);
	}

	return sub;
}

static RectPackSection *split(
	RectPack *rp, RectPackSectionSource secsrc, RectPackSection *s, double width, double height
) {
	// short leftover axis split

	if(rect_width(s->rect) - width < rect_height(s->rect) - height) {
		return split_horizontal(rp, secsrc, s, width, height);
	} else {
		return split_vertical(rp, secsrc, s, width, height);
	}
}

RectPackSection *rectpack_add(
	RectPack *rp,
	RectPackSectionSource secsrc,
	double width,
	double height,
	bool allow_rotation
) {
	RectPackSection *s = select_fittest_section(rp, &width, &height, allow_rotation);

	if(UNLIKELY(s == NULL)) {
		return NULL;
	}

	section_make_used(rp, secsrc.node_pool, s);

	if(rect_width(s->rect) == width && rect_height(s->rect) == height) {
		return s;
	}

	return split(rp, secsrc, s, width, height);
}

Rect rectpack_section_rect(RectPackSection *s) {
	return s->rect;
}
