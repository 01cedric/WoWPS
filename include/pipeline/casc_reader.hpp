#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace wowee::pipeline {

// Local, read-only storage. The caller must already know the 16-byte encoding
// ID. Never use an index prefix as the identity of an asset.
class LocalCasc {
public:
    using Id = std::array<uint8_t,16>;
    using Bytes = std::vector<uint8_t>;
    enum class Result {
        Ok, NoIndex, InvalidIndex, NotFound, MissingSegment, Corrupt,
        Unsupported, Encrypted, Limit, Ambiguous
    };
    // Open once on a loader thread. Never mount on the frame path.
    Result open(const std::string& dataDirectory);
    Result read(const Id& id, Bytes& output) const;
    size_t size() const { return count_; }
    static constexpr size_t limit = 32u*1024*1024;
private:
    using Row = std::array<uint8_t,18>;
    std::array<std::vector<Row>,16> tables_;
    std::string path_;
    size_t count_=0;
};
} // namespace wowee::pipeline
