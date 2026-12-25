#pragma once
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <limits>
#include <stdexcept>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace wowee::core {
// Single producer; one active write and at most one pending immutable snapshot.
// New autosaves coalesce. flush() is the barrier before manual/transactional
// saves or loading another character from the same file.
class SnapshotWriter {
public:
    using Bytes = std::vector<uint8_t>;
    using Write = std::function<bool(const std::string&, const Bytes&)>;
    explicit SnapshotWriter(Write write) : write_(std::move(write)) {}
    SnapshotWriter(const SnapshotWriter&) = delete;
    SnapshotWriter& operator=(const SnapshotWriter&) = delete;
    ~SnapshotWriter() {
        flush();
        { std::lock_guard<std::mutex> lock(mutex_); stopping_ = true; }
        wake_.notify_one();
        if (thread_.joinable()) thread_.join();
    }
    uint64_t submit(std::string path, Bytes bytes) {
        std::lock_guard<std::mutex> lock(mutex_);
        if(serial_==std::numeric_limits<uint64_t>::max())throw std::overflow_error("Snapshot job ID exhausted");
        // If thread creation fails, no snapshot has been accepted/lost.
        if (!thread_.joinable()) thread_ = std::thread([this] { run(); });
        const auto id=++serial_;
        pending_ = Job{std::move(path), std::move(bytes),id};
        wake_.notify_one();
        return id; // Acceptance only; success requires takeSuccess after write.
    }
    void flush() {
        std::unique_lock<std::mutex> lock(mutex_);
        drained_.wait(lock, [this] { return !busy_ && !pending_; });
    }
    bool takeFailure() {
        std::lock_guard<std::mutex> lock(mutex_);
        const bool result = failed_; failed_ = false; return result;
    }
    uint64_t takeSuccess() {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto result=success_;success_=0;return result;
    }
private:
    struct Job { std::string path; Bytes bytes; uint64_t id; };
    void run() {
        for (;;) {
            std::optional<Job> job;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                wake_.wait(lock, [this] { return stopping_ || pending_.has_value(); });
                if (stopping_) return;
                job = std::move(pending_); pending_.reset(); busy_ = true;
            }
            bool success = false;
            try { success = write_(job->path, job->bytes); } catch (...) {}
            const auto id=job->id;
            job.reset(); // release payload before advertising the drained state
            {
                std::lock_guard<std::mutex> lock(mutex_);
                failed_ = failed_ || !success; if(success)success_=id;busy_ = false;
            }
            drained_.notify_all();
        }
    }
    Write write_;
    std::mutex mutex_;
    std::condition_variable wake_, drained_;
    std::optional<Job> pending_;
    std::thread thread_;
    bool stopping_ = false, busy_ = false, failed_ = false;
    uint64_t serial_=0,success_=0;
};
}
