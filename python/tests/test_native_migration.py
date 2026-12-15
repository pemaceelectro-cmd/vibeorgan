"""Production native backend integration, without audio hardware."""
import os
import pathlib
import sys
import unittest
import numpy as np
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]))
from native_engine import NativeEngine,NativePipe,NativeZoneBus,NativeOfflineEngine,library,requested
from organ_layout import default_layout
from organ_model import Organ
from section_stop import Stop
from stop_audio import StopAudio
from bank_io import load_factory_catalog, MODELS
from native_calibration import calibrate
from pitch_estimator import estimate_pitch
from pitch import sounding_freq
from zone_audio import VoicePreview
ROOT=pathlib.Path(__file__).resolve().parents[2]

class NativeMigration(unittest.TestCase):
    def test_pipe_and_calibration(self):
        banks,ratios,_=load_factory_catalog()
        for key in (('flue','Principal'),('reed','Trompette')):
            bank=banks[key];f=sounding_freq(69,ratios[key]);
            with NativePipe(key[0],bank[69],f,42) as p:
                p.gate=True; p.process(48000); x=p.process(24000)
                self.assertTrue(np.isfinite(x).all());self.assertGreater(np.max(abs(x)),1e-5)
                self.assertLess(abs(1200*np.log2(estimate_pitch(x,48000)/f)),1)
                p.gate=False;p.process(p.release_samples+512); self.assertFalse(p.process(256).any())
            corrected,report=calibrate(MODELS[key[0]],bank,[69],lambda *a:None,lambda:False,full=False,single=True,subset=False,frequency_multiplier=ratios[key])
            self.assertTrue(report[0][2],report); self.assertEqual(len(report),1)
            np.testing.assert_array_equal(corrected[:69],bank[:69]);np.testing.assert_array_equal(corrected[70:],bank[70:])
    def test_native_monitor(self):
        layout=default_layout(); preview=VoicePreview(48000,layout)
        self.assertIsInstance(preview.bus,NativeZoneBus)
        x=np.zeros(8192);x[0]=1; y=np.empty((len(x),2));preview.process_into(x,y)
        self.assertTrue(np.isfinite(y).all());self.assertGreater(np.max(abs(y)),0)
        preview.process_into(x,y,True);np.testing.assert_array_equal(y[:,0],x)
        b=NativeZoneBus(48000,layout,('great_c','great_cs'),True); b.set_preview_wet(0)
        b.render({'great_c':x,('great_c','side'):x*.25},y);self.assertGreater(np.max(abs(y)),0)
    def test_stop_preview(self):
        s=Stop(); v=s.import_voice(ROOT/'examples/voices/01 Principal.voice.organ');p=s.add_pipe(0,v)
        audio=StopAudio();self.assertIsInstance(audio.bus,NativeZoneBus)
        voices,_=audio.prepare(s.section_at(69),69,seed=42);self.assertIsInstance(voices[0][0],NativePipe)
        audio.publish(voices,.5,midi=69);out=np.empty((4096,2));audio.callback(out,len(out))
        self.assertFalse(audio.last_error);self.assertGreater(np.max(abs(out)),0)
        p.gain=.5;self.assertTrue(audio.relevel(s.section_at(69),69,.5));audio.release();audio.callback(out,len(out));self.assertFalse(audio.last_error)
    def test_organ_and_offline(self):
        organ=Organ.load(next((ROOT/'examples/organs').glob('02 *.organ.json')))
        for e in organ.registration:e.enabled=e.stop.name=='Montre 8'
        self.assertEqual(sum(e.enabled for e in organ.registration),1)
        audio=StopAudio(layout=organ.layout);audio.set_tuning(415,'Equal');audio.set_preview_wet(0)
        self.assertEqual(audio.publish_registration(organ,60,division='great'),1)
        # 16384 frames: the direct sound travels about 30 m in the example cathedral (88 ms).
        self.assertIsInstance(audio.native_command[0],NativeEngine);x=np.empty((16384,2));audio.callback(x,len(x));self.assertFalse(audio.last_error);self.assertGreater(np.max(abs(x)),0)
        audio.release();audio.callback(x,len(x));self.assertFalse(audio.last_error)
        a=NativeOfflineEngine(organ,-80,1,415,'Equal')
        try:
            a.on((0,0,60),'great',60);a.on((1,0,60),'great',60);a.off((0,0,60));a.render(48000)
            x=a.render(24000).mean(axis=1);f=estimate_pitch(x,48000);self.assertIsNotNone(f)
            self.assertLess(abs(1200*np.log2(f/(sounding_freq(60)*415/440))),1)
            a.off((1,0,60));a.all_off();self.assertTrue(np.isfinite(a.render(24000)).all())
        finally:a.close()

if __name__=='__main__': unittest.main()
