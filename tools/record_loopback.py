#!/usr/bin/env python3
"""Record what the PC plays (WASAPI loopback) to a WAV file, e.g. ares output.

usage: record_loopback.py out.wav seconds
Needs pyaudiowpatch (Windows). Same approach as SecondReality-A1200
run/record-loopback.py.
"""
import sys
import wave
import pyaudiowpatch as pyaudio

out, secs = sys.argv[1], float(sys.argv[2])
p = pyaudio.PyAudio()
dev = p.get_default_wasapi_loopback()
sr = int(dev['defaultSampleRate'])
ch = min(2, dev['maxInputChannels'])
stream = p.open(format=pyaudio.paInt16, channels=ch, rate=sr, frames_per_buffer=1024,
                input=True, input_device_index=dev['index'])
w = wave.open(out, 'wb')
w.setnchannels(ch)
w.setsampwidth(2)
w.setframerate(sr)
left = int(sr * secs)
while left > 0:
    n = min(1024, left)
    w.writeframes(stream.read(n, exception_on_overflow=False))
    left -= n
w.close()
stream.stop_stream()
stream.close()
p.terminate()
print(f'{out}: {secs} s, {sr} Hz, {ch} ch ({dev["name"]})')
