# Audio: sound for y--

Built on [miniaudio](https://miniaud.io) 0.11.26 with its dr_wav, dr_flac and dr_mp3, plus stb_vorbis 1.25 for Ogg
Vorbis. Everything is in `third_party/`; the build fetches nothing and needs no system audio package.

Every object releases what it holds when its last reference goes: no `init`, `uninit` or `close` call exists.
A sound keeps its engine and its data source alive, a node keeps the node it is attached to, so the order in which
variables go does not matter. Samples are lists of floats, interleaved frame by frame; bytes are lists of ints. Every name is snake_case, options
and the dicts the library returns use snake_case keys, and every fixed set of values is a y-- enum: `Audio.Format`,
`Audio.WaveformType`, `Audio.NoiseType`, `Audio.PanMode`, `Audio.AttenuationModel`, `Audio.Positioning`,
`Audio.NodeState`, `Audio.Backend`, `Audio.DeviceType`, `Audio.DeviceState`, `Audio.Encoding`,
`Audio.ResampleAlgorithm`, `Audio.ChannelMixMode`, and for WAV files `Audio.WavFormat`, `Audio.Container`,
`Audio.MetadataType`, `Audio.InfoKey`, `Audio.LoopType`, `Audio.ChunkLocation`, `Audio.AcidFlag`. Flags that combine
(`Audio.SoundFlag`) are passed as extra arguments: `Audio.Sound(engine, "a.ogg", None, Audio.SoundFlag.STREAM,
Audio.SoundFlag.LOOPING)`.

Every options dict is also given by name in a strict file: `Audio.Engine(%no_device = true, %channels = 2, %sample_rate = 48000)` is `Audio.Engine({"no_device": true, "channels": 2, "sample_rate": 48000})`.

- **Engine:** mixes and spatializes sounds; plays to the default device, or runs without one (`no_device`) so a
  program can pull mixed frames with `read_pcm_frames`. Listeners, master volume, time.
- **Sound** from a file or any DataSource: volume, pan, pitch, 3D position, direction, velocity, cones, attenuation,
  doppler, fades, scheduled start and stop, looping, seeking, end callbacks. **SoundGroup** for shared controls.
- **Node graph:** every sound, group and effect is a node; attach outputs to inputs. Effects: splitter, biquad,
  low-, high- and band-pass, notch, peak, low and high shelf, delay.
- **Data sources:** Decoder (WAV, FLAC, MP3, Ogg Vorbis, from a path or bytes), AudioBuffer (samples in memory),
  Waveform (a `WaveformType`), Noise (a `NoiseType`), PulseWave. Ranges, loop points,
  chaining for gapless playback.
- **Device:** low-level playback, capture, duplex and loopback with queues: `write` samples for playback, `read`
  captured samples, watch under- and overruns. **Context** lists backends and devices.
- **DSP without a device:** Biquad, Lpf, Hpf, Bpf, Notch, Peak, Loshelf, Hishelf, Delay, Gainer, Panner, Fader,
  Spatializer, Resampler, ChannelConverter, DataConverter. Each processes a list of samples and keeps its state
  between calls, so a signal can be processed in pieces.
- **WAV in detail:** `Wav` reads every container (RIFF, RIFX, Wave64, RF64, AIFF) and format (PCM, IEEE float,
  A-law, mu-law, MS and IMA ADPCM) dr_wav reads, as floats, 16- or 32-bit ints or raw bytes, plus every metadata
  chunk (cue points, sampler loops, instrument, ACID, broadcast extension, labels, notes, regions, info texts,
  unknown chunks). `WavWriter` writes RIFF, Wave64 and RF64 files or bytes in memory, with metadata.
  `Encoder` is the simple WAV writer.

```ymm
import Audio

define function main(): {
    let e = Audio.Engine()
    let s = Audio.Sound(e, "music.ogg", None, Audio.SoundFlag.STREAM)
    s.set_volume(0.5)
    s.start()
    while s.is_playing() do: { Audio.poll() }
}
```

Inspecting PCM without any device:

```ymm
import Audio

define function main(): {
    let w = Audio.Wav("voice.wav")
    println(w.get_channels(), w.get_sample_rate(), w.get_format(), w.get_metadata())
    let samples = w.read_pcm_frames_f32(w.get_length_in_pcm_frames())
    let quiet = Audio.Lpf(w.get_channels(), w.get_sample_rate(), 1000.0, 4).process_pcm_frames(samples)
    let out = Audio.WavWriter("voice-lpf.wav", {"channels": w.get_channels(), "sample_rate": w.get_sample_rate(), "bits_per_sample": 24})
    out.write_pcm_frames(quiet)
}
```

## How it runs

- miniaudio mixes on its own audio thread. y-- code never runs there: an end callback is queued and runs when the
  program calls `Audio.poll()`. A Device moves samples through queues that `write` fills and `read` empties.
- Errors from miniaudio become y-- errors: a missing file is a `FileNotFoundError`, a bad argument a `ValueError`,
  anything else an `IOError`. Options are dicts; an unknown option key is an error, not ignored.
- Whole-file decoding and the size of a WAV file belong to their classes: `Decoder.decode_file`,
  `Decoder.decode_memory`, `WavWriter.target_write_size_bytes`; backend queries to `Context.get_enabled_backends` and
  `Context.get_backend_name`. Only `poll`, the version strings, the volume and sample-layout helpers stay on the module.
- Method names are miniaudio's without the object prefix: `ma_sound_set_pitch` is `Sound.set_pitch`.

## Building and testing

With `y---lang` and `y-lib-kit` next to this folder: `bash ../y-lib-kit/libtest.sh . ../y---lang` builds the
library, runs `tests/` on the VM, from `.ymc` and as a native executable, and writes `docs/` (`audio.txt`,
`audio.man`, `audio.json`). The tests use the engine without a device and the `null` backend, so they need no
sound card. They also pass under AddressSanitizer.

## Not covered

- The resource manager's low-level API, the virtual file system, job queues and miniaudio's threading primitives:
  they are the machinery under `Sound` and `Decoder`, which use them.
- Custom backends, custom decoders and custom nodes written in y--: these run on the audio thread.
- dr_wav's per-format conversion helpers (`ma_dr_wav_s24_to_f32` and the like): `to_integer_samples`,
  `from_integer_samples` and the readers cover them.
- Not run here: playback on real hardware, async loading, Ogg Vorbis decoding (no Ogg file in the tests).

## Code of other projects

The library contains these single-file libraries on every system. Their copies are in `third_party/`. Each file ends with its licence and offers a choice of two: public domain (Unlicense) or MIT No Attribution for miniaudio and dr_wav, public domain (Unlicense) or MIT for stb_vorbis.

- [miniaudio](https://github.com/mackron/miniaudio) (`third_party/miniaudio.h`).
- dr_wav by David Reid, from [dr_libs](https://github.com/mackron/dr_libs), with the names prefixed `ma_` (`third_party/ma_dr_wav.h`).
- [stb_vorbis](https://github.com/nothings/stb) (`third_party/stb_vorbis.c`).
