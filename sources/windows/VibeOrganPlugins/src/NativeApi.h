#pragma once
// Stable C ABI. Engine operations (including destroy) are serialized by the
// caller. Prepare/load/destroy on the control thread, not in an audio callback.
#ifdef _WIN32
#define VO_API __declspec(dllexport)
#else
#define VO_API __attribute__((visibility("default")))
#endif
extern "C" {
VO_API int vo_abi_version();
VO_API const char *vo_error();
VO_API void *vo_open(const char *utf8_path, int rate, int workers);
VO_API void vo_close(void *);
VO_API int vo_divisions(void *);
VO_API const char *vo_division_name(void *, int);
VO_API int vo_active(void *);
VO_API int vo_latency(void *);
VO_API void vo_note(void *, int division, int note, int on);
VO_API void vo_all_off(void *);
VO_API void vo_reset(void *);
VO_API void vo_stop(void *, int, int);
VO_API void vo_coupler(void *, int, int, int);
VO_API void vo_trem(void *, int, double, double);
VO_API int vo_tuning(void *, double, int);
VO_API void vo_wet(void *, double);
VO_API void vo_gain(void *, double);
VO_API void vo_width(void *, double);
VO_API void vo_bypass(void *, int);
// ABI 3. Late engine: 1 = Architectural SDN, the only engine offered (load
// prepares it); 0 selects the internal FDN reference, for tests only. Returns
// 0 with vo_error on failure. The previous network decays.
VO_API int vo_late_model(void *, int model);
VO_API int vo_late_default(void *);
// Live direct / early / late trims in dB (-80 = off, at most +12), smoothed.
VO_API void vo_balance(void *, double direct, double early, double late);
VO_API double vo_pressure(void *, int);
VO_API int vo_render(void *, float *, float *, int);
VO_API int vo_zones(void *);
VO_API const char *vo_zone_name(void *, int);
VO_API void vo_monitor_wet(void *, double);
VO_API int vo_monitor_render(void *, const double *, double *, int, int);
VO_API void *vo_pipe_open(const char *kind, const double *, int count, double frequency, unsigned seed);
// Optional voice character: the 21 values of schema::character in order, or the
// first 8, 9, 11 or 12 (older callers), or count 0. A preview pipe has no chiff spread.
VO_API void *vo_pipe_open_character(const char *kind, const double *, int count, double frequency,
                                    unsigned seed, const double *character, int characterCount);
VO_API void vo_pipe_close(void *);
// Analysis (docs/jet_drive/03_TRANSIENTS.md): vo_pipe_render with, per frame, five probe
// values of a jet-drive pipe after its last internal sample: foot pressure / P0, jet
// velocity / U0, convection delay (ms), labium deflection (eta - y0) / b, mouth velocity / U0.
VO_API int vo_pipe_render_probe(void *, double *out, double *probe, const double *wind,
                                int frames, int gate);
// The compiled jet-drive record of a pipe: internal rate, frequency, closed, crossing, amp,
// offset, source, z, mass, loss, band, foot, turbulence, output, attenuation, bore delay,
// BoreLoss b0 b1 b2 a1 a2, chest scale (22 values). Returns 22, or 0 for the original loop.
VO_API int vo_pipe_jet_coefficients(void *, double *out, int count);
VO_API void vo_pipe_reset(void *, unsigned seed);
VO_API int vo_pipe_render(void *, double *, const double *wind, int frames, int gate);
// A block command for a single prepared preview pipe. Caller retains handles.
struct VoMixVoice {
    void *pipe;
    int gate, zone, frames, releaseLeft;
    double fromGain, toGain, angle;
};
VO_API int vo_pipe_mix(const VoMixVoice *, int voices, double *sources, int frames, int zones);
VO_API int vo_pipe_release_samples(void *);
}
