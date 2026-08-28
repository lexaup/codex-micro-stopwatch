#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <initializer_list>

#include "WirelessAudioProtocol.h"
#include "WirelessUndoProtocol.h"

namespace {

bool bytesEqual(const std::uint8_t* actual,
                std::initializer_list<std::uint8_t> expected) {
  return std::equal(expected.begin(), expected.end(), actual);
}

}  // namespace

int main() {
  using namespace wireless_audio;

  const Header header = makeHeader(PacketType::Audio,
                                   0x0102030405060708ULL,
                                   0x11223344U,
                                   0x1020304050607080ULL,
                                   kAudioPayloadBytes);
  static_assert(sizeof(Header) == kHeaderBytes);
  assert(validateHeader(header, kAudioPayloadBytes));
  assert(!validateHeader(header, kAudioPayloadBytes - 1));

  constexpr std::array<std::uint8_t, kHeaderBytes> expectedHeader = {
      0x43, 0x31, 0x35, 0x32, 0x01, 0x02, 0x00, 0x00,
      0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
      0x11, 0x22, 0x33, 0x44,
      0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80,
      0x03, 0xC0, 0x00, 0x00,
  };
  std::array<std::uint8_t, kHeaderBytes> actualHeader{};
  std::memcpy(actualHeader.data(), &header, sizeof(header));
  assert(actualHeader == expectedHeader);

  constexpr std::array<std::uint8_t, kNonceBytes> expectedNonce = {
      0x01, 0x02, 0x03, 0x04, 0x05, 0x06,
      0x07, 0x08, 0x11, 0x22, 0x33, 0x44,
  };
  assert(makeNonce(0x0102030405060708ULL, 0x11223344U) == expectedNonce);

  Header badMagic = header;
  badMagic.magic[0] = 0;
  assert(!validateHeader(badMagic, kAudioPayloadBytes));

  Header badType = header;
  badType.type = 0xFF;
  assert(!validateHeader(badType, kAudioPayloadBytes));

  Header reserved = header;
  reserved.reserved_be[1] = 1;
  assert(!validateHeader(reserved, kAudioPayloadBytes));

  std::uint8_t payload[9]{};
  std::size_t payloadLength = 0;
  assert(wireless_undo::encode(
      wireless_undo::Control::eligible(0x01020304U), payload,
      sizeof(payload), payloadLength));
  assert(payloadLength == 4);
  assert(bytesEqual(payload, {0x01, 0x02, 0x03, 0x04}));

  assert(wireless_undo::encode(
      wireless_undo::Control::request(0x01020304U, 0xA1A2A3A4U), payload,
      sizeof(payload), payloadLength));
  assert(payloadLength == 8);
  assert(bytesEqual(payload, {0x01, 0x02, 0x03, 0x04,
                              0xA1, 0xA2, 0xA3, 0xA4}));

  assert(wireless_undo::encode(
      wireless_undo::Control::result(
          0x01020304U, 0xA1A2A3A4U,
          wireless_undo::ResultCode::Success),
      payload, sizeof(payload), payloadLength));
  assert(payloadLength == 9);
  assert(payload[8] == 1);

  wireless_undo::Control decoded{};
  assert(wireless_undo::decode(PacketType::UndoResult, payload,
                               payloadLength, decoded));
  assert(decoded.type == PacketType::UndoResult);
  assert(decoded.generation == 0x01020304U);
  assert(decoded.requestNonce == 0xA1A2A3A4U);
  assert(decoded.code ==
         static_cast<std::uint8_t>(wireless_undo::ResultCode::Success));
  assert(!wireless_undo::decode(PacketType::UndoRequest, payload, 7, decoded));
  assert(!wireless_undo::decode(PacketType::UndoResult, payload, 10, decoded));

  payload[8] = 0xFF;
  assert(!wireless_undo::decode(PacketType::UndoResult, payload, 9, decoded));

  assert(!wireless_undo::encode(
      wireless_undo::Control::request(1, 2), payload, 7, payloadLength));
  assert(!wireless_undo::encode(
      wireless_undo::Control::request(1, 2), nullptr, 8, payloadLength));

  std::uint8_t generationPayload[4]{};
  assert(wireless_undo::encodeGeneration(0x10203040U, generationPayload));
  assert(bytesEqual(generationPayload, {0x10, 0x20, 0x30, 0x40}));
  std::uint32_t decodedGeneration = 0;
  assert(wireless_undo::decodeGeneration(generationPayload, 4,
                                         decodedGeneration));
  assert(decodedGeneration == 0x10203040U);
  assert(!wireless_undo::decodeGeneration(generationPayload, 3,
                                          decodedGeneration));

  assert(wireless_undo::acceptsInboundControl(
      PacketType::UndoEligible, wireless_undo::ChannelState::Ready));
  assert(wireless_undo::acceptsInboundControl(
      PacketType::UndoResult, wireless_undo::ChannelState::Live));
  assert(!wireless_undo::acceptsInboundControl(
      PacketType::UndoRequest, wireless_undo::ChannelState::Starting));
  assert(!wireless_undo::acceptsInboundControl(
      PacketType::Ready, wireless_undo::ChannelState::Ready));
}
