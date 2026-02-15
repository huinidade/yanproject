#include <evl/thread.h>
#include <evl/clock.h>
#include <evl/proxy.h>
#include <stdio.h>

int main()
{
    evl_attach_self("latency-test");
    
    struct evl_proxy proxy;
    evl_create_proxy(&proxy, "latency-proxy", sizeof(uint64_t));
    
    struct timespec period = { .tv_sec = 0, .tv_nsec = 100000 };
    struct timespec next;
    evl_read_clock(CLOCK_MONOTONIC, &next);
    
    uint64_t min = 1000000, max = 0, sum = 0;
    int count = 0;
    
    while (count < 10000) {
        next.tv_nsec += 100000;
        evl_sleep_until(CLOCK_MONOTONIC, &next);
        
        struct timespec now;
        evl_read_clock(CLOCK_MONOTONIC, &now);
        
        uint64_t latency = (now.tv_sec - next.tv_sec) * 1000000000ULL +
                          (now.tv_nsec - next.tv_nsec);
        
        if (latency < min) min = latency;
        if (latency > max) max = latency;
        sum += latency;
        count++;
    }
    
    printf("抖动统计（10000个样本）:\n");
    printf("  最小: %llu ns\n", min);
    printf("  最大: %llu ns\n", max);
    printf("  平均: %llu ns\n", sum / count);
    
    return 0;
}