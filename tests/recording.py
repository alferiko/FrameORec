"""Headset-free regression checks for the recording commands and cadence."""
from pathlib import Path
import struct
import sys
import unittest
import contextlib
import io
import os
import shutil
import subprocess
import tempfile
from unittest import mock

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"recorder"/"engine"))
import capture
import mirror


class Recording(unittest.TestCase):
    def test_no_crop_or_camera(self):
        for width in (1280,1920):
            self.assertEqual(mirror.geometry("eye",width),(1920,0,width,width*9//16))
            with self.assertRaises(ValueError):
                mirror.geometry("eyeLeft",width)
        with self.assertRaises((ValueError,OSError)):
            mirror.open_mirror("/dev/null")
        fmt=bytearray(mirror.FORMAT_SIZE)
        struct.pack_into("=II4sIII",fmt,mirror.WORD,1920,1080,b"RGB3",0,5760,6220800)
        mirror.check_format(fmt)
        struct.pack_into("=I",fmt,mirror.WORD,960)
        with self.assertRaises(ValueError): mirror.check_format(fmt)

    def test_rates(self):
        for rate in (20,24,30,60):
            clock=mirror.FrameClock(rate)
            # Include both endpoints of the ten second sample window.
            self.assertEqual(sum(clock.accept(i*1000000//90) for i in range(901)),rate*10+1)
            self.assertTrue(clock.accept(1))

    def test_encoder(self):
        a=capture.options(["/tmp/Мои ролики","--test-pattern","5"])
        mux=capture.mux_args(a,"h264",10,11)
        self.assertIn("copy",mux)
        self.assertEqual(mux[-3:],["-fd","11","fd:"])
        self.assertNotIn("pulse",mux)
        self.assertNotIn("crop",str(mux))
        self.assertNotIn("/dev/video",str(capture.video_input(a,None)))
        self.assertFalse(a.mic)
        self.assertEqual(a.codec,"auto")
        self.assertIn("video_bitrate=5000000,video_gop_size=59",str(capture.iris_args(a,"/dev/video23","h264")))
        for key in (1,2,4):
            a.gop=key
            self.assertIn("pixelformat=HEVC",str(capture.iris_args(a,"/dev/video23","hevc")))
            self.assertIn(str(key*60),capture.cpu_args(a))

    @unittest.skipUnless(shutil.which("ffmpeg"), "FFmpeg needed to exercise setts")
    def test_encoder_drain_and_source_pause(self):
        # Feed a 1 ms clock, a real 250 ms pause, then three packets with
        # identical arrival times. Recovered timestamps must retain the pause.
        for fps in (20,24,30,60):
            with self.subTest(fps=fps):
                arrivals=f"round(min(N,6)*1000/{fps})+250*gte(N,4)"
                filters="setts=ts="+arrivals.replace(",",r"\,")+","+capture.packet_timestamps(fps)
                lines=subprocess.check_output(
                    ["ffmpeg","-v","error","-nostdin","-f","rawvideo","-pixel_format","gray",
                     "-video_size","32x32","-framerate","1000","-i","pipe:0","-c:v","copy",
                     "-bsf:v",filters,"-f","framecrc","pipe:1"],
                    input=bytes(32*32*10),timeout=10).decode()
                frames=[line.split(",") for line in lines.splitlines() if not line.startswith("#")]
                self.assertEqual(len(frames),10)
                for i,frame in enumerate(frames):
                    self.assertEqual(int(frame[1]),int(frame[2]))
                    self.assertAlmostEqual(int(frame[2]),1000*i/fps+250*(i>=4),delta=1)

    def test_cancel_discards_only_its_own_output(self):
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/"clip.mkv"
            for content in (b"",b"header"):
                def cancel(a,codec,device,mirror,fd,commands):
                    os.write(fd,content)
                    return False
                with mock.patch.object(capture,"capture",side_effect=cancel):
                    self.assertFalse(capture.record_file(None,"h264",None,None,path,None))
                self.assertFalse(path.exists())
            path.write_bytes(b"other recording")
            with self.assertRaises(FileExistsError):
                capture.record_file(None,"h264",None,None,path,None)
            self.assertEqual(path.read_bytes(),b"other recording")

    def test_interruption_preserves_recoverable_recording(self):
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/"clip.mkv"
            for content in (b"",b"recoverable frames"):
                def interrupt(a,codec,device,mirror,fd,commands):
                    os.write(fd,content)
                    raise capture.Failure("INTERRUPTED")
                with mock.patch.object(capture,"capture",side_effect=interrupt):
                    with self.assertRaisesRegex(capture.Failure,"INTERRUPTED"):
                        capture.record_file(None,"hevc",None,None,path,None)
                self.assertEqual(path.exists(),bool(content))
                if content:self.assertEqual(path.read_bytes(),content)

    @unittest.skipUnless(sys.platform=="linux", "Replacing an open file requires Linux")
    def test_cancel_does_not_remove_replacement(self):
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/"clip.mkv"
            def replace(a,codec,device,mirror,fd,commands):
                path.unlink()
                path.write_bytes(b"replacement")
                return False
            with mock.patch.object(capture,"capture",side_effect=replace):
                capture.record_file(None,"h264",None,None,path,None)
            self.assertEqual(path.read_bytes(),b"replacement")

    def test_invalid(self):
        with self.assertRaises(SystemExit),contextlib.redirect_stderr(io.StringIO()):
            capture.options(["folder","--codec","bad"])


if __name__=="__main__":
    unittest.main()
