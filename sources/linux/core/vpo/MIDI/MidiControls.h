#pragma once

#include "MidiFeedback.h"
#include "MidiLearn.h"

namespace vpo {
// Keep the backend and session alive for the lifetime of these control-thread services.
class MidiControls {
public:
    MidiControls(MidiBackend &backend, MidiRouter router, OrganConsole &console,
                 MidiFeedbackOptions options = {}, MidiFeedback::Clock clock = MidiClock::now)
        : router_(std::move(router)), learn_(router_, console),
          feedback_(backend, monitor_, options, std::move(clock)), devices_(backend, router_) {
        devices_.setInputFilter([this](const std::string &endpoint, const MidiBytes &bytes) {
            return feedback_.acceptInput(endpoint, bytes);
        });
    }

    void poll() {
        devices_.poll();
        feedback_.poll();
    }

    void panic() {
        learn_.cancel();
        devices_.panic();
    }

    MidiRouter &router() {
        return router_;
    }
    MidiLearn &learn() {
        return learn_;
    }
    MidiFeedback &feedback() {
        return feedback_;
    }
    MidiMonitor &monitor() {
        return monitor_;
    }
    std::uint64_t inputLosses() const noexcept {
        return devices_.inputLosses();
    }

private:
    MidiRouter router_;
    MidiLearn learn_;
    MidiMonitor monitor_;
    MidiFeedback feedback_;
    MidiDeviceManager devices_;
};
}
