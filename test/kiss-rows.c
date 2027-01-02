/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "tg.h"
static void *test_dlsym(void *, const char *);
#define dlsym test_dlsym
#include "../src/kiss_rows.c"
#undef dlsym

static int stock_calls, allocations, frees, posts, fail_alloc, fail_encode, fail_post;
static row_packet received;
static unsigned char fields;
static size_t varint(unsigned char *out, uint32_t n) {
    size_t size = 0;
    do { unsigned char byte = n & 127; n >>= 7; if (n) byte |= 128; if (out) out[size] = byte; size++; } while (n);
    return size;
}
static bool get_size(size_t *size, const void *descriptor, const void *source) {
    assert(descriptor == &fields);
    const row_packet *p = source;
    size_t payload = 0;
    for (unsigned i = 0; i < p->count; i++) payload += varint(NULL, p->words[i]);
    *size = 1 + varint(NULL, (uint32_t)payload) + payload;
    return true;
}
static row_stream make_stream(unsigned char *data, size_t size) {
    return (row_stream){.state = data, .max_size = size};
}
static bool encode_rows(row_stream *stream, const void *descriptor, const void *source) {
    const row_packet *p = source;
    size_t size;
    get_size(&size, descriptor, source);
    if (fail_encode || size > stream->max_size) return false;
    unsigned char *out = stream->state;
    size_t payload = 0;
    for (unsigned i = 0; i < p->count; i++) payload += varint(NULL, p->words[i]);
    *out++ = 10;
    out += varint(out, (uint32_t)payload);
    for (unsigned i = 0; i < p->count; i++) out += varint(out, p->words[i]);
    stream->bytes_written = size;
    return true;
}
static void *allocate(size_t size) { allocations++; return fail_alloc ? NULL : malloc(size); }
static void release(void *p) { frees++; free(p); }
static uint32_t read_varint(const unsigned char **cursor, const unsigned char *end) {
    uint32_t value = 0;
    for (unsigned shift = 0; shift < 35; shift += 7) {
        assert(*cursor < end);
        unsigned char byte = *(*cursor)++;
        value |= (uint32_t)(byte & 127) << shift;
        if (!(byte & 128)) return value;
    }
    abort();
}
static int post(const push_message *message) {
    posts++;
    if (fail_post) return 7;
    assert(message->id == 238 && message->size > 1024);
    const unsigned char *cursor = message->data, *end = cursor + message->size;
    assert(*cursor++ == 10);
    uint32_t length = read_varint(&cursor, end);
    assert(length == (uint32_t)(end - cursor));
    received.count = 0;
    while (cursor < end) {
        assert(received.count < ROW_WORDS);
        received.words[received.count++] = read_varint(&cursor, end);
    }
    release(message->data);
    return 0;
}
static int stock(const void *source) {
    stock_calls++;
    (void)source;
    return 23;
}
static void *test_dlsym(void *handle, const char *name) {
    (void)handle;
    if (!strcmp(name, "DeviceExternalFlycontrolDisplayPortRows_Push")) return stock;
    if (!strcmp(name, "pb_get_encoded_size")) return get_size;
    if (!strcmp(name, "pb_ostream_from_buffer")) return make_stream;
    if (!strcmp(name, "pb_encode")) return encode_rows;
    if (!strcmp(name, "DjiGuiMwOSALMemMalloc")) return allocate;
    if (!strcmp(name, "DjiGuiMwOSALMemFree")) return release;
    if (!strcmp(name, "DjiGuiMW_PostPushMsg")) return post;
    if (!strcmp(name, "DEVICE_DeviceExternalFlycontrolDisplayPortRows_fields")) return &fields;
    abort();
}
static void cell(row_packet *p, unsigned index, unsigned code) {
    unsigned bit = index * 10, wi = bit / 32, shift = bit % 32;
    uint64_t words = p->words[wi];
    if (wi + 1 < ROW_WORDS) words |= (uint64_t)p->words[wi + 1] << 32;
    words = (words & ~((uint64_t)1023 << shift)) | (uint64_t)code << shift;
    p->words[wi] = (uint32_t)words;
    if (wi + 1 < ROW_WORDS) p->words[wi + 1] = (uint32_t)(words >> 32);
}
static void font_test(row_packet *p, unsigned page) {
    memset(p, 0, sizeof *p);
    p->count = ROW_WORDS;
    const char *hex = "0123456789ABCDEF", *title = "FONT";
    for (unsigned i = 0; i < 4; i++) cell(p, 65 + i, title[i]);
    for (unsigned i = 0; i < 16; i++) cell(p, 70 + i * 2, hex[i]);
    for (unsigned row = 0; row < 16; row++) {
        unsigned start = (row + 2) * 53 + 12;
        cell(p, start, hex[row]); cell(p, start + 1, '0'); cell(p, start + 2, ':');
        for (unsigned col = 0; col < 16; col++)
            cell(p, start + 5 + col * 2, (row * 16 + col) | page << 8);
    }
}
int main(void) {
    row_packet p = {.count = ROW_WORDS};
    assert(DeviceExternalFlycontrolDisplayPortRows_Push(&p) == 23);
    kiss_rows_sync(1);
    assert(DeviceExternalFlycontrolDisplayPortRows_Push(&p) == 23);
    assert(stock_calls == 2 && !posts && !allocations);
    size_t first_size, second_size;
    font_test(&p, 0); get_size(&first_size, &fields, &p);
    assert(first_size <= 1024);
    assert(DeviceExternalFlycontrolDisplayPortRows_Push(&p) == 23);
    font_test(&p, 1); get_size(&second_size, &fields, &p);
    assert(second_size > 1024);
    assert(DeviceExternalFlycontrolDisplayPortRows_Push(&p) == 0);
    assert(!memcmp(&received, &p, sizeof p));
    printf("FONT TEST: page 0 %zu bytes, page 1 %zu bytes\n", first_size, second_size);
    /* Whole-page, page-bit-only changes and blanks must all survive the queue. */
    for (unsigned page = 0; page < 4; page++) {
        memset(p.words, 0, sizeof p.words);
        for (unsigned i = 0; i < 1228; i++) cell(&p, i, (i & 255) | page << 8);
        assert(DeviceExternalFlycontrolDisplayPortRows_Push(&p) == 0);
        assert(!memcmp(&received, &p, sizeof p));
    }
    memset(p.words, 255, sizeof p.words);
    assert(DeviceExternalFlycontrolDisplayPortRows_Push(&p) == 0);
    assert(!memcmp(&received, &p, sizeof p));
    int old_posts = posts, old_frees = frees;
    fail_alloc = 1;
    assert(DeviceExternalFlycontrolDisplayPortRows_Push(&p) == -1 && posts == old_posts && frees == old_frees);
    fail_alloc = 0; fail_encode = 1;
    assert(DeviceExternalFlycontrolDisplayPortRows_Push(&p) == -1 && posts == old_posts && frees == ++old_frees);
    fail_encode = 0; fail_post = 1;
    assert(DeviceExternalFlycontrolDisplayPortRows_Push(&p) == 7 && posts == old_posts + 1 && frees == ++old_frees);
    fail_post = 0;
    p.count = ROW_WORDS + 1;
    assert(DeviceExternalFlycontrolDisplayPortRows_Push(&p) == -1);
    p.count = ROW_WORDS;
    kiss_rows_sync(0);
    assert(DeviceExternalFlycontrolDisplayPortRows_Push(&p) == 23 && stock_calls == 4);
    puts("KISS row queue: full pages, page-only changes, ownership and failures passed");
}
