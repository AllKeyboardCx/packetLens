#include "PcapExport.h"

#include <algorithm>

namespace pl {

size_t WritePcapFrames(PcapWriter& writer, const std::vector<StoredFrame>& newestFirst, const PayloadStore& payloads,
                        size_t* skipped, std::wstring& err) {
    size_t written = 0;
    size_t missed = 0;
    for (auto it = newestFirst.rbegin(); it != newestFirst.rend(); ++it) {
        PayloadEntry entry;
        if (!payloads.get(it->seq, entry)) {
            ++missed;
            continue;
        }
        if (!writer.write(it->tsMicros, entry.bytes.data(), entry.caplen, entry.origLen, err)) {
            if (skipped) *skipped = missed;
            return written;
        }
        ++written;
    }
    if (skipped) *skipped = missed;
    return written;
}

}  // namespace pl
