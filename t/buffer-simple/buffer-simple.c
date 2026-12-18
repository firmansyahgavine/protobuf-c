/*
 * Copyright (c) 2026, The protobuf-c authors.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are
 * met:
 *
 *     * Redistributions of source code must retain the above copyright
 * notice, this list of conditions and the following disclaimer.
 *
 *     * Redistributions in binary form must reproduce the above
 * copyright notice, this list of conditions and the following disclaimer
 * in the documentation and/or other materials provided with the
 * distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * PROTOBUF_C_BUFFER_SIMPLE_CLEAR() with a custom allocator: the memory that
 * ProtobufCBufferSimple allocated with `allocator->alloc(allocator_data, n)`
 * must be released with `allocator->free(allocator_data, p)`, as everywhere
 * else in the library. (It used to pass the ProtobufCAllocator itself.)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <protobuf-c/protobuf-c.h>

/* The allocator's own state: not the ProtobufCAllocator. */
static struct {
	unsigned n_alloc;
	unsigned n_free;
	unsigned n_free_wrong_data;	/* frees that were not given this state */
} counts;

static void *
counting_alloc(void *allocator_data, size_t size)
{
	if (allocator_data != &counts)
		return NULL;
	counts.n_alloc++;
	return malloc(size);
}

static void
counting_free(void *allocator_data, void *pointer)
{
	/*
	 * Only compare what was passed, as a wrong pointer must be reported
	 * by the test, and not crash it. (The memory is then leaked.)
	 */
	if (allocator_data != &counts) {
		counts.n_free_wrong_data++;
		return;
	}
	counts.n_free++;
	free(pointer);
}

static ProtobufCAllocator counting_allocator = {
	counting_alloc,
	counting_free,
	&counts
};

#define CHECK(cond)							\
	do {								\
		if (!(cond)) {						\
			fprintf(stderr, "%s:%d: check failed: %s\n",	\
				__FILE__, __LINE__, #cond);		\
			return 1;					\
		}							\
	} while (0)

int main(void)
{
	uint8_t pad[8];
	uint8_t bytes[100];
	ProtobufCBufferSimple bs = PROTOBUF_C_BUFFER_SIMPLE_INIT(pad);
	ProtobufCBuffer *buffer = (ProtobufCBuffer *) &bs;

	memset(bytes, 'x', sizeof(bytes));

	/* Nothing outgrew the pad: nothing was allocated, so nothing is freed. */
	bs.allocator = &counting_allocator;
	buffer->append(buffer, 4, bytes);
	CHECK(!bs.must_free_data);
	PROTOBUF_C_BUFFER_SIMPLE_CLEAR(&bs);
	CHECK(counts.n_alloc == 0 && counts.n_free == 0);
	CHECK(counts.n_free_wrong_data == 0);

	/* The data outgrew the pad, so it is in memory from the allocator. */
	buffer->append(buffer, sizeof(bytes), bytes);
	CHECK(bs.must_free_data);
	CHECK(bs.len == 4 + sizeof(bytes));
	CHECK(bs.data != pad && memcmp(bs.data + 4, bytes, sizeof(bytes)) == 0);
	CHECK(counts.n_alloc >= 1);
	PROTOBUF_C_BUFFER_SIMPLE_CLEAR(&bs);
	/* ... and is freed by the same allocator, given its own `allocator_data`. */
	CHECK(counts.n_free_wrong_data == 0);
	CHECK(counts.n_free == counts.n_alloc);

	/* The default allocator (NULL) is as it was. */
	{
		ProtobufCBufferSimple bs2 = PROTOBUF_C_BUFFER_SIMPLE_INIT(pad);
		ProtobufCBuffer *buffer2 = (ProtobufCBuffer *) &bs2;
		unsigned n_alloc = counts.n_alloc;

		buffer2->append(buffer2, sizeof(bytes), bytes);
		CHECK(bs2.must_free_data && bs2.allocator == NULL);
		PROTOBUF_C_BUFFER_SIMPLE_CLEAR(&bs2);
		CHECK(counts.n_alloc == n_alloc);
	}
	return 0;
}
