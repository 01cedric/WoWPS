#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace wowee::network {

/// One sequential batch on a single worker. Only fully framed responses
/// from the same HTTPS origin are eligible for connection reuse on PS4.
class HttpSession {
public:
    explicit HttpSession(const std::atomic<bool>& abort);
    ~HttpSession();
    bool get(const std::string& url, std::vector<uint8_t>& body, size_t maxBytes);
private:
    struct State;
    std::unique_ptr<State> state_;
    const std::atomic<bool>& abort;
};

/// Minimal blocking HTTP/1.1 GET into memory (never touches the disk).
/// http:// and https:// (PS4: SceHttp/SceSsl; others: OpenSSL when found at
/// configure time, with certificate + hostname verification; without a TLS
/// library https URLs fail and the placeholder case stays).
/// Socket waits poll the cancellation flag. cancelHttpGet also interrupts SceHttp.
/// The socket is always closed before returning. Follows up to 3 redirects.
bool httpGet(const std::string& url, std::vector<uint8_t>& body,
             const std::atomic<bool>& abort, size_t maxBytes = 8u << 20);

void cancelHttpGet(std::atomic<bool>& abort);

}  // namespace wowee::network
