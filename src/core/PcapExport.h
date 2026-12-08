#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "FrameStore.h"
#include "PayloadStore.h"
#include "PcapWriter.h"

namespace pl {

// Writes buffered raw bytes of the given frames (newest first is accepted).
// Frames whose bytes were evicted from the payload store are counted as skipped.
size_t WritePcapFrames(PcapWriter& writer, const std::vector<StoredFrame>& newestFirst, const PayloadStore& payloads,
                        size_t* skipped, std::wstring& err);

}  // namespace pl
