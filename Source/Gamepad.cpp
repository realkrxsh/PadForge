#include "Gamepad.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #include <mmsystem.h>
 #include <xinput.h>
#endif

Gamepad::Gamepad() : juce::Thread ("PadForge gamepad")
{
    startThread (juce::Thread::Priority::high);
}

Gamepad::~Gamepad()
{
    stopThread (2000);
}

void Gamepad::push (const Event& e)
{
    const juce::SpinLock::ScopedLockType lock (pushLock);
    int s1, n1, s2, n2;
    fifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0)      events[(size_t) s1] = e;
    else if (n2 > 0) events[(size_t) s2] = e;
    else return;   // queue full: drop
    fifo.finishedWrite (1);
}

bool Gamepad::pop (Event& e)
{
    int s1, n1, s2, n2;
    fifo.prepareToRead (1, s1, n1, s2, n2);
    if (n1 > 0)      e = events[(size_t) s1];
    else if (n2 > 0) e = events[(size_t) s2];
    else return false;
    fifo.finishedRead (1);
    return true;
}

void Gamepad::run()
{
#if JUCE_WINDOWS
    timeBeginPeriod (1);

    struct Map { WORD mask; int id; };
    static const Map map[] = {
        { XINPUT_GAMEPAD_A, 0 }, { XINPUT_GAMEPAD_B, 1 }, { XINPUT_GAMEPAD_X, 2 }, { XINPUT_GAMEPAD_Y, 3 },
        { XINPUT_GAMEPAD_DPAD_UP, 4 }, { XINPUT_GAMEPAD_DPAD_DOWN, 5 },
        { XINPUT_GAMEPAD_DPAD_LEFT, 6 }, { XINPUT_GAMEPAD_DPAD_RIGHT, 7 },
        { XINPUT_GAMEPAD_LEFT_SHOULDER, 8 }, { XINPUT_GAMEPAD_RIGHT_SHOULDER, 9 },
        { XINPUT_GAMEPAD_START, 10 }, { XINPUT_GAMEPAD_BACK, 11 } };

    int index = -1;
    WORD prevButtons = 0;
    float prevAxis[6] = {};

    while (! threadShouldExit())
    {
        if (index < 0)
        {
            XINPUT_STATE s {};
            for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i)
                if (XInputGetState (i, &s) == ERROR_SUCCESS) { index = (int) i; break; }

            if (index < 0) { connected = false; wait (1000); continue; }   // polling an empty slot is slow, so scan once a second

            connected = true;
            prevButtons = s.Gamepad.wButtons;
            for (float& a : prevAxis) a = 0.0f;
        }

        XINPUT_STATE s {};
        if (XInputGetState ((DWORD) index, &s) != ERROR_SUCCESS)
        {
            // Controller unplugged: release everything so no notes hang.
            for (auto& m : map)
                if (prevButtons & m.mask) push (make (Button, m.id, 0.0f));
            for (int a = 0; a < 6; ++a)
                if (prevAxis[a] != 0.0f) { prevAxis[a] = 0.0f; push (make (Axis, a, 0.0f)); }
            prevButtons = 0;
            index = -1;
            connected = false;
            continue;
        }

        const WORD b = s.Gamepad.wButtons;
        if (b != prevButtons)
        {
            for (auto& m : map)
            {
                const bool was = (prevButtons & m.mask) != 0, is = (b & m.mask) != 0;
                if (was != is) push (make (Button, m.id, is ? 1.0f : 0.0f));
            }
            prevButtons = b;
        }

        const float axes[6] = { s.Gamepad.sThumbLX / 32768.0f, s.Gamepad.sThumbLY / 32768.0f,
                                s.Gamepad.sThumbRX / 32768.0f, s.Gamepad.sThumbRY / 32768.0f,
                                s.Gamepad.bLeftTrigger / 255.0f, s.Gamepad.bRightTrigger / 255.0f };

        for (int a = 0; a < 6; ++a)
        {
            if (std::abs (axes[a] - prevAxis[a]) > 0.004f || (axes[a] == 0.0f && prevAxis[a] != 0.0f))
            {
                prevAxis[a] = axes[a];
                push (make (Axis, a, axes[a]));
            }
        }

        wait (1);
    }

    timeEndPeriod (1);
#else
    // Controller input is Windows-only. Elsewhere the thread just idles
    // (events can still be injected with push() for testing).
    while (! threadShouldExit())
        wait (500);
#endif
}
