/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include <dlfcn.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "tg.h"

/* DJI's row message contains 384 uint32 values. Protobuf varints need up to
 * five bytes each, exceeding the stock 1024-byte shared push-buffer slot.
 * Keep its encoder/descriptor and queue; allocate only oversized row messages. */
enum { ROW_WORDS = 384, STOCK_PUSH_BYTES = 1024, MAX_ROW_BYTES = ROW_WORDS * 5 + 16 };
typedef struct { uint32_t count, words[ROW_WORDS]; } row_packet;
typedef struct {
    bool (*callback)(void *, const unsigned char *, size_t);
    void *state;
    size_t max_size, bytes_written;
    const char *errmsg;
} row_stream;
typedef struct { int id, size; void *data; } push_message;

static const tg_host *row_host;
static int row_enabled;
static unsigned oversized_rows;
static pthread_once_t row_once = PTHREAD_ONCE_INIT;
static int (*stock_push)(const void *);
static bool (*encoded_size)(size_t *, const void *, const void *);
static row_stream (*buffer_stream)(unsigned char *, size_t);
static bool (*encode)(row_stream *, const void *, const void *);
static void *(*message_alloc)(size_t);
static void (*message_free)(void *);
static int (*message_post)(const push_message *);
static const void *row_fields;

static void resolve_rows(void) {
    stock_push = (int (*)(const void *))dlsym(RTLD_NEXT, "DeviceExternalFlycontrolDisplayPortRows_Push");
    encoded_size = (bool (*)(size_t *, const void *, const void *))dlsym(RTLD_NEXT, "pb_get_encoded_size");
    buffer_stream = (row_stream (*)(unsigned char *, size_t))dlsym(RTLD_NEXT, "pb_ostream_from_buffer");
    encode = (bool (*)(row_stream *, const void *, const void *))dlsym(RTLD_NEXT, "pb_encode");
    message_alloc = (void *(*)(size_t))dlsym(RTLD_NEXT, "DjiGuiMwOSALMemMalloc");
    message_free = (void (*)(void *))dlsym(RTLD_NEXT, "DjiGuiMwOSALMemFree");
    message_post = (int (*)(const push_message *))dlsym(RTLD_NEXT, "DjiGuiMW_PostPushMsg");
    row_fields = dlsym(RTLD_NEXT, "DEVICE_DeviceExternalFlycontrolDisplayPortRows_fields");
}

void kiss_rows_init(const tg_host *host) { row_host = host; }
void kiss_rows_sync(int on) { __atomic_store_n(&row_enabled, !!on, __ATOMIC_RELEASE); }

__attribute__((visibility("default")))
int DeviceExternalFlycontrolDisplayPortRows_Push(const void *source) {
    pthread_once(&row_once, resolve_rows);
    if (!__atomic_load_n(&row_enabled, __ATOMIC_ACQUIRE) || !source ||
        !encoded_size || !buffer_stream || !encode || !message_alloc ||
        !message_free || !message_post || !row_fields)
        return stock_push ? stock_push(source) : -1;

    row_packet packet;
    memcpy(&packet, source, sizeof packet);
    if (packet.count > ROW_WORDS) return -1;
    size_t size = 0;
    if (!encoded_size(&size, row_fields, &packet) || size > MAX_ROW_BYTES) return -1;
    if (size <= STOCK_PUSH_BYTES) return stock_push ? stock_push(&packet) : -1;

    void *data = message_alloc(size);
    if (!data) return -1;
    row_stream stream = buffer_stream(data, size);
    if (!encode(&stream, row_fields, &packet) || stream.bytes_written != size) {
        message_free(data);
        return -1;
    }
    push_message message = {238, (int)size, data};
    int result = message_post(&message);
    /* The queue owns accepted payloads and frees them with DJI's allocator.
     * On a rejected enqueue it has retained neither the message nor payload. */
    if (result) message_free(data);
    else if (__atomic_fetch_add(&oversized_rows, 1, __ATOMIC_RELAXED) == 0 && row_host)
        TG_LOG(row_host, TG_INFO, "extended OSD row message: %zu bytes (stock limit %d)", size, STOCK_PUSH_BYTES);
    return result;
}
