#ifndef C152_LOOPBACK_RECEIVER_H
#define C152_LOOPBACK_RECEIVER_H

#include "C152RingBuffer.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define C152_LOOPBACK_KEY_BYTES 32
#define C152_LOOPBACK_TAG_BYTES 32
#define C152_LOOPBACK_HEADER_BYTES 24
#define C152_LOOPBACK_MAX_FRAMES 480
#define C152_LOOPBACK_DEFAULT_PORT 49152

typedef enum {
    C152LoopbackPacketReset = 1,
    C152LoopbackPacketAudio = 2,
} C152LoopbackPacketType;

typedef struct {
    C152RingBuffer *ring;
    uint8_t key[C152_LOOPBACK_KEY_BYTES];
    uint16_t port;
    int socketFD;
    pthread_t worker;
    _Atomic bool running;
    uint64_t activeSession;
    uint32_t nextSequence;
    bool hasSession;
    _Atomic uint64_t authenticatedPackets;
    _Atomic uint64_t authenticationFailures;
    _Atomic uint64_t discontinuities;
} C152LoopbackReceiver;

void C152LoopbackReceiverInit(C152LoopbackReceiver *receiver,
                              C152RingBuffer *ring,
                              const uint8_t key[C152_LOOPBACK_KEY_BYTES],
                              uint16_t port);
bool C152LoopbackReceiverStart(C152LoopbackReceiver *receiver);
void C152LoopbackReceiverStop(C152LoopbackReceiver *receiver);
bool C152LoopbackReceiverProcess(C152LoopbackReceiver *receiver,
                                 const uint8_t *datagram,
                                 size_t length);
size_t C152LoopbackSeal(uint8_t *output,
                        size_t capacity,
                        C152LoopbackPacketType type,
                        uint64_t session,
                        uint32_t sequence,
                        const int16_t *samples,
                        uint16_t frames,
                        const uint8_t key[C152_LOOPBACK_KEY_BYTES]);

#endif
