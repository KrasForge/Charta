#pragma once

#include "audio/AudioDecode.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace IKore::audio {

bool decodeOgg(const std::uint8_t* bytes, std::size_t n, PcmAudio& out, std::string& err);
bool decodeMp3(const std::uint8_t* bytes, std::size_t n, PcmAudio& out, std::string& err);
bool decodeAudio(const std::string& filename, const std::uint8_t* bytes, std::size_t n,
                 PcmAudio& out, std::string& err);

} // namespace IKore::audio
