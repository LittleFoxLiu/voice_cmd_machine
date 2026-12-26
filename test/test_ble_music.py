import importlib.util
from pathlib import Path
import struct,unittest
p=Path(__file__).resolve().parents[1]/'laptop_ble/ble_music.py'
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
    def test_song_v2_chunks_and_clear(self):
        frames=module.song_frames('A'*37,'Artist',7)
        self.assertEqual([len(x) for x in frames],[20,20,12,11])
        self.assertEqual(frames[0][:5],bytes([2,1,7,37,0]))
        self.assertEqual(frames[1][:5],bytes([2,1,7,37,15]))
        self.assertEqual(frames[2][:5],bytes([2,1,7,37,30]))
        self.assertEqual(frames[-1][:5],bytes([2,2,7,6,0]))
        self.assertEqual(module.song_frames('',sequence=8),[bytes([2,3,8,0,0])])
        self.assertEqual(module.song_frames('A|B','DJ',9)[0][5:],b'A B')
    def test_long_names_keep_full_bounded_marquee_text(self):
        frames=module.song_frames('T'*300,'A'*300,12)
        self.assertTrue(all(len(frame)<=20 for frame in frames))
        title=b''.join(frame[5:] for frame in frames if frame[1]==1)
        artist=b''.join(frame[5:] for frame in frames if frame[1]==2)
        self.assertEqual(len(title),255)
        self.assertEqual(len(artist),255)
        self.assertTrue(title.endswith(b'...') and artist.endswith(b'...'))
    def test_chinese_metadata_and_utf8_boundary(self):
        frames=module.song_frames('\u4e2d\u6587\u6b4c\u66f2'*40,'\u5468\u6770\u502b',4)
        title=b''.join(frame[5:] for frame in frames if frame[1]==1)
        artist=b''.join(frame[5:] for frame in frames if frame[1]==2)
        self.assertLessEqual(len(title),255)
        self.assertTrue(title.decode('utf-8').endswith('...'))
        self.assertEqual(artist.decode('utf-8'),'\u5468\u6770\u502b')
        self.assertEqual(module.song_frames('\u4e2d\u6587','\u6b4c\u624b',5)[0][5:], '\u4e2d\u6587'.encode('utf-8'))
        self.assertEqual(module.song_frames('\U0001f3b5\u6b4c','',6)[0][5:], '?\u6b4c'.encode('utf-8'))
    def test_progress_packet(self):
        self.assertEqual(module.progress_frame(50,7),bytes([2,4,7,1,0,50]))
        self.assertEqual(module.progress_frame(None,7),bytes([2,4,7,1,0,255]))
        for percent in (-1,101,True,1.5):
            with self.subTest(percent=percent),self.assertRaises(ValueError):module.progress_frame(percent,7)
    def test_pcm_silence_gain_and_clipping(self):
        self.assertEqual(module.pcm_level(bytes(100)),0)
        self.assertEqual(module.pcm_level(struct.pack('<hhhh',16384,-16384,16384,-16384),1),50)
        self.assertEqual(module.pcm_level(struct.pack('<hh',32767,-32768),2.5),100)
    def test_uuids_match_firmware(self):
        config=(p.parents[1]/'include/bluetooth/ble_config.h').read_text()
        for value in (module.SERVICE_UUID,module.INPUT_UUID,module.INFO_UUID,module.STATUS_UUID):self.assertIn(value,config)
if __name__=='__main__':unittest.main()
