/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#pragma once
#include "taisei.h"

#include "geometry.h"
#include "list.h"
#include "memory/mempool.h"

typedef struct RectPack RectPack;
typedef struct RectPackSection RectPackSection;
typedef MEMPOOL(RectPackSection) RectPackSectionPool;
typedef struct RectPackSectionListNode RectPackSectionListNode;
typedef MEMPOOL(RectPackSectionListNode) RectPackSectionListNodePool;
typedef struct RectPackSectionSource RectPackSectionSource;

struct RectPackSection {
	RectPackSection *parent;
	RectPackSection *sibling;
	RectPackSection *children[2];
	Rect rect;

	struct {
		RectPackSectionListNode *node;
		uint slot;
	} unused_list_ref;
};

// RectPack stores pointers to unused sections (available for allocation) in a
// few unrolled linked lists bucketed by log2(area) to speed up insertions.
// The sections and list node mempools are backed by the same arena.

#define RECTPACK_SECTIONS_PER_NODE 16

struct RectPackSectionListNode {
	LIST_INTERFACE(RectPackSectionListNode);

	double width, height;
	uint num_occupied;
	uint num_live;
	uint bucket;

	// struct of arrays is faster here
	double widths[RECTPACK_SECTIONS_PER_NODE];
	double heights[RECTPACK_SECTIONS_PER_NODE];
	RectPackSection *sections[RECTPACK_SECTIONS_PER_NODE];
};

enum {
	RECTPACK_BUCKET_MIN = 4,
	RECTPACK_BUCKET_MAX = 21,
	RECTPACK_NUM_BUCKETS = RECTPACK_BUCKET_MAX - RECTPACK_BUCKET_MIN + 1,
};

struct RectPack {
	RectPackSection root;
	RectPackSectionListNode root_node;
	RectPackSectionListNode *buckets[RECTPACK_NUM_BUCKETS];
};

struct RectPackSectionSource {
	RectPackSectionPool *pool;
	RectPackSectionListNodePool *node_pool;
	MemArena *arena;
};

void rectpack_init(RectPack *rp, double width, double height)
	attr_nonnull_all;

RectPackSection *rectpack_add(
	RectPack *rp,
	RectPackSectionSource secsrc,
	double width,
	double height,
	bool allow_rotation
) attr_nonnull(1);

Rect rectpack_section_rect(RectPackSection *s)
	attr_nonnull(1);

void rectpack_reclaim(RectPack *rp, RectPackSectionSource secsrc, RectPackSection *s)
	attr_nonnull(1, 3);

bool rectpack_is_empty(RectPack *rp)
	attr_nonnull(1);
