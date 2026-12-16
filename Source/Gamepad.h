#pragma once
#include "Common.h"

// Reads the controller on its own thread (XInput on Windows) and queues events
// for the audio thread. Works while FL Studio is the focused window.
class Gamepad : private juce::Thread
{
public:
    enum Type { Button = 0, Axis = 1, Direct = 2 };

    // Button ids: 0 A, 1 B, 2 X, 3 Y, 4 UP, 5 DOWN, 6 LEFT, 7 RIGHT, 8 LB, 9 RB, 10 START, 11 BACK
    // Axis ids:   0 LX, 1 LY, 2 RX, 3 RY (-1..1), 4 LT, 5 RT (0..1)
    // Direct:     index = layer * 10 + pad (used by the on-screen pads and tests)
    struct Event
    {
        int type = 0;
        int index = 0;
        float value = 0.0f;
        double timeMs = 0.0;
    };

    static Event make (int type, int index, float value)
    {
        Event e;
        e.type = type; e.index = index; e.value = value;
        e.timeMs = juce::Time::getMillisecondCounterHiRes();
        return e;
    }

    Gamepad();
    ~Gamepad() override;

    void push (const Event& e);   // thread-safe
    bool pop (Event& e);          // audio thread only
    bool isConnected() const      { return connected.load(); }

private:
    void run() override;

    juce::AbstractFifo fifo { 512 };
    std::array<Event, 512> events;
    juce::SpinLock pushLock;
    std::atomic<bool> connected { false };
};
