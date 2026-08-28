#include "C152LoopbackReceiver.h"

#include <CommonCrypto/CommonHMAC.h>
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static const uint8_t kMagic[4] = {'C', '1', 'L', 'B'};

static void writeBE16(uint8_t *output, uint16_t value) {
    output[0] = (uint8_t)(value >> 8);
    output[1] = (uint8_t)value;
}

static void writeBE32(uint8_t *output, uint32_t value) {
    for (int shift = 24, index = 0; shift >= 0; shift -= 8, ++index) output[index] = (uint8_t)(value >> shift);
}

static void writeBE64(uint8_t *output, uint64_t value) {
    for (int shift = 56, index = 0; shift >= 0; shift -= 8, ++index) output[index] = (uint8_t)(value >> shift);
}

static uint16_t readBE16(const uint8_t *input) {
    return (uint16_t)(((uint16_t)input[0] << 8) | input[1]);
}

static uint32_t readBE32(const uint8_t *input) {
    uint32_t value = 0;
    for (int index = 0; index < 4; ++index) value = (value << 8) | input[index];
    return value;
}

static uint64_t readBE64(const uint8_t *input) {
    uint64_t value = 0;
    for (int index = 0; index < 8; ++index) value = (value << 8) | input[index];
    return value;
}

static void authenticate(const uint8_t *bytes, size_t length,
                         const uint8_t key[C152_LOOPBACK_KEY_BYTES],
                         uint8_t tag[C152_LOOPBACK_TAG_BYTES]) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    CCHmac(kCCHmacAlgSHA256, key, C152_LOOPBACK_KEY_BYTES, bytes, length, tag);
#pragma clang diagnostic pop
}

static bool tagsEqual(const uint8_t *left, const uint8_t *right) {
    uint8_t difference = 0;
    for (size_t index = 0; index < C152_LOOPBACK_TAG_BYTES; ++index) difference |= left[index] ^ right[index];
    return difference == 0;
}

size_t C152LoopbackSeal(uint8_t *output,
                        size_t capacity,
                        C152LoopbackPacketType type,
                        uint64_t session,
                        uint32_t sequence,
                        const int16_t *samples,
                        uint16_t frames,
                        const uint8_t key[C152_LOOPBACK_KEY_BYTES]) {
    if (output == NULL || key == NULL || frames > C152_LOOPBACK_MAX_FRAMES ||
        (type != C152LoopbackPacketReset && type != C152LoopbackPacketAudio) ||
        (type == C152LoopbackPacketAudio && samples == NULL) ||
        (type == C152LoopbackPacketReset && frames != 0)) return 0;
    size_t payloadBytes = (size_t)frames * sizeof(int16_t);
    size_t total = C152_LOOPBACK_HEADER_BYTES + payloadBytes + C152_LOOPBACK_TAG_BYTES;
    if (capacity < total) return 0;

    memcpy(output, kMagic, sizeof(kMagic));
    output[4] = 1;
    output[5] = (uint8_t)type;
    output[6] = 0;
    output[7] = 0;
    writeBE64(output + 8, session);
    writeBE32(output + 16, sequence);
    writeBE16(output + 20, frames);
    output[22] = 0;
    output[23] = 0;
    if (payloadBytes > 0) memcpy(output + C152_LOOPBACK_HEADER_BYTES, samples, payloadBytes);
    authenticate(output, C152_LOOPBACK_HEADER_BYTES + payloadBytes, key,
                 output + C152_LOOPBACK_HEADER_BYTES + payloadBytes);
    return total;
}

void C152LoopbackReceiverInit(C152LoopbackReceiver *receiver,
                              C152RingBuffer *ring,
                              const uint8_t key[C152_LOOPBACK_KEY_BYTES],
                              uint16_t port) {
    memset(receiver, 0, sizeof(*receiver));
    receiver->ring = ring;
    memcpy(receiver->key, key, C152_LOOPBACK_KEY_BYTES);
    receiver->port = port == 0 ? C152_LOOPBACK_DEFAULT_PORT : port;
    receiver->socketFD = -1;
    atomic_init(&receiver->running, false);
    atomic_init(&receiver->authenticatedPackets, 0);
    atomic_init(&receiver->authenticationFailures, 0);
    atomic_init(&receiver->discontinuities, 0);
}

bool C152LoopbackReceiverProcess(C152LoopbackReceiver *receiver,
                                 const uint8_t *datagram,
                                 size_t length) {
    if (receiver == NULL || datagram == NULL || length < C152_LOOPBACK_HEADER_BYTES + C152_LOOPBACK_TAG_BYTES) return false;
    if (memcmp(datagram, kMagic, sizeof(kMagic)) != 0 || datagram[4] != 1 ||
        (datagram[5] != C152LoopbackPacketReset && datagram[5] != C152LoopbackPacketAudio) ||
        datagram[6] != 0 || datagram[7] != 0 || datagram[22] != 0 || datagram[23] != 0) return false;

    uint16_t frames = readBE16(datagram + 20);
    if (frames > C152_LOOPBACK_MAX_FRAMES) return false;
    size_t expected = C152_LOOPBACK_HEADER_BYTES + (size_t)frames * sizeof(int16_t) + C152_LOOPBACK_TAG_BYTES;
    if (length != expected) return false;

    uint8_t expectedTag[C152_LOOPBACK_TAG_BYTES];
    authenticate(datagram, length - C152_LOOPBACK_TAG_BYTES, receiver->key, expectedTag);
    if (!tagsEqual(expectedTag, datagram + length - C152_LOOPBACK_TAG_BYTES)) {
        atomic_fetch_add_explicit(&receiver->authenticationFailures, 1, memory_order_relaxed);
        return false;
    }

    uint64_t session = readBE64(datagram + 8);
    uint32_t sequence = readBE32(datagram + 16);
    C152LoopbackPacketType type = (C152LoopbackPacketType)datagram[5];
    if (type == C152LoopbackPacketReset) {
        if (frames != 0 || sequence != 0) return false;
        receiver->activeSession = session;
        receiver->nextSequence = 1;
        receiver->hasSession = true;
        C152RingBufferReset(receiver->ring);
    } else {
        if (!receiver->hasSession || session != receiver->activeSession || sequence != receiver->nextSequence) {
            atomic_fetch_add_explicit(&receiver->discontinuities, 1, memory_order_relaxed);
            return false;
        }
        float converted[C152_LOOPBACK_MAX_FRAMES];
        const int16_t *samples = (const int16_t *)(datagram + C152_LOOPBACK_HEADER_BYTES);
        for (uint16_t index = 0; index < frames; ++index) converted[index] = (float)samples[index] / 32768.0f;
        C152RingBufferWrite(receiver->ring, converted, frames);
        receiver->nextSequence += 1;
    }
    atomic_fetch_add_explicit(&receiver->authenticatedPackets, 1, memory_order_relaxed);
    return true;
}

static void *receiverWorker(void *rawReceiver) {
    C152LoopbackReceiver *receiver = rawReceiver;
    uint8_t datagram[C152_LOOPBACK_HEADER_BYTES + C152_LOOPBACK_MAX_FRAMES * 2 + C152_LOOPBACK_TAG_BYTES];
    while (atomic_load_explicit(&receiver->running, memory_order_acquire)) {
        ssize_t received = recv(receiver->socketFD, datagram, sizeof(datagram), 0);
        if (received > 0) C152LoopbackReceiverProcess(receiver, datagram, (size_t)received);
        else if (received < 0 && errno != EINTR && atomic_load(&receiver->running)) break;
    }
    return NULL;
}

bool C152LoopbackReceiverStart(C152LoopbackReceiver *receiver) {
    if (receiver == NULL || receiver->ring == NULL || atomic_exchange(&receiver->running, true)) return false;
    receiver->socketFD = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (receiver->socketFD < 0) goto fail;
    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(receiver->port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(receiver->socketFD, (const struct sockaddr *)&address, sizeof(address)) != 0) goto fail;
    if (pthread_create(&receiver->worker, NULL, receiverWorker, receiver) != 0) goto fail;
    return true;
fail:
    atomic_store(&receiver->running, false);
    if (receiver->socketFD >= 0) close(receiver->socketFD);
    receiver->socketFD = -1;
    return false;
}

void C152LoopbackReceiverStop(C152LoopbackReceiver *receiver) {
    if (receiver == NULL || !atomic_exchange(&receiver->running, false)) return;
    shutdown(receiver->socketFD, SHUT_RDWR);
    close(receiver->socketFD);
    receiver->socketFD = -1;
    pthread_join(receiver->worker, NULL);
}
