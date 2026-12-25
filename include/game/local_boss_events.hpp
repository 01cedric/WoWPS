#pragma once
// 3.03: the timers of the hand-ported C++ creature scripts - AzerothCore's
// EventMap (src/common/Utilities/EventMap.cpp at the pin) with its multimap
// order: events due at the same time run in the order they were scheduled,
// a group or phase index n is bit n - 1 of an 8-bit mask, an event scheduled
// for phases outside the current phase mask is dropped when it comes due.
// Times are milliseconds of the map's own clock (Update adds the diff).
#include <algorithm>
#include <cstdint>
#include <functional>
#include <cstring>
#include <type_traits>
#include <utility>
#include <memory>
#include <optional>
#include <vector>

namespace wowee::game {

class LocalBossEventMap {
public:
    struct Event { uint64_t time=0; uint32_t id=0; uint8_t groupMask=0,phaseMask=0; };
    static constexpr uint32_t kNever=0xffffffffu;

    /// EventMap::Reset.
    void reset(){events_.clear();now_=0;phaseMask_=0;}
    /// EventMap::Update.
    void update(uint32_t ms){now_+=ms;}
    bool empty() const {return events_.empty();}
    uint8_t phaseMask() const {return phaseMask_;}
    /// SetPhase: 0 clears the mask, 1..8 keep that phase alone.
    void setPhase(uint8_t phase){if(!phase)phaseMask_=0;else if(phase<=8)phaseMask_=uint8_t(1u<<(phase-1u));}
    void addPhase(uint8_t phase){if(phase&&phase<=8)phaseMask_|=uint8_t(1u<<(phase-1u));}
    void removePhase(uint8_t phase){if(phase&&phase<=8)phaseMask_&=uint8_t(~(1u<<(phase-1u)));}
    /// IsInPhase: phase 0 is always true.
    bool isInPhase(uint8_t phase) const {return !phase||(phase<=8&&(phaseMask_&(1u<<(phase-1u))));}
    /// ScheduleEvent(id, time, group, phase): after the events already due then.
    void schedule(uint32_t id,uint32_t ms,uint8_t group=0,uint8_t phase=0) {
        if(group>8||phase>8)return;
        insert({now_+ms,id,uint8_t(group?1u<<(group-1u):0u),uint8_t(phase?1u<<(phase-1u):0u)});
    }
    /// RescheduleEvent: CancelEvent, then ScheduleEvent.
    void reschedule(uint32_t id,uint32_t ms,uint8_t group=0,uint8_t phase=0){cancel(id);schedule(id,ms,group,phase);}
    /// Repeat: the event last executed again, with its group and phase masks.
    void repeat(uint32_t ms){auto e=last_;e.time=now_+ms;insert(e);}
    /// ExecuteEvent: the first due event (0 when none); a due event outside
    /// the current phase mask is erased on the way.
    uint32_t execute() {
        while(!events_.empty()) {
            const auto e=events_.front();
            if(e.time>now_)return 0;
            events_.erase(events_.begin());
            if(phaseMask_&&e.phaseMask&&!(e.phaseMask&phaseMask_))continue;
            last_=e;return e.id;
        }
        return 0;
    }
    /// DelayEvents(delay): every event later by the delay, order kept.
    void delayEvents(uint32_t ms){for(auto& e:events_)e.time+=ms;}
    /// DelayEvents(delay, group): the group's events (all for group 0) move
    /// behind the events already due at their new time.
    void delayEvents(uint32_t ms,uint8_t group) {
        if(group>8||events_.empty())return;
        std::vector<Event> delayed,kept;
        for(const auto& e:events_)
            if(!group||(e.groupMask&(1u<<(group-1u)))){auto d=e;d.time+=ms;delayed.push_back(d);}
            else kept.push_back(e);
        events_=std::move(kept);
        for(const auto& e:delayed)insert(e);
    }
    /// DelayEventsToMax(delay, group): an event of the group due before now +
    /// delay is scheduled anew at the delay with the given group (its own
    /// phase is not carried, as in the reference).
    void delayEventsToMax(uint32_t ms,uint8_t group) {
        for(size_t i=0;i<events_.size();) {
            const auto e=events_[i];
            if(e.time<now_+ms&&(!group||(group<=8&&(e.groupMask&(1u<<(group-1u)))))) {
                events_.erase(events_.begin()+std::ptrdiff_t(i));
                schedule(e.id,ms,group);
                i=0;continue;
            }
            ++i;
        }
    }
    void cancel(uint32_t id){std::erase_if(events_,[&](const auto& e){return e.id==id;});}
    void cancelGroup(uint8_t group) {
        if(!group||group>8)return;
        std::erase_if(events_,[&](const auto& e){return (e.groupMask&(1u<<(group-1u)))!=0;});
    }
    /// GetTimeUntilEvent: kNever when the event is not scheduled.
    uint32_t timeUntil(uint32_t id) const {
        for(const auto& e:events_)if(e.id==id)return uint32_t(std::min<uint64_t>(e.time-std::min(e.time,now_),kNever-1));
        return kNever;
    }
    bool has(uint32_t id) const {return timeUntil(id)!=kNever;}
    const std::vector<Event>& events() const {return events_;}
private:
    // std::multimap::emplace: after the elements with an equal key.
    void insert(const Event& e) {
        const auto at=std::upper_bound(events_.begin(),events_.end(),e.time,[](uint64_t t,const Event& x){return t<x.time;});
        events_.insert(at,e);
    }
    std::vector<Event> events_;
    uint64_t now_=0;
    uint8_t phaseMask_=0;
    Event last_{};
};

class LocalTaskContext;
// Script timers mostly capture one object pointer. Keep small, trivial
// callbacks in the task itself. Large or owning captures retain the normal
// std::function lifetime and copy semantics.
class LocalTaskHandler {
    using Function = std::function<void(LocalTaskContext&)>;
    using Invoke = void(*)(void*, LocalTaskContext&);
    struct Buffer {
        alignas(void*) unsigned char bytes[3*sizeof(void*)]{};
        Buffer() = default;
        Buffer(const Buffer& other) noexcept { std::memcpy(bytes,other.bytes,sizeof bytes); }
        Buffer& operator=(const Buffer& other) noexcept {
            if(this!=&other) std::memcpy(bytes,other.bytes,sizeof bytes);
            return *this;
        }
    };
    mutable Buffer storage_;
    Invoke invoke_ = nullptr;
    std::unique_ptr<Function> owned_;
public:
    LocalTaskHandler() = default;
    LocalTaskHandler(std::nullptr_t) noexcept {}
    template<class F> LocalTaskHandler(F fn) {
        if constexpr(std::is_trivially_copyable_v<F> && std::is_trivially_copy_constructible_v<F>
                     && sizeof(F)<=sizeof(Buffer) && alignof(F)<=alignof(Buffer)) {
            if constexpr(std::is_pointer_v<F>) if(!fn)return;
            std::memcpy(storage_.bytes,&fn,sizeof(F));
            invoke_=[](void* data,LocalTaskContext& ctx){ (*static_cast<F*>(data))(ctx); };
        } else {
            owned_=std::make_unique<Function>(std::move(fn));
        }
    }
    LocalTaskHandler(const LocalTaskHandler& rhs)
        : storage_(rhs.storage_), invoke_(rhs.invoke_),
          owned_(rhs.owned_ ? std::make_unique<Function>(*rhs.owned_) : nullptr) {}
    LocalTaskHandler(LocalTaskHandler&&) noexcept = default;
    LocalTaskHandler& operator=(const LocalTaskHandler& rhs) {
        if(this!=&rhs) *this=LocalTaskHandler(rhs);
        return *this;
    }
    LocalTaskHandler& operator=(LocalTaskHandler&&) noexcept = default;
    explicit operator bool() const noexcept {return invoke_ || (owned_ && *owned_);}
    void operator()(LocalTaskContext& ctx) const {
        if(invoke_)invoke_(storage_.bytes,ctx);
        else if(owned_)(*owned_)(ctx);
        else throw std::bad_function_call();
    }
};

/// 3.03: AzerothCore's TaskScheduler (src/common/Utilities/TaskScheduler.*
/// at the pin) for the ported scripts: a task runs when its end time is
/// reached; Repeat moves the end by the duration from the previous end
/// (not from now); a task scheduled from inside a task counts from that
/// task's end; Update advances the clock even while the validator refuses
/// (BossAI: not while casting), so overdue tasks run once it allows again.
/// Tasks due at the same time keep their insertion order (std::multiset).
class LocalTaskScheduler {
public:
    using Handler=LocalTaskHandler;
    struct Task { uint64_t end=0; uint32_t duration=0; std::optional<uint8_t> group; uint32_t repeated=0; Handler fn; };
    using TaskPtr=std::shared_ptr<Task>;
    void setValidator(std::function<bool()> v){validator_=std::move(v);}
    void clearValidator(){validator_=nullptr;}
    /// RandomDurationBetween (urand of the milliseconds).
    void setRandom(std::function<uint32_t(uint32_t,uint32_t)> r){random_=std::move(r);}
    uint32_t randomBetween(uint32_t lo,uint32_t hi) const {return random_?random_(lo,hi):lo;}
    LocalTaskScheduler& update(uint32_t ms){now_+=ms;dispatch();return *this;}
    LocalTaskScheduler& schedule(uint32_t ms,Handler fn){return scheduleAt(now_,ms,std::nullopt,std::move(fn));}
    LocalTaskScheduler& schedule(uint32_t lo,uint32_t hi,Handler fn){return schedule(randomBetween(lo,hi),std::move(fn));}
    /// Schedule(time, group, task) / Schedule(min, max, group, task).
    LocalTaskScheduler& scheduleGroup(uint32_t ms,uint8_t group,Handler fn){return scheduleAt(now_,ms,group,std::move(fn));}
    LocalTaskScheduler& scheduleGroup(uint32_t lo,uint32_t hi,uint8_t group,Handler fn){return scheduleGroup(randomBetween(lo,hi),group,std::move(fn));}
    LocalTaskScheduler& cancelAll(){tasks_.clear();return *this;}
    LocalTaskScheduler& cancelGroup(uint8_t group){std::erase_if(tasks_,[&](const auto& t){return t->group==group;});return *this;}
    /// DelayAll / DelayGroup: ModifyIf - the moved tasks go back behind the
    /// tasks already due at their new time.
    LocalTaskScheduler& delayAll(uint32_t ms){return modify([](const Task&){return true;},[&](Task& t){t.end+=ms;});}
    LocalTaskScheduler& delayGroup(uint8_t group,uint32_t ms){return modify([&](const Task& t){return t.group==group;},[&](Task& t){t.end+=ms;});}
    LocalTaskScheduler& rescheduleAll(uint32_t ms){const auto end=now_+ms;return modify([](const Task&){return true;},[&](Task& t){t.end=end;});}
    LocalTaskScheduler& rescheduleGroup(uint8_t group,uint32_t ms){const auto end=now_+ms;return modify([&](const Task& t){return t.group==group;},[&](Task& t){t.end=end;});}
    bool isGroupScheduled(uint8_t group) const {return std::any_of(tasks_.begin(),tasks_.end(),[&](const auto& t){return t->group==group;});}
    bool empty() const {return tasks_.empty();}
    uint64_t now() const {return now_;}
    LocalTaskScheduler& scheduleAt(uint64_t from,uint32_t ms,std::optional<uint8_t> group,Handler fn) {
        auto t=std::make_shared<Task>();t->end=from+ms;t->duration=ms;t->group=group;t->fn=std::move(fn);
        insert(std::move(t));return *this;
    }
    void insert(TaskPtr t) {
        const auto at=std::upper_bound(tasks_.begin(),tasks_.end(),t->end,[](uint64_t e,const TaskPtr& x){return e<x->end;});
        tasks_.insert(at,std::move(t));
    }
private:
    void dispatch();
    template<class Pred,class Apply> LocalTaskScheduler& modify(Pred pred,Apply apply) {
        std::vector<TaskPtr> moved;
        for(auto it=tasks_.begin();it!=tasks_.end();)if(pred(**it)){moved.push_back(*it);it=tasks_.erase(it);}else ++it;
        for(auto& t:moved){apply(*t);insert(t);}
        return *this;
    }
    std::vector<TaskPtr> tasks_;
    uint64_t now_=0;
    std::function<bool()> validator_;
    std::function<uint32_t(uint32_t,uint32_t)> random_;
};
/// TaskContext: the running task's own view of its scheduler.
class LocalTaskContext {
public:
    LocalTaskContext(LocalTaskScheduler& owner,LocalTaskScheduler::TaskPtr task):owner_(owner),task_(std::move(task)){}
    /// Repeat(duration): once per context; the end moves from the previous end.
    LocalTaskContext& repeat(uint32_t ms) {
        if(consumed_)return *this;
        task_->duration=ms;task_->end+=ms;++task_->repeated;consumed_=true;
        owner_.insert(task_);return *this;
    }
    LocalTaskContext& repeat(){return repeat(task_->duration);}
    LocalTaskContext& repeat(uint32_t lo,uint32_t hi){return repeat(owner_.randomBetween(lo,hi));}
    /// Schedule from within a task: from this task's end.
    LocalTaskContext& schedule(uint32_t ms,LocalTaskScheduler::Handler fn){owner_.scheduleAt(task_->end,ms,std::nullopt,std::move(fn));return *this;}
    LocalTaskContext& scheduleGroup(uint32_t ms,uint8_t group,LocalTaskScheduler::Handler fn){owner_.scheduleAt(task_->end,ms,group,std::move(fn));return *this;}
    LocalTaskContext& schedule(uint32_t lo,uint32_t hi,LocalTaskScheduler::Handler fn){return schedule(owner_.randomBetween(lo,hi),std::move(fn));}
    LocalTaskContext& cancelAll(){owner_.cancelAll();return *this;}
    LocalTaskContext& cancelGroup(uint8_t group){owner_.cancelGroup(group);return *this;}
    LocalTaskContext& delayAll(uint32_t ms){owner_.delayAll(ms);return *this;}
    LocalTaskContext& delayGroup(uint8_t group,uint32_t ms){owner_.delayGroup(group,ms);return *this;}
    LocalTaskContext& rescheduleGroup(uint8_t group,uint32_t ms){owner_.rescheduleGroup(group,ms);return *this;}
    LocalTaskContext& setGroup(uint8_t group){task_->group=group;return *this;}
    uint32_t repeatCounter() const {return task_->repeated;}
    bool isInGroup(uint8_t group) const {return task_->group==group;}
private:
    LocalTaskScheduler& owner_;
    LocalTaskScheduler::TaskPtr task_;
    bool consumed_=false;
};
inline void LocalTaskScheduler::dispatch() {
    if(validator_&&!validator_())return;
    while(!tasks_.empty()) {
        if(tasks_.front()->end>now_)break;
        auto task=tasks_.front();tasks_.erase(tasks_.begin());
        LocalTaskContext context(*this,task);
        if(task->fn)task->fn(context);
        if(validator_&&!validator_())return;
    }
}

} // namespace wowee::game
