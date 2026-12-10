"""Replay hosted PD fixtures through the Tab5 decoder with deterministic gaps."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as temp:
    exe = Path(temp) / "decode"
    subprocess.run(["c++", "-O2", ROOT/"tools/decode_color_pcm.cpp",
                    ROOT/"Tab5Postcards/ColorReceiver.cpp", "-o", exe], check=True)
    for mode, width, height in [("PD90", 320, 256), ("PD120", 640, 496)]:
        audio = subprocess.check_output(["ffmpeg", "-v", "error", "-i",
            ROOT/f"docs/postcards/DW-001-{mode}.flac", "-af", "apad=pad_dur=0.1",
            "-ac", "1", "-ar", "16000", "-f", "s16le", "-"])
        clean = subprocess.check_output([exe], input=audio)
        assert len(clean) == width * height * 3
        cut = 9 * 16000 * 2
        for samples in (256, 512):
            count = samples * 2
            for tail in (audio[cut + count:], bytes(count) + audio[cut:]):
                rgb = subprocess.check_output([exe], input=audio[:cut] + tail)
                assert len(rgb) == len(clean)
                assert rgb[len(rgb)//2:] == clean[len(clean)//2:]
        stopped = subprocess.run([exe], input=audio[:cut] + bytes(4*32000), capture_output=True)
        assert stopped.returncode == 2 and not stopped.stdout
        print(f"{mode}: recovered exact lower half after four timing slips; verified real loss")
