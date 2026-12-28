//
// See IPCFrameBuffer.h
//
#include <algorithm>
#include <cstring>

#include "IPCFrameBuffer.h"
#include "IPCMessage.h"

using namespace gnilk;

bool IPCFrameBuffer::FillFrom(IPCReader &source) {
    // Drop what the decoder has consumed already
    data.erase(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(readOffset));
    readOffset = 0;

    while (source.Available()) {
        const size_t oldSize = data.size();
        data.resize(oldSize + READ_CHUNK_SIZE);
        const int32_t nRead = source.Read(data.data() + oldSize, READ_CHUNK_SIZE);
        data.resize(oldSize + static_cast<size_t>(std::max(nRead, 0)));
        if (nRead < 0) {
            return false;
        }
        if (nRead == 0) {
            break;
        }
    }
    return true;
}

bool IPCFrameBuffer::HasFrame() const {
    const size_t nAvailable = data.size() - readOffset;
    IPCMsgHeader header;
    if (nAvailable < sizeof(header)) {
        return false;
    }
    memcpy(&header, data.data() + readOffset, sizeof(header));
    return (nAvailable - sizeof(header)) >= header.msgSize;
}

int32_t IPCFrameBuffer::Read(void *dst, size_t nBytes) {
    const size_t nToCopy = std::min(nBytes, data.size() - readOffset);
    if (nToCopy > 0) {
        memcpy(dst, data.data() + readOffset, nToCopy);
        readOffset += nToCopy;
    }
    return static_cast<int32_t>(nToCopy);
}

bool IPCFrameBuffer::Available() {
    return readOffset < data.size();
}
