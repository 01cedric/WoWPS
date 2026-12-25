#include "core/snapshot_writer.hpp"
#include <cassert>
#include <cstdint>
#include <iostream>
#include <type_traits>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <stdexcept>
template<class Writer> uint64_t submitReceipt(Writer& writer,uint8_t value) {
    if constexpr(std::is_void_v<decltype(writer.submit("authored",{value}))>) {
        writer.submit("authored",{value});return 0;
    } else return writer.submit("authored",{value});
}
template<class Writer> uint64_t takeSuccess(Writer& writer) {
    if constexpr(requires{writer.takeSuccess();})return writer.takeSuccess();
    else return 0;
}
int main() {
    unsigned writes=0;
    wowee::core::SnapshotWriter writer([&](const auto&,const auto& bytes){
        ++writes;if(bytes.at(0)==4)throw std::runtime_error("authored write exception");
        return bytes.at(0)!=2;
    });
    const auto first=submitReceipt(writer,1);writer.flush();
    if(!first||takeSuccess(writer)!=first) {
        std::cerr<<"Actual SnapshotWriter lacks a successful durable write receipt; submit is not completion\n";return 1;
    }
    assert(takeSuccess(writer)==0&&!writer.takeFailure());
    const auto failed=submitReceipt(writer,2);writer.flush();
    assert(failed>first&&takeSuccess(writer)==0&&writer.takeFailure());
    const auto retry=submitReceipt(writer,3);writer.flush();
    assert(retry>failed&&takeSuccess(writer)==retry&&!writer.takeFailure());
    assert(writes==3);
    const auto exception=submitReceipt(writer,4);writer.flush();
    assert(exception>retry&&takeSuccess(writer)==0&&writer.takeFailure());
    // Deterministic busy + pending coalescing, without sleeps or poll timing.
    std::mutex mutex;std::condition_variable wake;bool entered=false,release=false;
    std::vector<uint8_t> written;
    wowee::core::SnapshotWriter coalesced([&](const auto&,const auto& bytes){
        std::unique_lock lock(mutex);
        if(bytes.at(0)==1){entered=true;wake.notify_all();wake.wait(lock,[&]{return release;});}
        written.push_back(bytes.at(0));return true;
    });
    const auto active=submitReceipt(coalesced,1);
    {std::unique_lock lock(mutex);assert(wake.wait_for(lock,std::chrono::seconds(5),[&]{return entered;}));}
    const auto superseded=submitReceipt(coalesced,2);
    const auto newest=submitReceipt(coalesced,3);
    {std::lock_guard lock(mutex);release=true;}wake.notify_all();coalesced.flush();
    assert(active<superseded&&superseded<newest);
    assert((written==std::vector<uint8_t>{1,3}));
    assert(takeSuccess(coalesced)==newest&&takeSuccess(coalesced)==0&&!coalesced.takeFailure());
    std::cout<<"PASS actual SnapshotWriter success receipt, failure exclusion, consumption and retry ordering\n";
}
