#include "game/local_go_animation_delivery.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
int main() {
    LocalGoAnimationContext c{1,7,4,1};
    LocalGameObjectAnimation cue{1,7,localTransientObjectGuid(8),0};
    LocalGoAnimationOutbox host;LocalGoAnimationInbox guest;
    assert(!host.enqueue(c,{2,7,cue.objectId,0},0));
    assert(!host.enqueue(c,{1,7,cue.objectId,0,0},0));
    assert(!host.enqueue(c,{1,7,cue.objectId,0,5001},0));
    assert(host.enqueue(c,cue,0));auto* packet=host.front(c,0);assert(packet);
    assert(!host.acknowledge(packet->sequence,c)); // must first have been sent
    packet->lastSent=0;const auto sent=*packet;
    auto wrong=c;wrong.instance=8;
    assert(!guest.receive(sent,wrong,0));assert(!guest.size());
    assert(guest.receive(sent,c,0));assert(guest.size()==1);
    assert(guest.receive(sent,c,.2));assert(guest.size()==1); // lost ACK/retry
    assert(guest.take(c,.2,[](const auto&){return false;}).empty());
    auto ready=guest.take(c,.3,[](const auto&){return true;});
    assert(ready.size()==1&&ready[0].objectId==cue.objectId&&ready[0].animationId==0);
    assert(ready[0].remainingMs<=4701&&ready[0].remainingMs>=4700); // age is carried into renderer wait
    assert(guest.receive(sent,c,.4));assert(guest.take(c,.4,[](const auto&){return true;}).empty());
    assert(!host.acknowledge(sent.sequence,wrong));assert(host.acknowledge(sent.sequence,c));
    assert(host.size()==0);
    // Expired/skipped IDs must not strand the following stop-and-wait event.
    assert(host.enqueue(c,cue,1));assert(!host.front(c,6));
    assert(host.enqueue(c,cue,6));packet=host.front(c,6);assert(packet&&packet->sequence==3);
    assert(guest.receive(*packet,c,6));assert(guest.size()==1);
    auto phase=c;phase.phase=2;guest.prune(phase,6);assert(!guest.size());
    assert(guest.receive(sent,c,7));assert(!guest.size()); // travel does not reset replay floor
    auto revision=c;revision.revision++;assert(!host.front(revision,7));
    for(size_t i=0;i<kLocalGoAnimationQueueLimit;++i)assert(host.enqueue(c,cue,8));
    assert(!host.enqueue(c,cue,8));assert(host.size()==kLocalGoAnimationQueueLimit);
    assert(!host.front(c,13));
    for(uint32_t i=1;i<=kLocalGoAnimationQueueLimit;++i) {
        auto row=sent;row.sequence=1000+i;assert(guest.receive(row,c,14));
    }
    auto overflow=sent;overflow.sequence=2000;assert(!guest.receive(overflow,c,14));
    guest.prune(c,19);assert(!guest.size());assert(guest.receive(overflow,c,19));
    assert(localGoAnimationSequenceNewer(1,0xffffffffu));
    assert(!localGoAnimationSequenceNewer(0xffffffffu,1));
    assert(localGoAnimationPresentation(c,c,5,0,false,false,false)==LocalGoAnimationPresentation::Wait);
    assert(localGoAnimationPresentation(c,c,5,0,true,false,true)==LocalGoAnimationPresentation::Wait);
    assert(localGoAnimationPresentation(c,c,5,0,true,true,false)==LocalGoAnimationPresentation::Wait);
    assert(localGoAnimationPresentation(c,c,5,0,true,true,true)==LocalGoAnimationPresentation::Play);
    assert(localGoAnimationPresentation(c,revision,5,0,true,true,true)==LocalGoAnimationPresentation::Discard);
    assert(localGoAnimationPresentation(c,c,5,5,true,true,true)==LocalGoAnimationPresentation::Discard);
    std::cout<<"PASS GO animation delivery: scope, ACK/retry, replay, deck readiness, expiry, overflow, sequence wrap\n";
}
