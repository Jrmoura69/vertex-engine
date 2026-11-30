#include "Core/Profiler.h"
#include <algorithm>
#include <cstdio>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef PSAPI_VERSION
#define PSAPI_VERSION 2   // K32GetProcessMemoryInfo (kernel32, sem psapi.lib)
#endif
#include <psapi.h>
#elif defined(__APPLE__)
#include <mach/mach.h>
#else
#include <unistd.h>
#endif

namespace Vertex
{
    Profiler& Profiler::Get()
    {
        static Profiler instance;
        return instance;
    }

    void Profiler::SetEnabled(bool value)
    {
        if (value && !enabled)
        {
            Clear();
        }

        enabled = value;
        inFrame = false;
    }

    void Profiler::BeginFrame()
    {
        if (!enabled) return;
        frameStart = std::chrono::steady_clock::now();
        inFrame = true;

        for (Section& section : sections)
        {
            section.current = 0.0;
            section.callsNow = 0;
        }
    }

    void Profiler::EndFrame()
    {
        if (!enabled || !inFrame) return;
        inFrame = false;

        const float frame = static_cast<float>(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - frameStart).count());
        const float blend = measured < 10 ? 1.0f / static_cast<float>(measured + 1) : 0.05f;   // media movel

        lastFrame = frame;
        averageFrame += (frame - averageFrame) * blend;
        peakFrame = std::max(peakFrame, frame);
        frames[cursor] = frame;

        for (Section& section : sections)
        {
            section.last = static_cast<float>(section.current);
            section.average += (section.last - section.average) * blend;
            section.peak = std::max(section.peak, section.last);
            section.calls = section.callsNow;
            section.history[cursor] = section.last;
        }

        cursor = (cursor + 1) % HistorySize;
        ++measured;
    }

    int Profiler::Register(const char* name)
    {
        for (size_t i = 0; i < sections.size(); ++i)
        {
            if (sections[i].name == name) return static_cast<int>(i);
        }

        Section section;
        section.name = name;
        sections.push_back(section);
        return static_cast<int>(sections.size()) - 1;
    }

    void Profiler::Add(int section, double milliseconds)
    {
        if (!enabled || section < 0 || section >= static_cast<int>(sections.size())) return;
        sections[static_cast<size_t>(section)].current += milliseconds;
        ++sections[static_cast<size_t>(section)].callsNow;
    }

    void Profiler::ResetPeaks()
    {
        peakFrame = lastFrame;
        for (Section& section : sections) section.peak = section.last;
    }

    void Profiler::Clear()
    {
        frames.fill(0.0f);
        cursor = 0;
        measured = 0;
        lastFrame = averageFrame = peakFrame = 0.0f;

        for (Section& section : sections)
        {
            section.current = 0.0;
            section.last = section.average = section.peak = 0.0f;
            section.calls = section.callsNow = 0;
            section.history.fill(0.0f);
        }
    }

    float Profiler::ProcessMemoryMB()
    {
#if defined(_WIN32)
        PROCESS_MEMORY_COUNTERS counters{};
        if (K32GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)))
        {
            return static_cast<float>(counters.WorkingSetSize) / (1024.0f * 1024.0f);
        }
        return 0.0f;
#elif defined(__APPLE__)
        mach_task_basic_info info{};
        mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
        if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS)
        {
            return static_cast<float>(info.resident_size) / (1024.0f * 1024.0f);
        }
        return 0.0f;
#else
        long pages = 0, resident = 0;
        if (FILE* file = std::fopen("/proc/self/statm", "r"))
        {
            if (std::fscanf(file, "%ld %ld", &pages, &resident) != 2) resident = 0;
            std::fclose(file);
        }
        return static_cast<float>(resident) * static_cast<float>(sysconf(_SC_PAGESIZE)) / (1024.0f * 1024.0f);
#endif
    }
}
