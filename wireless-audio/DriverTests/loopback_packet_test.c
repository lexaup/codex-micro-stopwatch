#include "../Driver/C152LoopbackReceiver.h"

#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    uint8_t key[C152_LOOPBACK_KEY_BYTES];
    for (size_t index = 0; index < sizeof(key); ++index) key[index] = (uint8_t)index;
    _Atomic uint32_t storage[2048];
    C152RingBuffer ring;
    C152RingBufferInit(&ring, storage, 2048);
    C152LoopbackReceiver receiver;
    C152LoopbackReceiverInit(&receiver, &ring, key, 0);

    uint8_t packet[1200];
    size_t resetLength = C152LoopbackSeal(packet, sizeof(packet), C152LoopbackPacketReset,
                                          0x0102030405060708ULL, 0, NULL, 0, key);
    assert(resetLength == C152_LOOPBACK_HEADER_BYTES + C152_LOOPBACK_TAG_BYTES);
    assert(C152LoopbackReceiverProcess(&receiver, packet, resetLength));

    int16_t samples[] = {-32768, -16384, 0, 16384, 32767};
    size_t audioLength = C152LoopbackSeal(packet, sizeof(packet), C152LoopbackPacketAudio,
                                          0x0102030405060708ULL, 1, samples, 5, key);
    assert(audioLength == C152_LOOPBACK_HEADER_BYTES + 10 + C152_LOOPBACK_TAG_BYTES);
    assert(C152LoopbackReceiverProcess(&receiver, packet, audioLength));
    float output[5];
    assert(C152RingBufferRead(&ring, output, 5) == 5);
    assert(output[0] == -1.0f);
    assert(output[2] == 0.0f);
    assert(output[3] == 0.5f);
    assert(output[4] > 0.999f);

    assert(!C152LoopbackReceiverProcess(&receiver, packet, audioLength));
    assert(atomic_load(&receiver.discontinuities) == 1);

    packet[C152_LOOPBACK_HEADER_BYTES] ^= 0x01;
    assert(!C152LoopbackReceiverProcess(&receiver, packet, audioLength));
    assert(atomic_load(&receiver.authenticationFailures) == 1);
    packet[C152_LOOPBACK_HEADER_BYTES] ^= 0x01;

    assert(atomic_load(&receiver.authenticatedPackets) == 2);
    puts("C152 authenticated loopback packet tests passed");
    return 0;
}
