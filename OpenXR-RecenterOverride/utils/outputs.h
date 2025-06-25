#pragma once

// Copyright (c) 2025 rublev
#include "general.h"

class KeyboardOutput {
public:
    void Init();
    void SendRecenterCommand() const;
private:
    [[nodiscard]] std::pair<unsigned int, bool> GetScanCode(int vKey) const;
    static bool IsExtended(int vKey);
    static INPUT GenerateInput(const std::pair<unsigned, bool>& scanCode, bool keyUp);
    
    std::set<int> m_RecenterShortcut{};
    int recenterIssued{0};
};

namespace feedback {
    enum class Event {
        Error = -1,
        Load,
        Save,
        Recenter,
        Captured,
        Up,
        Down,
        Forward,
        Back,
        Left,
        Right,
        RotLeft,
        RotRight,
    };

    class AudioOut {
      public:
        bool Init();
        void Execute(Event feedback);

      private:
        // TODO: add config key to deactivate
        std::map<Event, int> m_SoundResources{};
    };

} // namespace feedback

// Singleton accessor.
feedback::AudioOut* GetAudioOut();