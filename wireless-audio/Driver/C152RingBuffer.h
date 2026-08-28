#ifndef C152_RING_BUFFER_H
#define C152_RING_BUFFER_H

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    _Atomic uint32_t *storage;
    size_t capacity;
    _Atomic uint64_t readPosition;
    _Atomic uint64_t writePosition;
    _Atomic uint64_t underrunFrames;
    _Atomic uint64_t overrunFrames;
} C152RingBuffer;

void C152RingBufferInit(C152RingBuffer *ring, _Atomic uint32_t *storage, size_t capacity);
size_t C152RingBufferWrite(C152RingBuffer *ring, const float *input, size_t frames);
size_t C152RingBufferRead(C152RingBuffer *ring, float *output, size_t frames);
void C152RingBufferReset(C152RingBuffer *ring);
uint64_t C152RingBufferUnderrunFrames(const C152RingBuffer *ring);
uint64_t C152RingBufferOverrunFrames(const C152RingBuffer *ring);

#endif
