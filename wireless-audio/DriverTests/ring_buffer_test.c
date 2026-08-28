#include "../Driver/C152RingBuffer.h"

#include <assert.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <stdio.h>

static void test_basic_and_underrun(void) {
    C152RingBuffer ring;
    _Atomic uint32_t storage[960];
    C152RingBufferInit(&ring, storage, 960);
    float input[480];
    for (int index = 0; index < 480; ++index) input[index] = (float)index;
    assert(C152RingBufferWrite(&ring, input, 480) == 480);
    float output[600];
    assert(C152RingBufferRead(&ring, output, 600) == 480);
    assert(output[0] == 0.0f);
    assert(output[479] == 479.0f);
    assert(output[599] == 0.0f);
    assert(C152RingBufferUnderrunFrames(&ring) == 120);
}

static void test_wrap_and_latest_wins(void) {
    C152RingBuffer ring;
    _Atomic uint32_t storage[8];
    C152RingBufferInit(&ring, storage, 8);
    float first[] = {0, 1, 2, 3, 4, 5};
    float second[] = {6, 7, 8, 9, 10, 11};
    float output[8] = {0};
    assert(C152RingBufferWrite(&ring, first, 6) == 6);
    assert(C152RingBufferWrite(&ring, second, 6) == 6);
    assert(C152RingBufferRead(&ring, output, 8) == 8);
    for (int index = 0; index < 8; ++index) assert(output[index] == (float)(index + 4));
    assert(C152RingBufferOverrunFrames(&ring) == 4);
}

typedef struct {
    C152RingBuffer *ring;
    _Atomic bool *done;
} StressContext;

static void *writer(void *raw) {
    StressContext *context = raw;
    float block[48];
    for (int iteration = 0; iteration < 20000; ++iteration) {
        for (int index = 0; index < 48; ++index) block[index] = (float)(iteration * 48 + index);
        C152RingBufferWrite(context->ring, block, 48);
    }
    atomic_store(context->done, true);
    return NULL;
}

static void *reader(void *raw) {
    StressContext *context = raw;
    float block[64];
    do {
        C152RingBufferRead(context->ring, block, 64);
    } while (!atomic_load(context->done));
    return NULL;
}

static void test_concurrent_stress(void) {
    C152RingBuffer ring;
    _Atomic uint32_t storage[4096];
    C152RingBufferInit(&ring, storage, 4096);
    _Atomic bool done = false;
    StressContext context = {&ring, &done};
    pthread_t writerThread;
    pthread_t readerThread;
    assert(pthread_create(&writerThread, NULL, writer, &context) == 0);
    assert(pthread_create(&readerThread, NULL, reader, &context) == 0);
    assert(pthread_join(writerThread, NULL) == 0);
    assert(pthread_join(readerThread, NULL) == 0);
}

int main(void) {
    test_basic_and_underrun();
    test_wrap_and_latest_wins();
    test_concurrent_stress();
    puts("C152 ring buffer tests passed");
    return 0;
}
