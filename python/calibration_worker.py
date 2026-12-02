"""Voice calibration outside the Tkinter thread.

The model receives only the bank copy prepared by the editor. The worker
publishes results to a Queue and reads an Event for cancellation. The
GUI thread alone applies the results.
"""


def run_calibration(model, bank, notes, messages, cancel, *, full, single,
                    subset, frequency_multiplier, native=False):
    """Run calibration and publish progress, results or errors."""
    def report(index, total, text):
        messages.put(('progress', index, total, text))

    try:
        if native:
            from native_calibration import calibrate
            method = lambda *a, **kw: calibrate(model, *a, **kw)
        else:
            method = model.calibrate_pipe
        result = method(
            bank, notes, report, cancel.is_set,
            full=full, single=single, subset=subset,
            frequency_multiplier=frequency_multiplier,
        )
        messages.put(('done', result))
    except Exception as exc:
        messages.put(('error', str(exc)))
