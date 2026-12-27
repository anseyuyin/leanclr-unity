#include "monitor.h"
#include "icalls/system_ioselector.h"
#include "utils/hashmap.h"

namespace leanclr
{
namespace vm
{

static utils::HashMap<RtObject*, int32_t> g_monitor_count;

void Monitor::enter(RtObject* obj)
{
    // FIXME
    g_monitor_count[obj]++;
}

void Monitor::exit(RtObject* obj)
{
    // FIXME
    auto it = g_monitor_count.find(obj);
    if (it == g_monitor_count.end())
    {
        return;
    }
    it->second--;
    if (it->second == 0)
    {
        g_monitor_count.erase(it);
    }
}

bool Monitor::monitor_test_synchronized(RtObject* obj)
{
    // FIXME
    auto it = g_monitor_count.find(obj);
    return it != g_monitor_count.end();
}

void Monitor::monitor_pulse(RtObject* obj)
{
    // FIXME
}

void Monitor::monitor_pulse_all(RtObject* obj)
{
    // FIXME
}

bool Monitor::monitor_wait(RtObject* obj, int32_t milliseconds_timeout)
{
    // Single-threaded cooperative model: wait as a pump so pending Socket/IOSelector jobs and
    // ThreadPool work items can make progress while managed code blocks (e.g. Task.Wait).
    int32_t wait_ms = milliseconds_timeout;
    if (wait_ms < 0 || wait_ms > 10)
    {
        wait_ms = 10;
    }
    icalls::SystemIOSelector::pump(wait_ms);
    auto it = g_monitor_count.find(obj);
    return it != g_monitor_count.end();
}

bool Monitor::monitor_try_enter(RtObject* obj, int32_t timeout)
{
    // FIXME
    g_monitor_count[obj]++;
    return true;
}

void Monitor::monitor_try_enter_with_atomic_var(RtObject* obj, int32_t timeout, bool* lock_taken)
{
    // FIXME
    g_monitor_count[obj]++;
    *lock_taken = true;
}

bool Monitor::monitor_test_owner(RtObject* obj)
{
    // FIXME
    auto it = g_monitor_count.find(obj);
    return it != g_monitor_count.end();
}

} // namespace vm
} // namespace leanclr
