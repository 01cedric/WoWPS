// 3.03: the EventMap and TaskScheduler ports of the hand-ported creature
// scripts against the reference semantics (EventMap.cpp, TaskScheduler.*).
#include "game/local_boss_events.hpp"
#include <cassert>
#include <iostream>
#include <string>
#include <vector>

using namespace wowee::game;

static std::vector<uint32_t> drain(LocalBossEventMap& e){std::vector<uint32_t> out;while(const auto id=e.execute())out.push_back(id);return out;}

int main() {
    {
        // Due order; equal times run in the order scheduled (multimap::emplace).
        LocalBossEventMap e;
        e.schedule(3,500);e.schedule(1,200);e.schedule(2,200);e.schedule(4,1000);
        e.update(199);assert(drain(e).empty());
        e.update(1);assert((drain(e)==std::vector<uint32_t>{1,2}));
        e.update(300);assert((drain(e)==std::vector<uint32_t>{3}));
        assert(e.timeUntil(4)==500&&e.timeUntil(9)==LocalBossEventMap::kNever);
        // Repeat: the event last executed, from now.
        e.update(500);assert(e.execute()==4);e.repeat(100);assert(e.timeUntil(4)==100);
        // Reschedule cancels every copy first.
        e.schedule(4,50);e.reschedule(4,700);assert(e.timeUntil(4)==700&&e.events().size()==1);
        std::cout<<"PASS EventMap order, repeat and reschedule\n";
    }
    {
        // Phases: a due event of another phase is erased, not delayed; phase 0 events always run.
        LocalBossEventMap e;
        e.setPhase(1);
        e.schedule(1,100,0,1);e.schedule(2,100,0,2);e.schedule(3,100);
        e.update(100);assert((drain(e)==std::vector<uint32_t>{1,3}));assert(e.empty());
        assert(e.isInPhase(1)&&!e.isInPhase(2)&&e.isInPhase(0));
        e.addPhase(2);assert(e.isInPhase(2));e.removePhase(1);assert(!e.isInPhase(1));
        // No phase set: every event runs.
        e.setPhase(0);e.schedule(5,10,0,3);e.update(10);assert(e.execute()==5);
        // A repeated event keeps its phase mask.
        e.setPhase(2);e.schedule(6,10,0,2);e.update(10);assert(e.execute()==6);e.repeat(10);e.setPhase(1);e.update(10);assert(e.execute()==0&&e.empty());
        std::cout<<"PASS EventMap phases: a due event outside the phase mask is dropped\n";
    }
    {
        // Groups: CancelEventGroup; DelayEvents(delay, group) moves the group's
        // events behind those already due at their new time; DelayEvents(delay) keeps order.
        LocalBossEventMap e;
        e.schedule(1,100,1);e.schedule(2,200,2);e.schedule(3,300,1);
        e.cancelGroup(1);assert(e.events().size()==1&&e.timeUntil(2)==200);
        e.schedule(4,100,1);e.schedule(5,300);
        e.delayEvents(200,1);assert(e.timeUntil(4)==300);
        e.update(300);assert((drain(e)==std::vector<uint32_t>{2,5,4}));
        e.schedule(6,10);e.schedule(7,20);e.delayEvents(1000);assert(e.timeUntil(6)==1010&&e.timeUntil(7)==1020);
        // DelayEventsToMax: events of the group due sooner move to the delay (phase dropped).
        LocalBossEventMap m;m.setPhase(1);
        m.schedule(1,100,1,1);m.schedule(2,5000,1);m.schedule(3,100,2);
        m.delayEventsToMax(1000,1);assert(m.timeUntil(1)==1000&&m.timeUntil(2)==5000&&m.timeUntil(3)==100);
        m.setPhase(2);m.update(1000);assert((drain(m)==std::vector<uint32_t>{3,1}));
        std::cout<<"PASS EventMap groups, DelayEvents and DelayEventsToMax\n";
    }
    {
        // TaskScheduler: Repeat counts from the task's previous end, not from
        // now; a task scheduled inside a task counts from that task's end.
        LocalTaskScheduler s;std::vector<std::string> log;
        s.schedule(1000,[&](LocalTaskContext& c){log.push_back("a"+std::to_string(c.repeatCounter()));c.repeat(1000);});
        s.update(1500);assert((log==std::vector<std::string>{"a0"}));
        s.update(500);assert((log==std::vector<std::string>{"a0","a1"})); // due at 2000, not 2500
        s.schedule(100,[&](LocalTaskContext& c){log.push_back("b");c.schedule(300,[&](LocalTaskContext&){log.push_back("c");});});
        s.update(250);assert(log.back()=="b"); // b ran at 2250 for its end 2100
        s.update(150);assert(log.back()=="c"); // c due at 2100 + 300
        std::cout<<"PASS TaskScheduler Repeat from the previous end, Schedule within a task\n";
    }
    {
        // The validator (BossAI: not while casting) holds dispatch but not the
        // clock: the overdue tasks run as soon as it allows.
        LocalTaskScheduler s;bool casting=true;int runs=0;
        s.setValidator([&]{return !casting;});
        s.schedule(1000,[&](LocalTaskContext& c){++runs;c.repeat(1000);});
        s.update(2500);assert(runs==0);
        casting=false;s.update(0);assert(runs==2); // due at 1000 and its repeat at 2000
        // Groups: cancel, delay (moved behind equal ends), reschedule.
        LocalTaskScheduler g;std::vector<int> order;
        g.scheduleGroup(100,1,[&](LocalTaskContext&){order.push_back(1);});
        g.scheduleGroup(200,2,[&](LocalTaskContext&){order.push_back(2);});
        g.schedule(300,[&](LocalTaskContext&){order.push_back(3);});
        g.delayGroup(1,200);assert(g.isGroupScheduled(1));
        g.update(300);assert((order==std::vector<int>{2,3,1}));
        g.scheduleGroup(100,5,[&](LocalTaskContext&){order.push_back(5);});g.cancelGroup(5);assert(!g.isGroupScheduled(5));
        g.scheduleGroup(900,6,[&](LocalTaskContext&){order.push_back(6);});g.rescheduleGroup(6,10);g.update(10);assert(order.back()==6);
        // A random range uses the scheduler's generator.
        LocalTaskScheduler r;r.setRandom([](uint32_t lo,uint32_t hi){return (lo+hi)/2;});int fired=0;
        r.schedule(100,300,[&](LocalTaskContext& c){++fired;c.repeat(1000,3000);});r.update(199);assert(!fired);r.update(1);assert(fired==1);
        r.update(1999);assert(fired==1);r.update(1);assert(fired==2);
        std::cout<<"PASS TaskScheduler validator, groups and random durations\n";
    }
    {
        LocalTaskScheduler scheduler;
        using Handler=LocalTaskScheduler::Handler;
        Handler empty;
        assert(!empty);
        std::function<void(LocalTaskContext&)> unset;
        Handler fromEmpty=unset;
        assert(!fromEmpty);
        std::vector<int> seen;
        Handler small=[&seen,n=0](LocalTaskContext& ctx) mutable {
            seen.push_back(++n);
            if(n<2)ctx.repeat(10);
        };
        Handler copy=small;
        scheduler.schedule(10,std::move(small));
        scheduler.schedule(10,copy);
        scheduler.update(20);
        assert((seen==std::vector<int>{1,1,2,2}));
        auto life=std::make_shared<std::string>("event");
        std::weak_ptr<std::string> track=life;
        Handler owning=[life,&seen,v=5](LocalTaskContext&) mutable {
            assert(*life=="event");
            seen.push_back(v++);
        };
        copy=owning;
        scheduler.schedule(20,std::move(owning));
        scheduler.schedule(20,std::move(copy));
        life.reset();
        assert(!track.expired());
        scheduler.update(20);
        assert(track.expired());
        assert((seen==std::vector<int>{1,1,2,2,5,5}));
        struct alignas(64) Large {
            int* result;
            void operator()(LocalTaskContext&){++*result;}
        };
        int runs=0;
        scheduler.schedule(1,Large{&runs});
        scheduler.scheduleGroup(1,7,Large{&runs});
        scheduler.cancelGroup(7);
        scheduler.update(1);
        assert(runs==1);
        std::cout<<"PASS copied, repeated, owning, empty and over-aligned task handlers\n";
    }
    return 0;
}
