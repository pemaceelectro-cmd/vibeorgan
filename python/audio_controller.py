"""One device, block size and lifecycle for the three preview workspaces.
All stream operations run on the GUI thread. DSP callbacks own their state.
"""
class AudioController:
    """Single owner of the PortAudio stream for the three Studio editors.

    The GUI thread calls start/close/recover.
    The callback manipulates neither widgets nor stream lifecycle.
    """
    def __init__(self):
        self.stream = None
        self.owner = None
        self.device = None
        self.blocksize = 1024

    def close(self, owner):
        """Stop the stream before resetting its owner state."""
        if self.owner is not owner:
            return
        stream = self.stream
        self.stream = self.owner = None
        try:
            if stream is not None:
                try:
                    stop = getattr(stream, 'stop', None)
                    if stop is not None:
                        stop()
                finally:
                    stream.close()
        finally:
            owner.reset_transport()

    def recover(self, owner):
        if self.owner is owner and self.stream is not None and not getattr(self.stream, 'active', True):
            self.close(owner)

    def start(self, owner, driver, callback):
        """Transfer the device to an editor without concurrent streams."""
        if driver is None:
            raise RuntimeError('Install sounddevice for real-time playback')
        if self.owner is owner and self.stream is not None:
            return
        if self.owner is not None:
            self.close(self.owner)
        stream = driver.OutputStream(samplerate=48000, blocksize=self.blocksize,
                                     device=self.device, latency='high', channels=2,
                                     dtype='float32', callback=callback)
        try:
            stream.start()
        except Exception:
            stream.close()
            raise
        self.owner, self.stream = owner, stream


class AudioWorkspace:
    @property
    def stream(self):
        return self.transport.stream if self.transport.owner is self else None

    @property
    def device(self):
        return self.transport.device

    @device.setter
    def device(self, value):
        self.transport.device = value

    @property
    def blocksize(self):
        return self.transport.blocksize

    @blocksize.setter
    def blocksize(self, value):
        self.transport.blocksize = value

    def close_transport(self):
        self.transport.close(self)
