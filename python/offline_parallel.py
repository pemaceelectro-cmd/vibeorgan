"""Optional offline-only pipe parallelism; no threads in the audio callback.
Each worker owns disjoint pipe states. Reduction remains in original order.
"""
from concurrent.futures import ThreadPoolExecutor
import numpy as np


class PipeBatchRenderer:
    def __init__(self, workers=1):
        if type(workers) is not int or not 1 <= workers <= 16:
            raise ValueError('Workers: integer from 1 to 16')
        self.workers = workers
        self.pool = None

    def close(self):
        if self.pool is not None:
            self.pool.shutdown(wait=True)
            self.pool = None

    def render(self, jobs, factors, zone_div, n):
        # jobs: (engine, gain, zone, remaining release or -1).
        if self.workers == 1 or len(jobs) < 8 or n < 128:
            return None
        if self.pool is None:
            self.pool = ThreadPoolExecutor(
                max_workers=self.workers,
                thread_name_prefix='VibeOrganOffline',
            )
        groups = [[] for _ in range(min(self.workers, len(jobs)))]
        loads = [0] * len(groups)
        costs = [getattr(engine, 'factor', 1) for engine, _, _, _ in jobs]
        # Assign the most expensive pipes first to balance the estimated work.
        for job_index in sorted(range(len(jobs)), key=costs.__getitem__, reverse=True):
            group_index = min(range(len(groups)), key=loads.__getitem__)
            groups[group_index].append(job_index)
            loads[group_index] += costs[job_index]

        def process_group(indices):
            results = []
            for job_index in indices:
                engine, _, zone, release_frames = jobs[job_index]
                frames = n if release_frames < 0 else min(n, release_frames)
                audio = np.empty(frames, dtype=np.float64)
                engine.process_into(audio, factors[zone_div[zone]])
                results.append((job_index, audio))
            return results

        # Wait for every submitted worker even if one raises. Never release a
        # pipe to the pool while another worker still owns its mutable state.
        futures = [self.pool.submit(process_group, group) for group in groups]
        results = [None] * len(jobs)
        error = None
        for future in futures:
            try:
                for job_index, audio in future.result():
                    results[job_index] = audio
            except Exception as exc:
                error = exc
        if error is not None:
            raise error
        return results
