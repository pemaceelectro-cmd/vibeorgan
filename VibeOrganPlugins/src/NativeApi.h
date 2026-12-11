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
VO_API double vo_pressure(void *, int);
VO_API int vo_render(void *, float *, float *, int);
VO_API int vo_zones(void *);
VO_API const char *vo_zone_name(void *, int);
VO_API void vo_monitor_wet(void *, double);
VO_API int vo_monitor_render(void *, const double *, double *, int, int);
VO_API void *vo_pipe_open(const char *kind, const double *, int count, double frequency, unsigned seed);
// Optional voice character: the 11 values of schema::character in order, or the
// first 8 or 9 (older callers), or count 0. A preview pipe has no chiff spread.
VO_API void *vo_pipe_open_character(const char *kind, const double *, int count, double frequency,
                                    unsigned seed, const double *character, int characterCount);
VO_API void vo_pipe_close(void *);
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
