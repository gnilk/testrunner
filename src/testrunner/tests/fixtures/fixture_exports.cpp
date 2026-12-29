//
// Fixture for test_forkresults_nix.cpp - NOT part of trun_utests.
// Has gnklog linked in, just like trun. The inline functions must be the ones in this library, if trun exports
// its symbols they can be replaced by the copy in trun.
//
#include <cstring>
#include <dlfcn.h>

#include <logger.h>

#include "testinterface.h"

extern "C" {
DLL_EXPORT int test_exports(ITesting *t);
}

static const void *ImageOf(const void *address);
template <typename T>
static const void *AddressOf(T function);

DLL_EXPORT int test_exports(ITesting *t) {
    // trun uses the same function, test_forkresults_exports checks that
    gnilk::Log::kStatus (gnilk::Log::*debug)(const char *) const = &gnilk::Log::Debug<const char *>;

    const void *thisLibrary = ImageOf(AddressOf(&test_exports));
    TR_ASSERT(t, thisLibrary != nullptr);
    TR_ASSERT(t, ImageOf(AddressOf(debug)) == thisLibrary);
    return kTR_Pass;
}

// The executable or library containing the address
static const void *ImageOf(const void *address) {
    Dl_info info = {};
    if (dladdr(address, &info) == 0) {
        return nullptr;
    }
    return info.dli_fbase;
}

// The address comes first in a pointer to a (non-virtual) member function
template <typename T>
static const void *AddressOf(T function) {
    const void *address = nullptr;
    static_assert(sizeof(function) >= sizeof(address));
    memcpy(&address, &function, sizeof(address));
    return address;
}
