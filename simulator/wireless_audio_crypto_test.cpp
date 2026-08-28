#include <array>
#include <cassert>
#include <cstdint>

#include "WirelessAudioCrypto.h"
#include "WirelessAudioProtocol.h"

int main() {
  using namespace wireless_audio;

  Key key{};
  for (std::size_t index = 0; index < key.size(); ++index) {
    key[index] = static_cast<std::uint8_t>(index);
  }
  std::array<std::uint8_t, 32> plaintext{};
  for (std::size_t index = 0; index < plaintext.size(); ++index) {
    plaintext[index] = static_cast<std::uint8_t>(index);
  }
  const Header header = makeHeader(PacketType::Audio,
                                   0x0102030405060708ULL,
                                   0x11223344U,
                                   0x1020304050607080ULL,
                                   plaintext.size());
  SealedPacket sealed{};
  assert(seal(key, header, plaintext.data(), plaintext.size(), sealed));
  assert(sealed.size == kHeaderBytes + plaintext.size() + kTagBytes);

  constexpr std::array<std::uint8_t, 32> expectedCiphertext = {
      0xf9, 0xdb, 0x54, 0x66, 0xd8, 0xa0, 0x90, 0x2f,
      0x41, 0x5f, 0xc2, 0x21, 0x5b, 0x0a, 0x00, 0x59,
      0x8e, 0xcd, 0x34, 0x45, 0x24, 0x6d, 0x9a, 0xc9,
      0x52, 0x83, 0x42, 0xbd, 0x21, 0x60, 0x02, 0xa9,
  };
  constexpr std::array<std::uint8_t, kTagBytes> expectedTag = {
      0x3a, 0xfa, 0x8e, 0x61, 0x99, 0x65, 0x6d, 0x01,
      0xf1, 0x3e, 0x54, 0x4a, 0x74, 0xc7, 0x69, 0x22,
  };
  for (std::size_t index = 0; index < expectedCiphertext.size(); ++index) {
    assert(sealed.bytes[kHeaderBytes + index] == expectedCiphertext[index]);
  }
  for (std::size_t index = 0; index < expectedTag.size(); ++index) {
    assert(sealed.bytes[kHeaderBytes + plaintext.size() + index] ==
           expectedTag[index]);
  }

  std::array<std::uint8_t, 32> opened{};
  std::size_t openedBytes = 0;
  assert(open(key, sealed.bytes.data(), sealed.size, opened.data(),
              opened.size(), openedBytes) == OpenResult::Opened);
  assert(openedBytes == plaintext.size());
  assert(opened == plaintext);

  const Header startHeader = makeHeader(PacketType::Start,
                                        0x0102030405060708ULL,
                                        0,
                                        0,
                                        0);
  SealedPacket sealedStart{};
  assert(seal(key, startHeader, nullptr, 0, sealedStart));
  assert(sealedStart.size == kHeaderBytes + kTagBytes);
  assert(open(key, sealedStart.bytes.data(), sealedStart.size, opened.data(),
              opened.size(), openedBytes) == OpenResult::Opened);
  assert(openedBytes == 0);

  sealed.bytes[kHeaderBytes] ^= 1;
  assert(open(key, sealed.bytes.data(), sealed.size, opened.data(),
              opened.size(), openedBytes) == OpenResult::AuthenticationFailed);
}
