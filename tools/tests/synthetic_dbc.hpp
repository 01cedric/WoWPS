#pragma once
// 4.1895 Shared helpers for the load-on-demand addon tests: a synthetic WDBC built from rows,
// a loader for the user's own client tables, and PASS/FAIL counting.
#include "pipeline/dbc_loader.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <variant>
#include <vector>

namespace testdbc {

inline int failures = 0;
inline void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}
inline int finish() {
    std::printf("%s (%d failures)\n", failures ? "FAILED" : "OK", failures);
    return failures ? 1 : 0;
}

using Field = std::variant<int64_t, float, std::string>;

inline std::unique_ptr<wowee::pipeline::DBCFile> make(uint32_t fields, const std::vector<std::vector<Field>>& rows) {
    std::vector<uint8_t> strings{0};
    std::vector<uint32_t> cells;
    for (const auto& row : rows)
        for (uint32_t f = 0; f < fields; ++f) {
            uint32_t v = 0;
            if (f < row.size()) {
                if (auto* i = std::get_if<int64_t>(&row[f])) v = static_cast<uint32_t>(*i);
                else if (auto* x = std::get_if<float>(&row[f])) std::memcpy(&v, x, 4);
                else {
                    const auto& s = std::get<std::string>(row[f]);
                    v = static_cast<uint32_t>(strings.size());
                    strings.insert(strings.end(), s.begin(), s.end());
                    strings.push_back(0);
                }
            }
            cells.push_back(v);
        }
    std::vector<uint8_t> bytes = {'W', 'D', 'B', 'C'};
    auto put = [&](uint32_t v) { for (int i = 0; i < 4; ++i) bytes.push_back(uint8_t(v >> (8 * i))); };
    put(static_cast<uint32_t>(rows.size())); put(fields); put(fields * 4); put(static_cast<uint32_t>(strings.size()));
    for (uint32_t c : cells) put(c);
    bytes.insert(bytes.end(), strings.begin(), strings.end());
    auto dbc = std::make_unique<wowee::pipeline::DBCFile>();
    if (!dbc->load(bytes)) return nullptr;
    return dbc;
}

inline std::unique_ptr<wowee::pipeline::DBCFile> load(const std::string& dir, const char* name) {
    std::ifstream in(dir + "/" + name, std::ios::binary);
    if (!in) return nullptr;
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto dbc = std::make_unique<wowee::pipeline::DBCFile>();
    if (!dbc->load(bytes)) return nullptr;
    return dbc;
}

inline std::string clientDir(int argc, char** argv) {
    const char* env = std::getenv("WOWPS_DBC_DIR");
    return argc > 1 ? argv[1] : env ? env : "Data/dbc";
}

} // namespace testdbc
