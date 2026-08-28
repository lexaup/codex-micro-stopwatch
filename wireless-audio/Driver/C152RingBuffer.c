#include "C152RingBuffer.h"

#include <string.h>

static uint32_t C152FloatBits(float value) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static float C152BitsFloat(uint32_t bits) {
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

void C152RingBufferInit(C152RingBuffer *ring, _Atomic uint32_t *storage, size_t capacity) {
    ring->storage = storage;
    ring->capacity = capacity;
    atomic_init(&ring->readPosition, 0);
    atomic_init(&ring->writePosition, 0);
    atomic_init(&ring->underrunFrames, 0);
    atomic_init(&ring->overrunFrames, 0);
    for (size_t index = 0; index < capacity; ++index) {
        atomic_init(&storage[index], C152FloatBits(0.0f));
    }
}

void C152RingBufferReset(C152RingBuffer *ring) {
    uint64_t writePosition = atomic_load_explicit(&ring->writePosition, memory_order_acquire);
    atomic_store_explicit(&ring->readPosition, writePosition, memory_order_release);
}

size_t C152RingBufferWrite(C152RingBuffer *ring, const float *input, size_t frames) {
    if (ring == NULL || input == NULL || ring->storage == NULL || ring->capacity == 0) {
        return 0;
    }

    if (frames > ring->capacity) {
        size_t skipped = frames - ring->capacity;
        input += skipped;
        frames = ring->capacity;
        atomic_fetch_add_explicit(&ring->overrunFrames, skipped, memory_order_relaxed);
    }

    uint64_t writePosition = atomic_load_explicit(&ring->writePosition, memory_order_relaxed);
    uint64_t readPosition = atomic_load_explicit(&ring->readPosition, memory_order_acquire);
    uint64_t used = writePosition - readPosition;
    if (used + frames > ring->capacity) {
        uint64_t discard = used + frames - ring->capacity;
        uint64_t desired = readPosition + discard;
        while (!atomic_compare_exchange_weak_explicit(&ring->readPosition,
                                                       &readPosition,
                                                       desired,
                                                       memory_order_acq_rel,
                                                       memory_order_acquire)) {
            used = writePosition - readPosition;
            discard = used + frames > ring->capacity ? used + frames - ring->capacity : 0;
            desired = readPosition + discard;
            if (discard == 0) {
                break;
            }
        }
        atomic_fetch_add_explicit(&ring->overrunFrames, discard, memory_order_relaxed);
    }

    for (size_t index = 0; index < frames; ++index) {
        size_t slot = (size_t)((writePosition + index) % ring->capacity);
        atomic_store_explicit(&ring->storage[slot], C152FloatBits(input[index]), memory_order_release);
    }
    atomic_store_explicit(&ring->writePosition, writePosition + frames, memory_order_release);
    return frames;
}

size_t C152RingBufferRead(C152RingBuffer *ring, float *output, size_t frames) {
    if (ring == NULL || output == NULL || ring->storage == NULL || frames == 0) {
        return 0;
    }

    uint64_t readPosition = atomic_load_explicit(&ring->readPosition, memory_order_acquire);
    uint64_t writePosition = atomic_load_explicit(&ring->writePosition, memory_order_acquire);
    size_t available = (size_t)(writePosition - readPosition);
    size_t count = available < frames ? available : frames;

    for (size_t index = 0; index < count; ++index) {
        size_t slot = (size_t)((readPosition + index) % ring->capacity);
        output[index] = C152BitsFloat(atomic_load_explicit(&ring->storage[slot], memory_order_acquire));
    }
    for (size_t index = count; index < frames; ++index) {
        output[index] = 0.0f;
    }

    uint64_t desired = readPosition + count;
    atomic_compare_exchange_strong_explicit(&ring->readPosition,
                                             &readPosition,
                                             desired,
                                             memory_order_release,
                                             memory_order_relaxed);
    if (count < frames) {
        atomic_fetch_add_explicit(&ring->underrunFrames, frames - count, memory_order_relaxed);
    }
    return count;
}

uint64_t C152RingBufferUnderrunFrames(const C152RingBuffer *ring) {
    return atomic_load_explicit(&ring->underrunFrames, memory_order_relaxed);
}

uint64_t C152RingBufferOverrunFrames(const C152RingBuffer *ring) {
    return atomic_load_explicit(&ring->overrunFrames, memory_order_relaxed);
}
