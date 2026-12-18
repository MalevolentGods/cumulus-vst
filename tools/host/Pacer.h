#pragma once
struct Pacer {
    bool enabled;
    int rate, frames;
    int periods=0,late=0;
    uint64_t origin=0, deadline=0, maxLate=0;
#ifdef __APPLE__
    mach_timebase_info_data_t timebase{};
    uint64_t ticks(uint64_t frames) const {
        return frames*1000000000ULL*timebase.denom/(rate*uint64_t(timebase.numer));
    }
    void policy(int kind,thread_policy_t info,int size) {
        if(thread_policy_set(pthread_mach_thread_np(pthread_self()),kind,info,size)!=KERN_SUCCESS) {
            std::cerr<<"Cannot set thread scheduling policy\n";
            std::exit(2);
        }
    }
    Pacer(bool active,int hz,int size=64): enabled(active),rate(hz),frames(size) {
        if(!enabled) return;
        mach_timebase_info(&timebase);
        auto period=uint32_t(ticks(frames));
        thread_time_constraint_policy_data_t config{period,period/4,period,true};
        policy(THREAD_TIME_CONSTRAINT_POLICY,reinterpret_cast<thread_policy_t>(&config),
               THREAD_TIME_CONSTRAINT_POLICY_COUNT);
        origin=mach_absolute_time()+period;
    }
    void stop() {
        if(!enabled) return;
        thread_standard_policy_data_t normal{};
        policy(THREAD_STANDARD_POLICY,reinterpret_cast<thread_policy_t>(&normal),THREAD_STANDARD_POLICY_COUNT);
        enabled=false;
    }
    ~Pacer() { stop(); }
    void wait() {
        if(!enabled) return;
        auto target=origin+ticks(uint64_t(frames)*periods++);
        deadline=origin+ticks(uint64_t(frames)*periods);
        if(mach_wait_until(target)!=KERN_SUCCESS) std::exit(2);
        auto now=mach_absolute_time();
        if(now>target) maxLate=std::max(maxLate,(now-target)*timebase.numer/timebase.denom);
    }
    void finish() {
        if(enabled && mach_absolute_time()>deadline) ++late;
    }
#else
    Pacer(bool active,int hz,int size=64): enabled(active),rate(hz),frames(size) { if(active) std::exit(2); }
    void stop() {}
    void wait() {}
    void finish() {}
#endif
};

