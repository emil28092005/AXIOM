#pragma once
#include "record.hpp"
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

namespace storage {
inline void publish(const std::filesystem::path &path, const std::string &bytes) {
    // Atomically publish to a new name. Never follow or replace a target.
    std::string tmp = (path.parent_path() / ".axiom-XXXXXX").string();
    int fd = ::mkstemp(tmp.data());
    ax::require(fd >= 0, "Cannot create a temporary recording");
    size_t off = 0;
    while (off < bytes.size()) {
        auto n = ::write(fd, bytes.data() + off, bytes.size() - off);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        off += size_t(n);
    }
    bool ready = ::close(fd) == 0 && off == bytes.size();
    bool published = ready && ::link(tmp.c_str(), path.c_str()) == 0;
    ::unlink(tmp.c_str());
    ax::require(published, "Cannot save. Use a new filename on a writable Linux filesystem");
}
} // namespace storage
