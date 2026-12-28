//
// Collects the bytes of one IPC channel until a complete message (header + body) has arrived.
//
// A message can be far larger than the pipe buffer, so it trickles in while the sender is
// blocked in its write. Filling this buffer never waits; the decoder reads from it (it is an
// IPCReader) once HasFrame() says the whole message is here.
//

#ifndef TESTRUNNER_IPCFRAMEBUFFER_H
#define TESTRUNNER_IPCFRAMEBUFFER_H

#include <stdint.h>
#include <stdlib.h>
#include <vector>

#include "IPCCore.h"

namespace gnilk {
    class IPCFrameBuffer : public IPCReader {
    public:
        IPCFrameBuffer() = default;
        virtual ~IPCFrameBuffer() = default;

        // Moves everything the source has right now into the buffer, returns false on a read error
        bool FillFrom(IPCReader &source);
        // True when the next message is complete
        bool HasFrame() const;

        int32_t Read(void *dst, size_t nBytes) override;
        bool Available() override;

    private:
        static constexpr size_t READ_CHUNK_SIZE = 65536;

        std::vector<uint8_t> data;
        size_t readOffset = 0;
    };
}

#endif //TESTRUNNER_IPCFRAMEBUFFER_H
