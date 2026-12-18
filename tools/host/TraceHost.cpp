// Diagnostic only. Link clock domains with signposts outside the paced run.
#include <os/signpost.h>
#include <unistd.h>
#include <cstdio>
#include <mach/mach_time.h>
static void anchors() {
    static auto log=os_log_create("audio.cumulus.timing",OS_LOG_CATEGORY_POINTS_OF_INTEREST);
    for(int i=0;i<32;++i) {
        auto a=mach_absolute_time();
        os_signpost_event_emit(log,OS_SIGNPOST_ID_EXCLUSIVE,"CumulusClock","%{public}llu",a);
        auto b=mach_absolute_time();
        std::printf("anchor %llu %llu\n",a,b);
        usleep(100);
    }
}
#define CUMULUS_CLOCK_ANCHORS
#include "Benchmark.cpp"
