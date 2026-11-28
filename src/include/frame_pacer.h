#pragma once
#include <windows.h>
#include <mmsystem.h>

#include <chrono>
#include <cmath>

// Sleep(1) alone can overshoot a 60 Hz budget by a whole scheduler tick.
// A high-resolution waitable timer sleeps for the remaining frame budget.
class FramePacer {
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002,
                                         TIMER_MODIFY_STATE | SYNCHRONIZE);
    // The finite wait is a backup for the high-resolution timer signal.
    bool fineSleep = timeBeginPeriod(1) == TIMERR_NOERROR;
public:
    FramePacer() = default;
    FramePacer(const FramePacer&) = delete;
    FramePacer& operator=(const FramePacer&) = delete;
    ~FramePacer() {
        if (timer) CloseHandle(timer);
        if (fineSleep) timeEndPeriod(1);
    }
    const char* Wait(double seconds, bool captureWindow = false) {
        if (!(seconds > 0.0)) return "none";
        if (captureWindow) {
            using Clock = std::chrono::steady_clock;
            const auto deadline = Clock::now() + std::chrono::duration<double>(seconds);
            do {
                YieldProcessor();
            } while (Clock::now() < deadline);
            return "capture_deadline";
        }
        LARGE_INTEGER due;
        due.QuadPart = -static_cast<LONGLONG>(seconds * 10000000.0 + 1.0);
        if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) {
            const double timeoutMs = std::ceil(seconds * 1000.0) + 2.0;
            const DWORD timeout = timeoutMs < 1000.0 ? static_cast<DWORD>(timeoutMs) : 1000u;
            if (WaitForSingleObject(timer, timeout) == WAIT_OBJECT_0)
                return "timer";
            CancelWaitableTimer(timer);
            return "timer_timeout";
        }
        Sleep(1);
        return "sleep";
    }
};
