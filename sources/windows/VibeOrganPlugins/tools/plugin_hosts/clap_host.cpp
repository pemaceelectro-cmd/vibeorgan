// Minimal CLAP host: one instance, one stereo output port, note events on port 0.
#include "host_common.h"

#include <clap/clap.h>

#include <algorithm>
#include <cstring>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace {

using namespace hosttest;

// The DLL is loaded and its entry initialised once per process; instances share it.
struct Library {
    HMODULE module{};
    const clap_plugin_entry_t *entry{};
    ~Library() {
        if (entry)
            entry->deinit();
        if (module)
            FreeLibrary(module);
    }
};
Library lib;

class ClapHost final : public PluginHost {
public:
    static std::unique_ptr<PluginHost> create(const std::string &path, std::string &error) {
        auto h = std::unique_ptr<ClapHost>(new ClapHost());
        return h->open(path, error) ? std::move(h) : nullptr;
    }

    ~ClapHost() override {
        stop();
        if (plugin)
            plugin->destroy(plugin);
    }

    std::string describe() const override {
        return description;
    }

    bool saveState(std::vector<uint8_t> &out) override {
        if (!state)
            return false;
        out.clear();
        clap_ostream_t s{&out,
                         [](const clap_ostream_t *st, const void *buf, uint64_t n) -> int64_t {
                             auto *v = static_cast<std::vector<uint8_t> *>(st->ctx);
                             const auto *p = static_cast<const uint8_t *>(buf);
                             v->insert(v->end(), p, p + n);
                             return int64_t(n);
                         }};
        return state->save(plugin, &s);
    }

    bool loadState(const std::vector<uint8_t> &in) override {
        if (!state)
            return false;
        struct Cursor {
            const std::vector<uint8_t> *data;
            size_t pos;
        } cursor{&in, 0};
        clap_istream_t s{&cursor, [](const clap_istream_t *st, void *buf, uint64_t n) -> int64_t {
                             auto *c = static_cast<Cursor *>(st->ctx);
                             const size_t k = std::min<size_t>(size_t(n), c->data->size() - c->pos);
                             std::memcpy(buf, c->data->data() + c->pos, k);
                             c->pos += k;
                             return int64_t(k);
                         }};
        return state->load(plugin, &s);
    }

    bool start(double rate, int maxBlock) override {
        stop();
        if (!plugin->activate(plugin, rate, 1, uint32_t(maxBlock)))
            return false;
        active = true;
        processing = plugin->start_processing(plugin);
        steady = 0;
        return processing;
    }

    void stop() override {
        if (processing)
            plugin->stop_processing(plugin);
        processing = false;
        if (active)
            plugin->deactivate(plugin);
        active = false;
    }

    bool process(const std::vector<NoteEvent> &events, float *left, float *right,
                 int frames) override {
        notes.clear();
        for (const auto &e : events) {
            clap_event_note_t n{};
            n.header.size = sizeof(n);
            n.header.time = uint32_t(e.frame);
            n.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
            n.header.type = e.on ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF;
            n.note_id = -1;
            n.port_index = 0;
            n.channel = int16_t(e.channel);
            n.key = int16_t(e.key);
            n.velocity = e.on ? 0.8 : 0.0;
            notes.push_back(n);
        }
        std::stable_sort(notes.begin(), notes.end(), [](const auto &a, const auto &b) {
            return a.header.time < b.header.time;
        });
        clap_input_events_t in{
            this,
            [](const clap_input_events_t *l) -> uint32_t {
                return uint32_t(static_cast<ClapHost *>(l->ctx)->notes.size());
            },
            [](const clap_input_events_t *l, uint32_t i) -> const clap_event_header_t * {
                auto *h = static_cast<ClapHost *>(l->ctx);
                return &h->notes[i].header;
            }};
        clap_output_events_t out{
            this, [](const clap_output_events_t *, const clap_event_header_t *) { return true; }};
        float *channels[2] = {left, right};
        clap_audio_buffer_t buffer{channels, nullptr, 2, 0, 0};
        clap_process_t p{};
        p.steady_time = steady;
        p.frames_count = uint32_t(frames);
        p.audio_outputs = &buffer;
        p.audio_outputs_count = 1;
        p.in_events = &in;
        p.out_events = &out;
        steady += frames;
        return plugin->process(plugin, &p) != CLAP_PROCESS_ERROR;
    }

private:
    bool open(const std::string &path, std::string &error) {
        if (!lib.module) {
            lib.module = LoadLibraryA(path.c_str());
            if (!lib.module)
                return error = "LoadLibrary failed", false;
            auto *entry = reinterpret_cast<const clap_plugin_entry_t *>(
                GetProcAddress(lib.module, "clap_entry"));
            if (!entry || !entry->init(path.c_str()))
                return error = "clap_entry missing or init failed", false;
            lib.entry = entry;
        }
        auto *factory = static_cast<const clap_plugin_factory_t *>(
            lib.entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
        if (!factory || factory->get_plugin_count(factory) == 0)
            return error = "no plug-in factory", false;
        const auto *desc = factory->get_plugin_descriptor(factory, 0);
        host.clap_version = CLAP_VERSION;
        host.host_data = this;
        host.name = "VibeOrgan test host";
        host.vendor = "VibeOrgan";
        host.url = "";
        host.version = "1";
        host.get_extension = [](const clap_host_t *, const char *) -> const void * {
            return nullptr;
        };
        host.request_restart = [](const clap_host_t *) {};
        host.request_process = [](const clap_host_t *) {};
        host.request_callback = [](const clap_host_t *) {};
        plugin = factory->create_plugin(factory, &host, desc->id);
        if (!plugin || !plugin->init(plugin))
            return error = "create/init failed", false;
        state =
            static_cast<const clap_plugin_state_t *>(plugin->get_extension(plugin, CLAP_EXT_STATE));
        auto *ports = static_cast<const clap_plugin_audio_ports_t *>(
            plugin->get_extension(plugin, CLAP_EXT_AUDIO_PORTS));
        auto *notePorts = static_cast<const clap_plugin_note_ports_t *>(
            plugin->get_extension(plugin, CLAP_EXT_NOTE_PORTS));
        description = std::string(desc->id) + " " + desc->version;
        if (ports) {
            description += ", audio out ports " + std::to_string(ports->count(plugin, false));
            clap_audio_port_info_t info{};
            if (ports->count(plugin, false) && ports->get(plugin, 0, false, &info))
                description += " (" + std::to_string(info.channel_count) + " ch)";
            description += ", in " + std::to_string(ports->count(plugin, true));
        }
        if (notePorts)
            description += ", note in ports " + std::to_string(notePorts->count(plugin, true));
        if (!state)
            return error = "no state extension", false;
        return true;
    }

    clap_host_t host{};
    const clap_plugin_t *plugin{};
    const clap_plugin_state_t *state{};
    std::vector<clap_event_note_t> notes;
    std::string description;
    int64_t steady = 0;
    bool active = false, processing = false;
};

} // namespace

int main(int argc, char **argv) {
    return hosttest::mainWith(argc, argv, "CLAP", false, ClapHost::create);
}
