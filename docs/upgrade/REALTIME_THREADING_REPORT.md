# Realtime threading

`RenderWorkers.h` implements a persistent optional cooperative worker pool. The audio caller also claims work. `OrganEngine.cpp` prepares scratch buffers outside render and partitions independent pipes by estimated cost. Workers accumulate locally and the caller reduces in fixed order; room propagation and shared FDN remain centralized. Small jobs use serial rendering. Each pipe has one owner for each dispatch. No thread creation or dynamic job-buffer allocation in render.

Plugin opt-in: set `VIBEORGAN_RT_THREADS=2`, `4`, etc. (2–8, total including caller) before loading a bank. Default is one. Python `NativeEngine` accepts a worker count. There is no automatic host-aware policy, CLAP host thread-pool implementation or plugin UI thread selector yet. Limit workers when using multiple instances or hosts that already parallelize.

Update (VibeOrgan VPO): VPO enables the pool by default with half the logical processors, 1 to 4 threads including the audio thread (`render_threads` in the session file, 0 = automatic; see `sources/windows/VibeOrganVPO/Configuration/FORMATS.md`). The plug-in default is unchanged.

**Important:** this is soft real-time. A claimed job must finish; the callback yields while waiting and wakes workers with a condition-variable notification. OS preemption can extend this wait arbitrarily. No bounded-wait/hard-real-time guarantee is made. Keep serial mode for hosts where worker scheduling is unsuitable. See the measured overruns in PERFORMANCE_REPORT.md. Small pitch groups frequently fail to benefit from parallelism. More global scheduling across groups, host thread pools, SIMD and extended stress/sanitizer runs remain future work.

New CTest checks repeated pool publication (5,000 dispatches) and audio agreement between worker counts. No dedicated ThreadSanitizer or long multi-instance DAW run was completed.
