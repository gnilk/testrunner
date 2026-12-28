//
// Created by gnilk on 19.10.23.
//

#ifndef GNKLOG_LOGIPCFIFOUNIX_H
#define GNKLOG_LOGIPCFIFOUNIX_H

//#include "LogInternal.h"
#include <string>
#include <vector>
#include "ipc/IPCBase.h"
namespace gnilk {
    class IPCFifoUnix : public IPCBase {
    public:
        IPCFifoUnix() = default;
        virtual ~IPCFifoUnix() = default;

        bool Open() override;
        bool ConnectTo(const std::string name) override;
        void Close() override;
        bool Available() override;

        // Blocks until at least one of the channels has data, or the timeout expires. One poll
        // covers all of them - no thread per channel.
        static void WaitForData(const std::vector<IPCBase::Ref> &channels, int timeoutMs);

        const std::string &EndpointName() const override {
            return fifoname;
        }


        int32_t Write(const void *data, size_t szBytes) override;
        int32_t Read(void *dstBuffer, size_t maxBytes) override;

    private:
        bool isOpen = false;
        bool isOwner = false;

        std::string fifoname = {};

        // The only real descriptor: opened R/W in ConnectTo. (mkfifo in Open() creates a
        // filesystem object and returns 0/-1, not an fd - so there is no second fd to track.)
        int rwfd = -1;

    };
}


#endif //GNKLOG_LOGIPCFIFOUNIX_H
