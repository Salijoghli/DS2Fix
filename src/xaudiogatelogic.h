#pragma once
// XAudio2 2.7 device-loss deadlock (fixes/xaudiofix.cpp): who may run CLeapSystem::OnCriticalError when.
//
// XAudio2 2.7 reports a lost device twice: Windows' audio session callback (OnSessionDisconnected, on a thread pool
// thread) and XAudio2's own mixing thread (its last act after a failed pass). OnCriticalError takes the engine lock;
// called from any thread but the mixing thread it then stops the graph and waits, still holding the lock, for the
// mixing thread to exit. When the session callback comes first and the mixing thread fails right after, the mixing
// thread blocks on that lock and never exits: XAudio2, Wwise's audio thread and then the game's main thread hang.
//
// The gate: an error report from the mixing thread is skipped while another thread's report for the same engine is
// running (that one already records the error, tells Wwise and is waiting for this thread to exit). A report from
// another thread waits until a mixing-thread report already inside has finished (it never waits for anything), so
// the mixing thread can't be caught between its check and the engine lock.
#include <mutex>

namespace xaudiogate {
class Gate {
public:
    // Mixing thread. False: another thread is reporting for this engine; return without the original.
    bool MixerEnter(const void* engine) {
        std::lock_guard lock(m_);
        Slot* s = Find(engine, true);
        if (!s) return true;  // table full (never: one engine at a time): as before the fix
        if (s->others > 0) return false;
        s->mixer = true;
        return true;
    }
    void MixerLeave(const void* engine) {
        std::lock_guard lock(m_);
        if (Slot* s = Find(engine, false)) {
            s->mixer = false;
            Tidy(*s);
        }
    }
    // Any other thread, before the original. Afterwards wait while MixerInside(engine), then call it.
    void OtherEnter(const void* engine) {
        std::lock_guard lock(m_);
        if (Slot* s = Find(engine, true)) ++s->others;
    }
    bool MixerInside(const void* engine) {
        std::lock_guard lock(m_);
        Slot* s = Find(engine, false);
        return s && s->mixer;
    }
    void OtherLeave(const void* engine) {
        std::lock_guard lock(m_);
        if (Slot* s = Find(engine, false)) {
            if (s->others > 0) --s->others;
            Tidy(*s);
        }
    }

private:
    struct Slot {
        const void* engine = nullptr;
        int others = 0;
        bool mixer = false;
    };
    Slot* Find(const void* engine, bool add) {
        Slot* free = nullptr;
        for (Slot& s : slots_) {
            if (s.engine == engine) return &s;
            if (!s.engine && !free) free = &s;
        }
        if (!add || !free) return nullptr;
        free->engine = engine;
        return free;
    }
    static void Tidy(Slot& s) {
        if (s.others == 0 && !s.mixer) s = Slot{};
    }
    std::mutex m_;
    Slot slots_[8];
};

// One error report through the gate: orig() is the engine's OnCriticalError, pause() a short sleep. False: skipped.
template <class Orig, class Pause>
bool Report(Gate& gate, const void* engine, bool fromMixer, Orig&& orig, Pause&& pause) {
    if (fromMixer) {
        if (!gate.MixerEnter(engine)) return false;
        orig();
        gate.MixerLeave(engine);
        return true;
    }
    gate.OtherEnter(engine);
    while (gate.MixerInside(engine)) pause();
    orig();
    gate.OtherLeave(engine);
    return true;
}
}  // namespace xaudiogate
