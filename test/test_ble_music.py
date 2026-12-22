import importlib.util
from pathlib import Path
import struct,unittest
p=Path(__file__).resolve().parents[1]/'scripts/ble_music.py'
spec=importlib.util.spec_from_file_location('ble_music',p);module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
class MusicTests(unittest.TestCase):
    def test_versioned_binary_protocol(self):self.assertEqual(module.encode(5,100),bytes([1,5,100]))
    def test_ranges_and_types(self):
        for values in ((6,1),(0,101),(-1,1),(0,-1),(True,1),(0,False),(0,1.5)):
            with self.subTest(values=values),self.assertRaises(ValueError):module.encode(*values)
    def test_line_inputs(self):
        self.assertEqual(module.parse_line('50',2),(2,50));self.assertEqual(module.parse_line('{"level":25,"mode":1}'),(1,25))
        for text in ('true','{"other":2}','{"level":2,"unknown":3}','[1,2]','x'*129):
            with self.subTest(text=text),self.assertRaises((ValueError,TypeError)):module.parse_line(text)
    def test_pcm_silence_gain_and_clipping(self):
        self.assertEqual(module.pcm_level(bytes(100)),0)
        self.assertEqual(module.pcm_level(struct.pack('<hhhh',16384,-16384,16384,-16384),1),50)
        self.assertEqual(module.pcm_level(struct.pack('<hh',32767,-32768),2.5),100)
    def test_uuids_match_firmware(self):
        config=(p.parents[1]/'include/bluetooth/ble_config.h').read_text()
        for value in (module.SERVICE_UUID,module.INPUT_UUID,module.STATUS_UUID):self.assertIn(value,config)
if __name__=='__main__':unittest.main()
