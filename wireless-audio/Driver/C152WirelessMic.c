/*
 * Minimal input-only AudioServerPlugIn for the C152 wireless microphone.
 * The object/property surface follows Apple's MIT-licensed NullAudio sample.
 */

#include "C152LoopbackReceiver.h"
#include "C152RingBuffer.h"

#include <CoreAudio/AudioServerPlugIn.h>
#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define C152_BUNDLE_ID "io.github.codex-micro-stopwatch.C152WirelessMic"
#define C152_DEVICE_UID "io.github.codex-micro-stopwatch.C152WirelessMic.device"
#define C152_MODEL_UID "io.github.codex-micro-stopwatch.C152WirelessMic.model"
#define C152_KEY_PATH "/Library/Application Support/C152WirelessMic/loopback.key"
#define C152_SAMPLE_RATE 48000.0
#define C152_ZERO_PERIOD 16384
#define C152_RING_CAPACITY (480 * 16)

enum {
    kC152ObjectPlugIn = kAudioObjectPlugInObject,
    kC152ObjectDevice = 2,
    kC152ObjectInputStream = 3,
};

static pthread_mutex_t gStateMutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t gIOMutex = PTHREAD_MUTEX_INITIALIZER;
static UInt32 gReferenceCount = 0;
static AudioServerPlugInHostRef gHost = NULL;
static UInt64 gRunningClients = 0;
static bool gInputActive = true;
static UInt64 gTimestampCount = 0;
static UInt64 gAnchorHostTime = 0;
static Float64 gHostTicksPerFrame = 0.0;
static _Atomic uint32_t gRingStorage[C152_RING_CAPACITY];
static C152RingBuffer gRing;
static C152LoopbackReceiver gReceiver;
static bool gReceiverStarted = false;

static HRESULT QueryInterface(void *, REFIID, LPVOID *);
static ULONG AddRef(void *);
static ULONG Release(void *);
static OSStatus Initialize(AudioServerPlugInDriverRef, AudioServerPlugInHostRef);
static OSStatus CreateDevice(AudioServerPlugInDriverRef, CFDictionaryRef, const AudioServerPlugInClientInfo *, AudioObjectID *);
static OSStatus DestroyDevice(AudioServerPlugInDriverRef, AudioObjectID);
static OSStatus AddDeviceClient(AudioServerPlugInDriverRef, AudioObjectID, const AudioServerPlugInClientInfo *);
static OSStatus RemoveDeviceClient(AudioServerPlugInDriverRef, AudioObjectID, const AudioServerPlugInClientInfo *);
static OSStatus PerformConfigurationChange(AudioServerPlugInDriverRef, AudioObjectID, UInt64, void *);
static OSStatus AbortConfigurationChange(AudioServerPlugInDriverRef, AudioObjectID, UInt64, void *);
static Boolean HasProperty(AudioServerPlugInDriverRef, AudioObjectID, pid_t, const AudioObjectPropertyAddress *);
static OSStatus IsPropertySettable(AudioServerPlugInDriverRef, AudioObjectID, pid_t, const AudioObjectPropertyAddress *, Boolean *);
static OSStatus GetPropertyDataSize(AudioServerPlugInDriverRef, AudioObjectID, pid_t, const AudioObjectPropertyAddress *, UInt32, const void *, UInt32 *);
static OSStatus GetPropertyData(AudioServerPlugInDriverRef, AudioObjectID, pid_t, const AudioObjectPropertyAddress *, UInt32, const void *, UInt32, UInt32 *, void *);
static OSStatus SetPropertyData(AudioServerPlugInDriverRef, AudioObjectID, pid_t, const AudioObjectPropertyAddress *, UInt32, const void *, UInt32, const void *);
static OSStatus StartIO(AudioServerPlugInDriverRef, AudioObjectID, UInt32);
static OSStatus StopIO(AudioServerPlugInDriverRef, AudioObjectID, UInt32);
static OSStatus GetZeroTimeStamp(AudioServerPlugInDriverRef, AudioObjectID, UInt32, Float64 *, UInt64 *, UInt64 *);
static OSStatus WillDoIOOperation(AudioServerPlugInDriverRef, AudioObjectID, UInt32, UInt32, Boolean *, Boolean *);
static OSStatus BeginIOOperation(AudioServerPlugInDriverRef, AudioObjectID, UInt32, UInt32, UInt32, const AudioServerPlugInIOCycleInfo *);
static OSStatus DoIOOperation(AudioServerPlugInDriverRef, AudioObjectID, AudioObjectID, UInt32, UInt32, UInt32, const AudioServerPlugInIOCycleInfo *, void *, void *);
static OSStatus EndIOOperation(AudioServerPlugInDriverRef, AudioObjectID, UInt32, UInt32, UInt32, const AudioServerPlugInIOCycleInfo *);

static AudioServerPlugInDriverInterface gInterface = {
    NULL,
    QueryInterface,
    AddRef,
    Release,
    Initialize,
    CreateDevice,
    DestroyDevice,
    AddDeviceClient,
    RemoveDeviceClient,
    PerformConfigurationChange,
    AbortConfigurationChange,
    HasProperty,
    IsPropertySettable,
    GetPropertyDataSize,
    GetPropertyData,
    SetPropertyData,
    StartIO,
    StopIO,
    GetZeroTimeStamp,
    WillDoIOOperation,
    BeginIOOperation,
    DoIOOperation,
    EndIOOperation,
};
static AudioServerPlugInDriverInterface *gInterfacePointer = &gInterface;
static AudioServerPlugInDriverRef gDriver = &gInterfacePointer;

static bool validDriver(AudioServerPlugInDriverRef driver) { return driver == gDriver; }
static bool validDevice(AudioObjectID objectID) { return objectID == kC152ObjectDevice; }
static bool validStream(AudioObjectID objectID) { return objectID == kC152ObjectInputStream; }

__attribute__((visibility("default")))
void *C152WirelessMic_Create(CFAllocatorRef allocator, CFUUIDRef requestedType) {
    (void)allocator;
    return CFEqual(requestedType, kAudioServerPlugInTypeUUID) ? gDriver : NULL;
}

static HRESULT QueryInterface(void *driver, REFIID uuid, LPVOID *output) {
    if (driver != gDriver || output == NULL) return kAudioHardwareBadObjectError;
    CFUUIDRef requested = CFUUIDCreateFromUUIDBytes(NULL, uuid);
    if (requested == NULL) return E_NOINTERFACE;
    bool supported = CFEqual(requested, IUnknownUUID) || CFEqual(requested, kAudioServerPlugInDriverInterfaceUUID);
    CFRelease(requested);
    if (!supported) return E_NOINTERFACE;
    *output = gDriver;
    AddRef(driver);
    return S_OK;
}

static ULONG AddRef(void *driver) {
    if (driver != gDriver) return 0;
    pthread_mutex_lock(&gStateMutex);
    if (gReferenceCount < UINT32_MAX) ++gReferenceCount;
    ULONG result = gReferenceCount;
    pthread_mutex_unlock(&gStateMutex);
    return result;
}

static ULONG Release(void *driver) {
    if (driver != gDriver) return 0;
    pthread_mutex_lock(&gStateMutex);
    if (gReferenceCount > 0) --gReferenceCount;
    ULONG result = gReferenceCount;
    pthread_mutex_unlock(&gStateMutex);
    return result;
}

static bool readLoopbackKey(uint8_t key[C152_LOOPBACK_KEY_BYTES]) {
    FILE *file = fopen(C152_KEY_PATH, "rb");
    if (file == NULL) return false;
    size_t count = fread(key, 1, C152_LOOPBACK_KEY_BYTES, file);
    int extra = fgetc(file);
    fclose(file);
    return count == C152_LOOPBACK_KEY_BYTES && extra == EOF;
}

static OSStatus Initialize(AudioServerPlugInDriverRef driver, AudioServerPlugInHostRef host) {
    if (!validDriver(driver)) return kAudioHardwareBadObjectError;
    gHost = host;
    mach_timebase_info_data_t timebase;
    mach_timebase_info(&timebase);
    Float64 hostFrequency = ((Float64)timebase.denom / (Float64)timebase.numer) * 1000000000.0;
    gHostTicksPerFrame = hostFrequency / C152_SAMPLE_RATE;
    C152RingBufferInit(&gRing, gRingStorage, C152_RING_CAPACITY);
    uint8_t key[C152_LOOPBACK_KEY_BYTES];
    if (readLoopbackKey(key)) {
        C152LoopbackReceiverInit(&gReceiver, &gRing, key, C152_LOOPBACK_DEFAULT_PORT);
        gReceiverStarted = C152LoopbackReceiverStart(&gReceiver);
        memset(key, 0, sizeof(key));
    }
    return noErr;
}

static OSStatus CreateDevice(AudioServerPlugInDriverRef driver, CFDictionaryRef description,
                             const AudioServerPlugInClientInfo *client, AudioObjectID *output) {
    (void)description; (void)client; (void)output;
    return validDriver(driver) ? kAudioHardwareUnsupportedOperationError : kAudioHardwareBadObjectError;
}

static OSStatus DestroyDevice(AudioServerPlugInDriverRef driver, AudioObjectID objectID) {
    (void)objectID;
    return validDriver(driver) ? kAudioHardwareUnsupportedOperationError : kAudioHardwareBadObjectError;
}

static OSStatus AddDeviceClient(AudioServerPlugInDriverRef driver, AudioObjectID objectID,
                                const AudioServerPlugInClientInfo *client) {
    (void)client;
    return validDriver(driver) && validDevice(objectID) ? noErr : kAudioHardwareBadObjectError;
}

static OSStatus RemoveDeviceClient(AudioServerPlugInDriverRef driver, AudioObjectID objectID,
                                   const AudioServerPlugInClientInfo *client) {
    (void)client;
    return validDriver(driver) && validDevice(objectID) ? noErr : kAudioHardwareBadObjectError;
}

static OSStatus PerformConfigurationChange(AudioServerPlugInDriverRef driver, AudioObjectID objectID,
                                           UInt64 action, void *info) {
    (void)action; (void)info;
    return validDriver(driver) && validDevice(objectID) ? noErr : kAudioHardwareBadObjectError;
}

static OSStatus AbortConfigurationChange(AudioServerPlugInDriverRef driver, AudioObjectID objectID,
                                         UInt64 action, void *info) {
    (void)action; (void)info;
    return validDriver(driver) && validDevice(objectID) ? noErr : kAudioHardwareBadObjectError;
}

static Boolean plugInHas(AudioObjectPropertySelector selector) {
    switch (selector) {
        case kAudioObjectPropertyBaseClass:
        case kAudioObjectPropertyClass:
        case kAudioObjectPropertyOwner:
        case kAudioObjectPropertyManufacturer:
        case kAudioObjectPropertyOwnedObjects:
        case kAudioPlugInPropertyDeviceList:
        case kAudioPlugInPropertyTranslateUIDToDevice:
        case kAudioPlugInPropertyResourceBundle:
            return true;
        default: return false;
    }
}

static Boolean deviceHas(const AudioObjectPropertyAddress *address) {
    switch (address->mSelector) {
        case kAudioObjectPropertyBaseClass:
        case kAudioObjectPropertyClass:
        case kAudioObjectPropertyOwner:
        case kAudioObjectPropertyName:
        case kAudioObjectPropertyManufacturer:
        case kAudioObjectPropertyOwnedObjects:
        case kAudioDevicePropertyDeviceUID:
        case kAudioDevicePropertyModelUID:
        case kAudioDevicePropertyTransportType:
        case kAudioDevicePropertyRelatedDevices:
        case kAudioDevicePropertyClockDomain:
        case kAudioDevicePropertyDeviceIsAlive:
        case kAudioDevicePropertyDeviceIsRunning:
        case kAudioDevicePropertyNominalSampleRate:
        case kAudioDevicePropertyAvailableNominalSampleRates:
        case kAudioDevicePropertyIsHidden:
        case kAudioDevicePropertyZeroTimeStampPeriod:
        case kAudioDevicePropertyStreams:
        case kAudioObjectPropertyControlList:
            return true;
        case kAudioDevicePropertyDeviceCanBeDefaultDevice:
        case kAudioDevicePropertyLatency:
        case kAudioDevicePropertySafetyOffset:
            return address->mScope == kAudioObjectPropertyScopeInput;
        default: return false;
    }
}

static Boolean streamHas(AudioObjectPropertySelector selector) {
    switch (selector) {
        case kAudioObjectPropertyBaseClass:
        case kAudioObjectPropertyClass:
        case kAudioObjectPropertyOwner:
        case kAudioObjectPropertyOwnedObjects:
        case kAudioObjectPropertyName:
        case kAudioStreamPropertyIsActive:
        case kAudioStreamPropertyDirection:
        case kAudioStreamPropertyTerminalType:
        case kAudioStreamPropertyStartingChannel:
        case kAudioStreamPropertyLatency:
        case kAudioStreamPropertyVirtualFormat:
        case kAudioStreamPropertyPhysicalFormat:
        case kAudioStreamPropertyAvailableVirtualFormats:
        case kAudioStreamPropertyAvailablePhysicalFormats:
            return true;
        default: return false;
    }
}

static Boolean HasProperty(AudioServerPlugInDriverRef driver, AudioObjectID objectID, pid_t processID,
                           const AudioObjectPropertyAddress *address) {
    (void)processID;
    if (!validDriver(driver) || address == NULL) return false;
    if (objectID == kC152ObjectPlugIn) return plugInHas(address->mSelector);
    if (objectID == kC152ObjectDevice) return deviceHas(address);
    if (objectID == kC152ObjectInputStream) return streamHas(address->mSelector);
    return false;
}

static OSStatus IsPropertySettable(AudioServerPlugInDriverRef driver, AudioObjectID objectID, pid_t processID,
                                   const AudioObjectPropertyAddress *address, Boolean *settable) {
    (void)processID;
    if (!validDriver(driver) || address == NULL || settable == NULL) return kAudioHardwareIllegalOperationError;
    if (!HasProperty(driver, objectID, processID, address)) return kAudioHardwareUnknownPropertyError;
    *settable = objectID == kC152ObjectInputStream && address->mSelector == kAudioStreamPropertyIsActive;
    return noErr;
}

static UInt32 plugInSize(AudioObjectPropertySelector selector) {
    switch (selector) {
        case kAudioObjectPropertyBaseClass:
        case kAudioObjectPropertyClass: return sizeof(AudioClassID);
        case kAudioObjectPropertyOwner:
        case kAudioObjectPropertyOwnedObjects:
        case kAudioPlugInPropertyDeviceList:
        case kAudioPlugInPropertyTranslateUIDToDevice: return sizeof(AudioObjectID);
        case kAudioObjectPropertyManufacturer:
        case kAudioPlugInPropertyResourceBundle: return sizeof(CFStringRef);
        default: return 0;
    }
}

static UInt32 deviceSize(const AudioObjectPropertyAddress *address) {
    switch (address->mSelector) {
        case kAudioObjectPropertyBaseClass:
        case kAudioObjectPropertyClass: return sizeof(AudioClassID);
        case kAudioObjectPropertyOwner:
        case kAudioDevicePropertyRelatedDevices: return sizeof(AudioObjectID);
        case kAudioObjectPropertyOwnedObjects:
        case kAudioDevicePropertyStreams:
            return address->mScope == kAudioObjectPropertyScopeOutput ? 0 : sizeof(AudioObjectID);
        case kAudioObjectPropertyName:
        case kAudioObjectPropertyManufacturer:
        case kAudioDevicePropertyDeviceUID:
        case kAudioDevicePropertyModelUID: return sizeof(CFStringRef);
        case kAudioDevicePropertyNominalSampleRate: return sizeof(Float64);
        case kAudioDevicePropertyAvailableNominalSampleRates: return sizeof(AudioValueRange);
        case kAudioObjectPropertyControlList: return 0;
        default: return sizeof(UInt32);
    }
}

static UInt32 streamSize(AudioObjectPropertySelector selector) {
    switch (selector) {
        case kAudioObjectPropertyBaseClass:
        case kAudioObjectPropertyClass: return sizeof(AudioClassID);
        case kAudioObjectPropertyOwner: return sizeof(AudioObjectID);
        case kAudioObjectPropertyOwnedObjects: return 0;
        case kAudioObjectPropertyName: return sizeof(CFStringRef);
        case kAudioStreamPropertyVirtualFormat:
        case kAudioStreamPropertyPhysicalFormat: return sizeof(AudioStreamBasicDescription);
        case kAudioStreamPropertyAvailableVirtualFormats:
        case kAudioStreamPropertyAvailablePhysicalFormats: return sizeof(AudioStreamRangedDescription);
        default: return sizeof(UInt32);
    }
}

static OSStatus GetPropertyDataSize(AudioServerPlugInDriverRef driver, AudioObjectID objectID, pid_t processID,
                                    const AudioObjectPropertyAddress *address, UInt32 qualifierSize,
                                    const void *qualifier, UInt32 *outputSize) {
    (void)qualifierSize; (void)qualifier;
    if (!validDriver(driver) || address == NULL || outputSize == NULL) return kAudioHardwareIllegalOperationError;
    if (!HasProperty(driver, objectID, processID, address)) return kAudioHardwareUnknownPropertyError;
    if (objectID == kC152ObjectPlugIn) *outputSize = plugInSize(address->mSelector);
    else if (objectID == kC152ObjectDevice) *outputSize = deviceSize(address);
    else if (objectID == kC152ObjectInputStream) *outputSize = streamSize(address->mSelector);
    else return kAudioHardwareBadObjectError;
    return noErr;
}

#define REQUIRE_SIZE(required) do { if (dataSize < (required)) return kAudioHardwareBadPropertySizeError; } while (0)
#define STORE_VALUE(type, value) do { REQUIRE_SIZE(sizeof(type)); *((type *)outputData) = (value); *outputSize = sizeof(type); return noErr; } while (0)

static AudioStreamBasicDescription streamFormat(void) {
    AudioStreamBasicDescription format;
    memset(&format, 0, sizeof(format));
    format.mSampleRate = C152_SAMPLE_RATE;
    format.mFormatID = kAudioFormatLinearPCM;
    format.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagsNativeEndian | kAudioFormatFlagIsPacked;
    format.mBytesPerPacket = sizeof(Float32);
    format.mFramesPerPacket = 1;
    format.mBytesPerFrame = sizeof(Float32);
    format.mChannelsPerFrame = 1;
    format.mBitsPerChannel = 32;
    return format;
}

static OSStatus getPlugInData(const AudioObjectPropertyAddress *address, UInt32 qualifierSize,
                              const void *qualifier, UInt32 dataSize, UInt32 *outputSize, void *outputData) {
    switch (address->mSelector) {
        case kAudioObjectPropertyBaseClass: STORE_VALUE(AudioClassID, kAudioObjectClassID);
        case kAudioObjectPropertyClass: STORE_VALUE(AudioClassID, kAudioPlugInClassID);
        case kAudioObjectPropertyOwner: STORE_VALUE(AudioObjectID, kAudioObjectUnknown);
        case kAudioObjectPropertyManufacturer: STORE_VALUE(CFStringRef, CFSTR("codex-micro-stopwatch"));
        case kAudioObjectPropertyOwnedObjects:
        case kAudioPlugInPropertyDeviceList: STORE_VALUE(AudioObjectID, kC152ObjectDevice);
        case kAudioPlugInPropertyTranslateUIDToDevice:
            if (qualifierSize != sizeof(CFStringRef) || qualifier == NULL) return kAudioHardwareBadPropertySizeError;
            STORE_VALUE(AudioObjectID, CFEqual(*(CFStringRef *)qualifier, CFSTR(C152_DEVICE_UID)) ? kC152ObjectDevice : kAudioObjectUnknown);
        case kAudioPlugInPropertyResourceBundle: STORE_VALUE(CFStringRef, CFSTR(""));
        default: return kAudioHardwareUnknownPropertyError;
    }
}

static OSStatus getDeviceData(const AudioObjectPropertyAddress *address, UInt32 dataSize,
                              UInt32 *outputSize, void *outputData) {
    switch (address->mSelector) {
        case kAudioObjectPropertyBaseClass: STORE_VALUE(AudioClassID, kAudioObjectClassID);
        case kAudioObjectPropertyClass: STORE_VALUE(AudioClassID, kAudioDeviceClassID);
        case kAudioObjectPropertyOwner: STORE_VALUE(AudioObjectID, kC152ObjectPlugIn);
        case kAudioObjectPropertyName: STORE_VALUE(CFStringRef, CFSTR("C152 Wireless Mic"));
        case kAudioObjectPropertyManufacturer: STORE_VALUE(CFStringRef, CFSTR("M5Stack C152 / codex-micro-stopwatch"));
        case kAudioDevicePropertyDeviceUID: STORE_VALUE(CFStringRef, CFSTR(C152_DEVICE_UID));
        case kAudioDevicePropertyModelUID: STORE_VALUE(CFStringRef, CFSTR(C152_MODEL_UID));
        case kAudioObjectPropertyOwnedObjects:
        case kAudioDevicePropertyStreams:
            if (address->mScope == kAudioObjectPropertyScopeOutput) { *outputSize = 0; return noErr; }
            STORE_VALUE(AudioObjectID, kC152ObjectInputStream);
        case kAudioDevicePropertyRelatedDevices: STORE_VALUE(AudioObjectID, kC152ObjectDevice);
        case kAudioDevicePropertyTransportType: STORE_VALUE(UInt32, kAudioDeviceTransportTypeVirtual);
        case kAudioDevicePropertyClockDomain: STORE_VALUE(UInt32, 0);
        case kAudioDevicePropertyDeviceIsAlive: STORE_VALUE(UInt32, 1);
        case kAudioDevicePropertyDeviceIsRunning:
            pthread_mutex_lock(&gStateMutex);
            UInt32 running = gRunningClients > 0 ? 1 : 0;
            pthread_mutex_unlock(&gStateMutex);
            STORE_VALUE(UInt32, running);
        case kAudioDevicePropertyDeviceCanBeDefaultDevice: STORE_VALUE(UInt32, 1);
        case kAudioDevicePropertyLatency: STORE_VALUE(UInt32, 960);
        case kAudioDevicePropertySafetyOffset: STORE_VALUE(UInt32, 480);
        case kAudioDevicePropertyNominalSampleRate: STORE_VALUE(Float64, C152_SAMPLE_RATE);
        case kAudioDevicePropertyAvailableNominalSampleRates: {
            REQUIRE_SIZE(sizeof(AudioValueRange));
            AudioValueRange range = {C152_SAMPLE_RATE, C152_SAMPLE_RATE};
            memcpy(outputData, &range, sizeof(range));
            *outputSize = sizeof(range);
            return noErr;
        }
        case kAudioDevicePropertyIsHidden: STORE_VALUE(UInt32, 0);
        case kAudioDevicePropertyZeroTimeStampPeriod: STORE_VALUE(UInt32, C152_ZERO_PERIOD);
        case kAudioObjectPropertyControlList: *outputSize = 0; return noErr;
        default: return kAudioHardwareUnknownPropertyError;
    }
}

static OSStatus getStreamData(const AudioObjectPropertyAddress *address, UInt32 dataSize,
                              UInt32 *outputSize, void *outputData) {
    switch (address->mSelector) {
        case kAudioObjectPropertyBaseClass: STORE_VALUE(AudioClassID, kAudioObjectClassID);
        case kAudioObjectPropertyClass: STORE_VALUE(AudioClassID, kAudioStreamClassID);
        case kAudioObjectPropertyOwner: STORE_VALUE(AudioObjectID, kC152ObjectDevice);
        case kAudioObjectPropertyOwnedObjects: *outputSize = 0; return noErr;
        case kAudioObjectPropertyName: STORE_VALUE(CFStringRef, CFSTR("C152 Wireless Microphone Input"));
        case kAudioStreamPropertyIsActive:
            pthread_mutex_lock(&gStateMutex);
            UInt32 active = gInputActive ? 1 : 0;
            pthread_mutex_unlock(&gStateMutex);
            STORE_VALUE(UInt32, active);
        case kAudioStreamPropertyDirection: STORE_VALUE(UInt32, 1);
        case kAudioStreamPropertyTerminalType: STORE_VALUE(UInt32, kAudioStreamTerminalTypeMicrophone);
        case kAudioStreamPropertyStartingChannel: STORE_VALUE(UInt32, 1);
        case kAudioStreamPropertyLatency: STORE_VALUE(UInt32, 0);
        case kAudioStreamPropertyVirtualFormat:
        case kAudioStreamPropertyPhysicalFormat: {
            REQUIRE_SIZE(sizeof(AudioStreamBasicDescription));
            AudioStreamBasicDescription format = streamFormat();
            memcpy(outputData, &format, sizeof(format));
            *outputSize = sizeof(format);
            return noErr;
        }
        case kAudioStreamPropertyAvailableVirtualFormats:
        case kAudioStreamPropertyAvailablePhysicalFormats: {
            REQUIRE_SIZE(sizeof(AudioStreamRangedDescription));
            AudioStreamRangedDescription description;
            description.mFormat = streamFormat();
            description.mSampleRateRange.mMinimum = C152_SAMPLE_RATE;
            description.mSampleRateRange.mMaximum = C152_SAMPLE_RATE;
            memcpy(outputData, &description, sizeof(description));
            *outputSize = sizeof(description);
            return noErr;
        }
        default: return kAudioHardwareUnknownPropertyError;
    }
}

static OSStatus GetPropertyData(AudioServerPlugInDriverRef driver, AudioObjectID objectID, pid_t processID,
                                const AudioObjectPropertyAddress *address, UInt32 qualifierSize,
                                const void *qualifier, UInt32 dataSize, UInt32 *outputSize, void *outputData) {
    (void)processID;
    if (!validDriver(driver) || address == NULL || outputSize == NULL || outputData == NULL) return kAudioHardwareIllegalOperationError;
    if (objectID == kC152ObjectPlugIn) return getPlugInData(address, qualifierSize, qualifier, dataSize, outputSize, outputData);
    if (objectID == kC152ObjectDevice) return getDeviceData(address, dataSize, outputSize, outputData);
    if (objectID == kC152ObjectInputStream) return getStreamData(address, dataSize, outputSize, outputData);
    return kAudioHardwareBadObjectError;
}

static bool isExactFormat(const AudioStreamBasicDescription *format) {
    AudioStreamBasicDescription expected = streamFormat();
    return format->mSampleRate == expected.mSampleRate && format->mFormatID == expected.mFormatID &&
           format->mFormatFlags == expected.mFormatFlags && format->mBytesPerPacket == expected.mBytesPerPacket &&
           format->mFramesPerPacket == expected.mFramesPerPacket && format->mBytesPerFrame == expected.mBytesPerFrame &&
           format->mChannelsPerFrame == expected.mChannelsPerFrame && format->mBitsPerChannel == expected.mBitsPerChannel;
}

static OSStatus SetPropertyData(AudioServerPlugInDriverRef driver, AudioObjectID objectID, pid_t processID,
                                const AudioObjectPropertyAddress *address, UInt32 qualifierSize,
                                const void *qualifier, UInt32 dataSize, const void *data) {
    (void)processID; (void)qualifierSize; (void)qualifier;
    if (!validDriver(driver) || address == NULL || data == NULL) return kAudioHardwareIllegalOperationError;
    if (!validStream(objectID)) return kAudioHardwareUnknownPropertyError;
    if (address->mSelector == kAudioStreamPropertyIsActive) {
        if (dataSize != sizeof(UInt32)) return kAudioHardwareBadPropertySizeError;
        bool active = *(const UInt32 *)data != 0;
        pthread_mutex_lock(&gStateMutex);
        bool changed = gInputActive != active;
        gInputActive = active;
        pthread_mutex_unlock(&gStateMutex);
        if (changed && gHost != NULL) {
            AudioObjectPropertyAddress changedAddress = {kAudioStreamPropertyIsActive, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
            gHost->PropertiesChanged(gHost, kC152ObjectInputStream, 1, &changedAddress);
        }
        return noErr;
    }
    if (address->mSelector == kAudioStreamPropertyVirtualFormat || address->mSelector == kAudioStreamPropertyPhysicalFormat) {
        if (dataSize != sizeof(AudioStreamBasicDescription)) return kAudioHardwareBadPropertySizeError;
        return isExactFormat((const AudioStreamBasicDescription *)data) ? noErr : kAudioDeviceUnsupportedFormatError;
    }
    return kAudioHardwareUnknownPropertyError;
}

static OSStatus StartIO(AudioServerPlugInDriverRef driver, AudioObjectID objectID, UInt32 clientID) {
    (void)clientID;
    if (!validDriver(driver) || !validDevice(objectID)) return kAudioHardwareBadObjectError;
    pthread_mutex_lock(&gStateMutex);
    if (gRunningClients == UINT64_MAX) { pthread_mutex_unlock(&gStateMutex); return kAudioHardwareIllegalOperationError; }
    if (gRunningClients++ == 0) {
        pthread_mutex_lock(&gIOMutex);
        gTimestampCount = 0;
        gAnchorHostTime = mach_absolute_time();
        pthread_mutex_unlock(&gIOMutex);
    }
    pthread_mutex_unlock(&gStateMutex);
    return noErr;
}

static OSStatus StopIO(AudioServerPlugInDriverRef driver, AudioObjectID objectID, UInt32 clientID) {
    (void)clientID;
    if (!validDriver(driver) || !validDevice(objectID)) return kAudioHardwareBadObjectError;
    pthread_mutex_lock(&gStateMutex);
    if (gRunningClients == 0) { pthread_mutex_unlock(&gStateMutex); return kAudioHardwareIllegalOperationError; }
    --gRunningClients;
    pthread_mutex_unlock(&gStateMutex);
    return noErr;
}

static OSStatus GetZeroTimeStamp(AudioServerPlugInDriverRef driver, AudioObjectID objectID, UInt32 clientID,
                                 Float64 *sampleTime, UInt64 *hostTime, UInt64 *seed) {
    (void)clientID;
    if (!validDriver(driver) || !validDevice(objectID) || sampleTime == NULL || hostTime == NULL || seed == NULL)
        return kAudioHardwareBadObjectError;
    pthread_mutex_lock(&gIOMutex);
    UInt64 now = mach_absolute_time();
    Float64 ticksPerPeriod = gHostTicksPerFrame * C152_ZERO_PERIOD;
    UInt64 next = gAnchorHostTime + (UInt64)((gTimestampCount + 1) * ticksPerPeriod);
    if (next <= now) ++gTimestampCount;
    *sampleTime = (Float64)(gTimestampCount * C152_ZERO_PERIOD);
    *hostTime = gAnchorHostTime + (UInt64)(gTimestampCount * ticksPerPeriod);
    *seed = 1;
    pthread_mutex_unlock(&gIOMutex);
    return noErr;
}

static OSStatus WillDoIOOperation(AudioServerPlugInDriverRef driver, AudioObjectID objectID, UInt32 clientID,
                                  UInt32 operation, Boolean *willDo, Boolean *inPlace) {
    (void)clientID;
    if (!validDriver(driver) || !validDevice(objectID)) return kAudioHardwareBadObjectError;
    bool supported = operation == kAudioServerPlugInIOOperationReadInput;
    if (willDo != NULL) *willDo = supported;
    if (inPlace != NULL) *inPlace = supported;
    return noErr;
}

static OSStatus BeginIOOperation(AudioServerPlugInDriverRef driver, AudioObjectID objectID, UInt32 clientID,
                                 UInt32 operation, UInt32 frames, const AudioServerPlugInIOCycleInfo *cycle) {
    (void)clientID; (void)operation; (void)frames; (void)cycle;
    return validDriver(driver) && validDevice(objectID) ? noErr : kAudioHardwareBadObjectError;
}

static OSStatus DoIOOperation(AudioServerPlugInDriverRef driver, AudioObjectID objectID, AudioObjectID streamID,
                              UInt32 clientID, UInt32 operation, UInt32 frames,
                              const AudioServerPlugInIOCycleInfo *cycle, void *mainBuffer, void *secondaryBuffer) {
    (void)clientID; (void)cycle; (void)secondaryBuffer;
    if (!validDriver(driver) || !validDevice(objectID) || !validStream(streamID)) return kAudioHardwareBadObjectError;
    if (operation == kAudioServerPlugInIOOperationReadInput && mainBuffer != NULL) {
        C152RingBufferRead(&gRing, (float *)mainBuffer, frames);
    }
    return noErr;
}

static OSStatus EndIOOperation(AudioServerPlugInDriverRef driver, AudioObjectID objectID, UInt32 clientID,
                               UInt32 operation, UInt32 frames, const AudioServerPlugInIOCycleInfo *cycle) {
    (void)clientID; (void)operation; (void)frames; (void)cycle;
    return validDriver(driver) && validDevice(objectID) ? noErr : kAudioHardwareBadObjectError;
}
