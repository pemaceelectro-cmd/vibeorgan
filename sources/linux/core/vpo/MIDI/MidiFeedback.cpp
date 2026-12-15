#include "MidiFeedback.h"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace vpo {
bool validMidiFrame(const MidiBytes &bytes) {
    if (bytes.empty() || bytes.size() > MidiMessage::maxSysExSize)
        return false;
    const auto status = bytes.front();
    if (status == 0xf0)
        return bytes.size() >= 2 && bytes.back() == 0xf7 &&
               std::all_of(bytes.begin() + 1, bytes.end() - 1,
                           [](auto byte) { return byte < 0x80; });
    return bytes.size() == midiShortMessageSize(status) &&
           std::all_of(bytes.begin() + 1, bytes.end(), [](auto byte) { return byte < 0x80; });
}

std::string formatMidiMonitorEntry(const MidiMonitorEntry &entry) {
    std::ostringstream text;
    text << (entry.direction == MidiMonitorEntry::Direction::Input ? "In " : "Out ")
         << entry.endpoint << std::hex << std::uppercase << std::setfill('0');
    for (const auto byte : entry.bytes)
        text << ' ' << std::setw(2) << static_cast<unsigned>(byte);
    if (entry.echo)
        text << " (echo)";
    return text.str();
}

void MidiMonitor::record(MidiMonitorEntry entry) {
    if (!capacity_)
        return;
    if (entries_.size() == capacity_)
        entries_.pop_front();
    entries_.push_back(std::move(entry));
}

MidiFeedback::MidiFeedback(MidiBackend &backend, MidiMonitor &monitor, MidiFeedbackOptions options,
                           Clock clock)
    : backend_(backend), monitor_(monitor), options_(options), clock_(std::move(clock)) {
    if (options_.spacing.count() <= 0 || options_.echoWindow.count() < 0 || !clock_)
        throw std::invalid_argument("Invalid MIDI feedback timing");
}

MidiFeedback::MappingId MidiFeedback::addMapping(MidiFeedbackMapping mapping) {
    if (mapping.output.empty() || !mapping.encode ||
        (mapping.echoInput && mapping.echoInput->empty()))
        throw std::invalid_argument("Invalid MIDI feedback mapping");
    const auto id = nextId_++;
    bindings_.emplace(id, Binding{std::move(mapping), {}});
    return id;
}

bool MidiFeedback::removeMapping(MappingId id) {
    return bindings_.erase(id) != 0;
}

void MidiFeedback::synchronize() {
    for (auto &[id, binding] : bindings_)
        binding.sent.clear();
}

void MidiFeedback::invalidate(const std::string &endpoint) {
    for (auto &[id, binding] : bindings_)
        if (binding.mapping.output == endpoint)
            binding.sent.clear();
}

void MidiFeedback::updateConnections() {
    const auto endpoints = backend_.outputEndpoints();
    const auto used = [&](const std::string &endpoint) {
        return std::any_of(bindings_.begin(), bindings_.end(), [&](const auto &entry) {
            return entry.second.mapping.output == endpoint;
        });
    };
    for (auto it = connections_.begin(); it != connections_.end();) {
        // Endpoint addresses can shift when another device is removed: match by ID only.
        const auto present = std::any_of(endpoints.begin(), endpoints.end(), [&](const auto &port) {
            return port.id == it->first;
        });
        if (present && it->second.port->connected() && used(it->first)) {
            ++it;
        } else {
            invalidate(it->first);
            it = connections_.erase(it);
        }
    }
    for (const auto &endpoint : endpoints) {
        if (used(endpoint.id) && !connections_.count(endpoint.id))
            if (auto port = backend_.openOutput(endpoint))
                connections_.emplace(endpoint.id, Connection{std::move(port)});
    }
}

void MidiFeedback::expireEchoes(MidiClock::time_point now) {
    while (!echoes_.empty() && echoes_.front().expires <= now)
        echoes_.pop_front();
}

bool MidiFeedback::acceptInput(const std::string &endpoint, const MidiBytes &bytes) {
    const auto now = clock_();
    expireEchoes(now);
    const auto echo = std::find_if(echoes_.begin(), echoes_.end(), [&](const auto &entry) {
        return entry.endpoint == endpoint && entry.bytes == bytes;
    });
    const bool suppressed = echo != echoes_.end();
    if (suppressed)
        echoes_.erase(echo);
    monitor_.record({now, MidiMonitorEntry::Direction::Input, endpoint, bytes, suppressed});
    return !suppressed;
}

void MidiFeedback::poll() {
    updateConnections();
    const auto now = clock_();
    expireEchoes(now);
    if (nextSend_ && now < *nextSend_)
        return;

    auto it = bindings_.upper_bound(lastServed_);
    for (std::size_t remaining = bindings_.size(); remaining > 0; --remaining) {
        if (it == bindings_.end())
            it = bindings_.begin();
        auto &[id, binding] = *it++;
        const auto &mapping = binding.mapping;
        const auto connection = connections_.find(mapping.output);
        if (connection == connections_.end())
            continue;
        auto bytes = mapping.encode();
        if (bytes == binding.sent || !validMidiFrame(bytes))
            continue;

        const auto result = connection->second.port->send(bytes);
        if (result == MidiOutputPort::Result::Disconnected) {
            connections_.erase(connection);
            invalidate(mapping.output);
            continue;
        }
        if (result == MidiOutputPort::Result::Busy)
            continue;

        const auto sentAt = clock_();
        lastServed_ = id;
        nextSend_ = sentAt + options_.spacing;
        if (mapping.echoInput && options_.echoWindow.count() > 0) {
            auto expected = mapping.echoFrame ? mapping.echoFrame(bytes) : bytes;
            if (validMidiFrame(expected)) {
                constexpr std::size_t maxEchoes = 256;
                if (echoes_.size() == maxEchoes)
                    echoes_.pop_front();
                echoes_.push_back(
                    {*mapping.echoInput, std::move(expected), sentAt + options_.echoWindow});
            }
        }
        monitor_.record({sentAt, MidiMonitorEntry::Direction::Output, mapping.output, bytes});
        binding.sent = std::move(bytes);
        return;
    }
}
}
