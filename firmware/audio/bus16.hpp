#pragma once
#include <array>
#include <cstdint>

namespace vox {
// Proposed shared bus: 20 ms at 16 kHz, two 32-bit slots. Logical values,
// not a claim about a particular DMA driver's byte order or alignment.
using Stereo16Bus = std::array<std::array<uint32_t,2>,320>;
}
