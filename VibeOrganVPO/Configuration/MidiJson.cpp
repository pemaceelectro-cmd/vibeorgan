#include "JsonCodec.h"

#include <algorithm>

namespace vpo::session_json {
namespace {
constexpr std::array types{"note_off",
                           "note_on",
                           "poly_pressure",
                           "control_change",
                           "program_change",
                           "channel_pressure",
                           "pitch_bend",
                           "bank_select",
                           "rpn",
                           "nrpn",
                           "sysex",
                           "all_sound_off",
                           "reset_all_controllers",
                           "all_notes_off"};
constexpr std::array modes{"momentary",   "toggle",     "explicit_on_off",
                           "continuous",  "increment",  "decrement",
                           "value_range", "press_only", "release_only"};
constexpr std::array edges{"rising", "falling"};
constexpr std::array controls{"manual",
                              "pedalboard",
                              "stop",
                              "coupler",
                              "tremulant",
                              "piston",
                              "expression",
                              "crescendo",
                              "next_registration",
                              "previous_registration",
                              "combination_set",
                              "combination_bank",
                              "general_cancel",
                              "reversible_piston"};
constexpr std::array learnedModes{"keyboard", "activation", "deactivation", "toggle", "continuous"};

MidiBytes bytes(const Json &json) {
    array(json);
    check(json.size() <= MidiMessage::maxSysExSize, "MIDI frame is too long");
    MidiBytes result;
    for (const auto &item : json)
        result.push_back(static_cast<std::uint8_t>(integer(item, 0, 255)));
    return result;
}

MidiControlTarget target(const Json &json) {
    object(json);
    const auto kind = require(
        json, "kind", [](const Json &item) { return enumValue<MidiControlKind>(item, controls); });
    const auto id = optional(json, "id", text);
    if (!id)
        check(kind == MidiControlKind::NextRegistration ||
                  kind == MidiControlKind::PreviousRegistration ||
                  kind == MidiControlKind::GeneralCancel || kind == MidiControlKind::CombinationSet,
              "MIDI target ID is required");
    return {kind, id.value_or("")};
}

Json encodeTarget(const MidiControlTarget &target) {
    Json result{{"kind", controls.at(static_cast<std::size_t>(target.kind))}};
    if (!target.id.empty())
        result["id"] = target.id;
    return result;
}

int channel(const Json &item) {
    return integer(item, 0, 15);
}

void validateMessageFilter(const MidiRule &rule) {
    if (!rule.type)
        return;
    const auto type = *rule.type;
    const bool parameter = type == MidiType::Rpn || type == MidiType::Nrpn;
    const bool wide = parameter || type == MidiType::BankSelect || type == MidiType::PitchBend;
    const bool unnumbered = type == MidiType::BankSelect || type == MidiType::PitchBend ||
                            type == MidiType::ChannelPressure || type == MidiType::SysEx;
    if (rule.number) {
        const auto number = *rule.number;
        check(unnumbered ? number == -1 : number >= 0 && number <= (parameter ? 16383 : 127),
              "Invalid MIDI message number for this type");
    }
    if (rule.value)
        check(*rule.value >= (parameter ? -1 : 0) && *rule.value <= (wide ? 16383 : 127),
              "Invalid MIDI value for this type");
    check(type != MidiType::SysEx || !rule.channel, "SysEx does not have a MIDI channel");
}

MidiRule rule(const Json &json) {
    object(json);
    const auto fourteenBit = [](const Json &item) { return integer(item, -1, 16383); };
    MidiRule result;
    result.device = optional(json, "device", text);
    result.channel = optional(json, "channel", channel);
    result.type =
        optional(json, "type", [](const Json &item) { return enumValue<MidiType>(item, types); });
    result.number = optional(json, "number", fourteenBit);
    result.value = optional(json, "value", fourteenBit);
    result.minimum = optional(json, "minimum", fourteenBit).value_or(-1);
    result.maximum = optional(json, "maximum", fourteenBit).value_or(16383);
    result.step = optional(json, "step", [](const Json &item) {
                      return real(item, 0., 1.);
                  }).value_or(result.step);
    result.explicitState = optional(json, "explicit_state", boolean);
    result.edge =
        optional(json, "edge", [](const Json &item) { return enumValue<MidiEdge>(item, edges); });
    result.mode = optional(json, "mode", [](const Json &item) {
                      return enumValue<MidiMode>(item, modes);
                  }).value_or(result.mode);
    result.sysex = optional(json, "sysex", bytes).value_or(MidiBytes{});
    result.sysexValueByte = optional(json, "sysex_value_byte", [](const Json &item) {
        return static_cast<std::size_t>(integer(item, 1, MidiMessage::maxSysExSize - 2));
    });
    check(result.minimum <= result.maximum, "Inverted MIDI value range");
    check(!result.value || (*result.value >= result.minimum && *result.value <= result.maximum),
          "Exact MIDI value is outside the configured range");
    validateMessageFilter(result);
    if (!result.sysex.empty())
        check(result.sysex.front() == 0xf0 && validMidiFrame(result.sysex) &&
                  (!result.type || result.type == MidiType::SysEx),
              "Invalid SysEx trigger");
    if (result.sysexValueByte)
        check(result.sysex.size() >= 3 && *result.sysexValueByte < result.sysex.size() - 1,
              "SysEx value byte must be inside the data");
    return result;
}

Json encodeRule(const MidiRule &rule) {
    Json json{{"mode", modes.at(static_cast<std::size_t>(rule.mode))}};
    put(json, "device", rule.device);
    put(json, "channel", rule.channel);
    if (rule.type)
        json["type"] = types.at(static_cast<std::size_t>(*rule.type));
    if (rule.edge)
        json["edge"] = edges.at(static_cast<std::size_t>(*rule.edge));
    put(json, "number", rule.number);
    put(json, "value", rule.value);
    put(json, "explicit_state", rule.explicitState);
    put(json, "sysex_value_byte", rule.sysexValueByte);
    if (rule.minimum != -1)
        json["minimum"] = rule.minimum;
    if (rule.maximum != 16383)
        json["maximum"] = rule.maximum;
    if (rule.step != 1. / 127)
        json["step"] = rule.step;
    if (!rule.sysex.empty())
        json["sysex"] = rule.sysex;
    return json;
}

ConsoleProfile::Keyboard keyboard(const Json &json) {
    object(json);
    ConsoleProfile::Keyboard result;
    const auto note = [](const Json &item) { return integer(item, 0, 127); };
    result.port = optional(json, "port", text);
    result.channel = optional(json, "channel", channel);
    result.low = optional(json, "low", note).value_or(0);
    result.high = optional(json, "high", note).value_or(127);
    result.transpose = optional(json, "transpose", [](const Json &item) {
                           return integer(item, -127, 127);
                       }).value_or(0);
    check(result.low <= result.high, "Invalid keyboard compass");
    return result;
}

Json encodeKeyboard(const ConsoleProfile::Keyboard &keyboard) {
    Json json = Json::object();
    put(json, "port", keyboard.port);
    put(json, "channel", keyboard.channel);
    if (keyboard.low != 0)
        json["low"] = keyboard.low;
    if (keyboard.high != 127)
        json["high"] = keyboard.high;
    if (keyboard.transpose != 0)
        json["transpose"] = keyboard.transpose;
    return json;
}

ConsoleProfile::Feedback feedback(const Json &json) {
    object(json);
    ConsoleProfile::Feedback result;
    result.port = require(json, "port", text);
    result.echoPort = optional(json, "echo_port", text);
    result.on = require(json, "on", bytes);
    result.off = optional(json, "off", bytes).value_or(MidiBytes{});
    result.valueByte = optional(json, "value_byte", [](const Json &item) {
        return static_cast<std::size_t>(integer(item, 1, MidiMessage::maxSysExSize - 1));
    });
    check(validMidiFrame(result.on), "Invalid MIDI feedback frame");
    if (result.valueByte)
        check(result.off.empty() &&
                  *result.valueByte < result.on.size() - (result.on.front() == 0xf0 ? 1 : 0),
              "A variable feedback byte must be inside the data and uses one frame");
    else
        check(validMidiFrame(result.off), "Binary feedback requires a valid off frame");
    return result;
}

LearnedMidiBinding learned(const Json &json) {
    object(json);
    const auto control = require(json, "target", target);
    const auto mode = require(json, "mode", [](const Json &item) {
        return enumValue<MidiLearnMode>(item, learnedModes);
    });
    const bool keyTarget =
        control.kind == MidiControlKind::Manual || control.kind == MidiControlKind::Pedalboard;
    check(keyTarget == (mode == MidiLearnMode::Keyboard), "MIDI target and binding mode differ");
    if (mode == MidiLearnMode::Keyboard) {
        check(!json.contains("rule"), "Keyboard binding contains a control rule");
        const auto input = require(json, "keyboard", keyboard);
        return {control, mode,
                MidiManual{control.id, input.port, input.channel, input.low, input.high,
                           input.transpose}};
    }
    check(!json.contains("keyboard"), "Control binding contains a keyboard rule");
    return {control, mode, require(json, "rule", rule)};
}

Json encodeLearned(const LearnedMidiBinding &binding) {
    Json result{{"target", encodeTarget(binding.target)},
                {"mode", learnedModes.at(static_cast<std::size_t>(binding.mode))}};
    if (const auto *manual = std::get_if<MidiManual>(&binding.input)) {
        check(manual->division == binding.target.id, "Learned division differs from its target");
        result["keyboard"] = encodeKeyboard(
            {manual->device, manual->channel, manual->low, manual->high, manual->transpose});
    } else {
        result["rule"] = encodeRule(std::get<MidiRule>(binding.input));
    }
    return result;
}
}

ConsoleProfile decodeProfile(const Json &json) {
    header(json, "vpo-console");
    ConsoleProfile result;
    result.name = require(json, "name", text);
    result.ports = mapField(json, "ports", [](const Json &item) {
        object(item);
        return ConsoleProfile::Port{optional(item, "input", text), optional(item, "output", text)};
    });
    result.keyboards = mapField(json, "keyboards", keyboard);
    result.controls = mapField(json, "controls", rule);
    result.feedback = mapField(json, "feedback", feedback);
    for (const auto &entry : result.keyboards)
        check(!entry.second.port || result.ports.count(*entry.second.port),
              "Unknown keyboard port");
    for (const auto &entry : result.controls)
        check(!entry.second.device || result.ports.count(*entry.second.device),
              "Unknown control port");
    for (const auto &entry : result.feedback)
        check(result.ports.count(entry.second.port) &&
                  (!entry.second.echoPort || result.ports.count(*entry.second.echoPort)),
              "Unknown feedback port");
    return result;
}

Json encodeProfile(const ConsoleProfile &profile) {
    return {{"format", "vpo-console"},
            {"version", version},
            {"name", profile.name},
            {"ports", encodeMap(profile.ports,
                                [](const auto &port) {
                                    Json json = Json::object();
                                    put(json, "input", port.input);
                                    put(json, "output", port.output);
                                    return json;
                                })},
            {"keyboards", encodeMap(profile.keyboards, encodeKeyboard)},
            {"controls", encodeMap(profile.controls, encodeRule)},
            {"feedback", encodeMap(profile.feedback, [](const auto &frame) {
                 Json json{{"port", frame.port}, {"on", frame.on}};
                 put(json, "echo_port", frame.echoPort);
                 put(json, "value_byte", frame.valueByte);
                 if (!frame.off.empty())
                     json["off"] = frame.off;
                 return json;
             })}};
}

OrganMidiMapping decodeOrganMapping(const Json &json) {
    object(json);
    OrganMidiMapping result;
    result.defaultKeyboards = optional(json, "default_keyboards", boolean).value_or(true);
    result.keyboards = mapField(json, "keyboards", text);
    result.controls = mapField(json, "controls", target);
    result.feedback = mapField(json, "feedback", target);
    if (json.contains("disabled_default_channels")) {
        const auto &channels = json.at("disabled_default_channels");
        array(channels);
        for (const auto &item : channels)
            result.disabledDefaultChannels.insert(channel(item));
    }
    if (json.contains("learned")) {
        const auto &items = json.at("learned");
        array(items);
        for (const auto &item : items)
            result.learned.push_back(learned(item));
    }
    return result;
}

Json encodeOrganMapping(const OrganMidiMapping &value) {
    auto learned = Json::array();
    for (const auto &binding : value.learned)
        learned.push_back(encodeLearned(binding));
    return {{"default_keyboards", value.defaultKeyboards},
            {"disabled_default_channels", value.disabledDefaultChannels},
            {"keyboards", value.keyboards},
            {"controls", encodeMap(value.controls, encodeTarget)},
            {"feedback", encodeMap(value.feedback, encodeTarget)},
            {"learned", std::move(learned)}};
}
}
