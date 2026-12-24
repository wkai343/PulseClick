module;

#include <atomic>

export module pulse.test.simulation;

export namespace pulse::test {

// This executable does not link the real evdev/uinput implementation. Use a
// pipe to drive the actual ppoll loop and intercept every synthesized edge.
inline int events[2][2]{{-1, -1}, {-1, -1}};
inline std::atomic_int sent[2]{}, released[2]{};
inline std::atomic_int presses{}, releases{};
inline std::atomic_bool simulatedRight{};
inline std::atomic_bool simulatedHeld[2]{};
inline std::atomic_bool failOpen[2]{};
inline std::atomic_bool failNextPress[2]{};

} // namespace pulse::test
