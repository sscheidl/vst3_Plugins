#pragma once

#include "modules.h"

#include <optional>

namespace eurorack_pilot {

// Reference note generator: repeats the last struck, still-held key in
// eighth notes. Receives the same note identity as the manual route.
class Generator {
public:
    void Reset() {
        held_.reset();
        phase_ = 0;
        sounding_ = false;
        pending_release_ = false;
    }

    void Strike(Note note) {
        pending_release_ = sounding_;
        held_ = note;
        phase_ = 0;
    }

    void Release(std::uint32_t key) {
        if(held_ && held_->key == key) {
            held_.reset();
            pending_release_ = sounding_;
        }
    }

    template <class On, class Off>
    void Tick(double tempo, On&& on, Off&& off) {
        if(pending_release_ || (sounding_ && phase_ >= 0.45)) {
            off(kGeneratedKey);
            sounding_ = false;
            pending_release_ = false;
        }
        if(!held_)
            return;
        if(phase_ >= 1.0) {
            on(Note{kGeneratedKey, held_->pitch, held_->velocity});
            sounding_ = true;
            phase_ -= 1.0;
        } else if(phase_ == 0) {
            on(Note{kGeneratedKey, held_->pitch, held_->velocity});
            sounding_ = true;
        }
        phase_ += tempo * 2.0 * kQuantum / (60.0 * kRate);
    }
private:
    static constexpr std::uint32_t kGeneratedKey = 17 * 128;
    std::optional<Note> held_;
    double phase_ = 0;
    bool sounding_ = false;
    bool pending_release_ = false;
};

} // namespace eurorack_pilot
