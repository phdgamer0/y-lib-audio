// Data sources (decoders, buffers in memory, generators), the encoder, and module-level functions.
#include "core.hpp"

namespace yaudio {
template <class T> struct SourceBox : Box<T> {
	ma_data_source *source() override { return (ma_data_source *)&this->obj; }
};
struct BufferBox : SourceBox<ma_audio_buffer> {};

static ma_data_source *src(Args &a) {
	ma_data_source *s = selfRes(a)->source();
	if (!s)
		throw TypeError("Audio: this object is not a data source", a.line, a.col);
	return s;
}
static ma_uint32 channelsOf(Args &a, ma_data_source *s) {
	ma_format f;
	ma_uint32 ch = 0, sr = 0;
	check(ma_data_source_get_data_format(s, &f, &ch, &sr, nullptr, 0), a, "Audio.DataSource");
	return ch ? ch : 1;
}
static ma_uint32 channelsArg(Args &a, long long v, const std::string &fn) {
	if (v < 1 || v > MA_MAX_CHANNELS)
		throw ValueError(fn + ": channels must be from 1 to " + std::to_string(MA_MAX_CHANNELS), a.line, a.col);
	return (ma_uint32)v;
}
static ma_uint64 frameArg(Args &a, size_t i) {
	if (a.i(i) < 0)
		throw ValueError("Audio: a frame count or index must not be negative", a.line, a.col);
	return (ma_uint64)a.i(i);
}
static std::vector<ma_uint8> bytesArg(const Value &v, Args &a, const std::string &fn) {
	std::vector<ma_uint8> out;
	for (const auto &e : static_cast<ListObject *>(v.ref.get())->elements) {
		if (e.type != ValueType::INT || e.asInt() < 0 || e.asInt() > 255)
			throw ValueError(fn + ": bytes are ints from 0 to 255", a.line, a.col);
		out.push_back((ma_uint8)e.asInt());
	}
	return out;
}
static const EnumTable<ma_waveform_type> WAVES{{"sine", ma_waveform_type_sine}, {"square", ma_waveform_type_square}, {"triangle", ma_waveform_type_triangle}, {"sawtooth", ma_waveform_type_sawtooth}};
static const EnumTable<ma_noise_type> NOISES{{"white", ma_noise_type_white}, {"pink", ma_noise_type_pink}, {"brownian", ma_noise_type_brownian}};
static const EnumTable<ma_encoding_format> ENCODINGS{{"unknown", ma_encoding_format_unknown}, {"wav", ma_encoding_format_wav}, {"flac", ma_encoding_format_flac}, {"mp3", ma_encoding_format_mp3}, {"vorbis", ma_encoding_format_vorbis}};

// a decoder over bytes kept by the decoder itself
struct DecoderBox : SourceBox<ma_decoder> {
	std::vector<ma_uint8> bytes;
};
static ma_decoder_config decoderConfig(Opts &o, Args &a) {
	ma_decoder_config c = ma_decoder_config_init(ma_format_f32, 0, 0);
	if (o.has("channels"))
		c.channels = channelsArg(a, o.i("channels", 0), o.fn);
	c.sampleRate = (ma_uint32)o.i("sample_rate", 0);
	c.encodingFormat = enumOf(o.i("encoding", ma_encoding_format_unknown), ENCODINGS, a, o.fn, "encoding");
	o.done("channels, sample_rate, encoding");
	return c;
}
static Value decoded(const float *p, ma_uint64 frames, ma_uint32 channels, ma_uint32 rate) {
	return dictOf({{"samples", samplesValue(p, (size_t)(frames * channels))}, {"frames", Value::Int((long long)frames)}, {"channels", Value::Int(channels)}, {"sample_rate", Value::Int(rate)}});
}

void registerSources(Module &m) {
	defEnum(m, "WaveformType", "The shape of a Waveform.", WAVES);
	defEnum(m, "NoiseType", "The colour of a Noise.", NOISES);
	defEnum(m, "Encoding", "A file format a Decoder reads. UNKNOWN detects it from the data.", ENCODINGS);
	Class &D = m.cls("DataSource", "Anything that produces samples: Decoder, AudioBuffer, Waveform, Noise, PulseWave. Read it directly, play it with a Sound, or chain sources for gapless playback.");
	sourceClass = &D;
	D.resource(releaseRes);
	D.method("read_pcm_frames", {{"frames", "int"}}, "list[float]", "The next frames as interleaved samples (fewer at the end).", [](Args &a) {
		ma_data_source *s = src(a);
		ma_uint32 ch = channelsOf(a, s);
		ma_uint64 n = frameArg(a, 0), got = 0;
		std::vector<float> buf((size_t)(n * ch));
		check(ma_data_source_read_pcm_frames(s, buf.data(), n, &got), a, "Audio.DataSource.read_pcm_frames");
		return samplesValue(buf.data(), (size_t)(got * ch));
	});
	D.method("seek_to_pcm_frame", {{"frame", "int"}}, "None", "Move to a frame.", [](Args &a) { check(ma_data_source_seek_to_pcm_frame(src(a), frameArg(a, 0)), a, "Audio.DataSource.seek_to_pcm_frame"); return Value::None(); });
	D.method("seek_pcm_frames", {{"frames", "int"}}, "int", "Skip forward; returns how many frames were skipped.", [](Args &a) {
		ma_uint64 done = 0;
		check(ma_data_source_seek_pcm_frames(src(a), frameArg(a, 0), &done), a, "Audio.DataSource.seek_pcm_frames");
		return Value::Int((long long)done);
	});
	D.method("seek_to_second", {{"seconds", "float"}}, "None", "Move to a time.", [](Args &a) {
		if (a.f(0) < 0) throw ValueError("Audio.DataSource.seek_to_second: seconds must not be negative", a.line, a.col);
		check(ma_data_source_seek_to_second(src(a), (float)a.f(0)), a, "Audio.DataSource.seek_to_second");
		return Value::None();
	});
	D.method("seek_seconds", {{"seconds", "float"}}, "float", "Skip forward by a time; returns the time skipped.", [](Args &a) {
		if (a.f(0) < 0) throw ValueError("Audio.DataSource.seek_seconds: seconds must not be negative", a.line, a.col);
		float done = 0;
		check(ma_data_source_seek_seconds(src(a), (float)a.f(0), &done), a, "Audio.DataSource.seek_seconds");
		return Value::Float(done);
	});
	D.method("get_cursor_in_pcm_frames", {}, "int", "The reading position in frames.", [](Args &a) {
		ma_uint64 c = 0;
		check(ma_data_source_get_cursor_in_pcm_frames(src(a), &c), a, "Audio.DataSource.get_cursor_in_pcm_frames");
		return Value::Int((long long)c);
	});
	D.method("get_cursor_in_seconds", {}, "float", "The reading position in seconds.", [](Args &a) {
		float c = 0;
		check(ma_data_source_get_cursor_in_seconds(src(a), &c), a, "Audio.DataSource.get_cursor_in_seconds");
		return Value::Float(c);
	});
	D.method("get_length_in_pcm_frames", {}, "int", "Length in frames; -1 when it has none (a generator) or it is unknown.", [](Args &a) {
		ma_uint64 c = 0;
		ma_result r = ma_data_source_get_length_in_pcm_frames(src(a), &c);
		if (r == MA_NOT_IMPLEMENTED)
			return Value::Int(-1);
		check(r, a, "Audio.DataSource.get_length_in_pcm_frames");
		return Value::Int((long long)c);
	});
	D.method("get_length_in_seconds", {}, "float", "Length in seconds; -1 when unknown.", [](Args &a) {
		float c = 0;
		ma_result r = ma_data_source_get_length_in_seconds(src(a), &c);
		if (r == MA_NOT_IMPLEMENTED)
			return Value::Float(-1);
		check(r, a, "Audio.DataSource.get_length_in_seconds");
		return Value::Float(c);
	});
	D.method("get_data_format", {}, "dict[str, int]", "{\"format\", \"channels\", \"sample_rate\"}.", [](Args &a) {
		ma_format f;
		ma_uint32 ch = 0, sr = 0;
		check(ma_data_source_get_data_format(src(a), &f, &ch, &sr, nullptr, 0), a, "Audio.DataSource.get_data_format");
		return dictOf({{"format", enumValue(f)}, {"channels", Value::Int(ch)}, {"sample_rate", Value::Int(sr)}});
	});
	D.method("set_looping", {{"enabled", "bool"}}, "None", "Start again at the end (of the range, or at the loop point).", [](Args &a) { check(ma_data_source_set_looping(src(a), a.b(0)), a, "Audio.DataSource.set_looping"); return Value::None(); });
	D.method("is_looping", {}, "bool", "True when looping.", [](Args &a) { return Value::Bool(ma_data_source_is_looping(src(a))); });
	D.method("set_range_in_pcm_frames", {{"begin", "int"}, {"end", "int"}}, "None", "Play only the frames from begin to end.", [](Args &a) {
		if (a.i(1) < a.i(0)) throw ValueError("Audio.DataSource.set_range_in_pcm_frames: end is before begin", a.line, a.col);
		check(ma_data_source_set_range_in_pcm_frames(src(a), frameArg(a, 0), frameArg(a, 1)), a, "Audio.DataSource.set_range_in_pcm_frames");
		return Value::None();
	});
	D.method("get_range_in_pcm_frames", {}, "list[int]", "The range as [begin, end].", [](Args &a) {
		ma_uint64 b = 0, e = 0;
		ma_data_source_get_range_in_pcm_frames(src(a), &b, &e);
		return Value::List({Value::Int((long long)b), Value::Int(e == ~(ma_uint64)0 ? -1 : (long long)e)});
	});
	D.method("set_loop_point_in_pcm_frames", {{"begin", "int"}, {"end", "int"}}, "None", "When looping, jump from end back to begin (inside the range).", [](Args &a) {
		if (a.i(1) < a.i(0)) throw ValueError("Audio.DataSource.set_loop_point_in_pcm_frames: end is before begin", a.line, a.col);
		check(ma_data_source_set_loop_point_in_pcm_frames(src(a), frameArg(a, 0), frameArg(a, 1)), a, "Audio.DataSource.set_loop_point_in_pcm_frames");
		return Value::None();
	});
	D.method("get_loop_point_in_pcm_frames", {}, "list[int]", "The loop point as [begin, end].", [](Args &a) {
		ma_uint64 b = 0, e = 0;
		ma_data_source_get_loop_point_in_pcm_frames(src(a), &b, &e);
		return Value::List({Value::Int((long long)b), Value::Int(e == ~(ma_uint64)0 ? -1 : (long long)e)});
	});
	D.method("set_next", {{"next", "DataSource | None"}}, "None", "After this source ends, continue with another (gapless). The next source has to have the same format.", [](Args &a) {
		ResP me = selfRes(a);
		if (!a.has(0)) {
			check(ma_data_source_set_next(me->source(), nullptr), a, "Audio.DataSource.set_next");
			return Value::None();
		}
		ResP nx = resOf(a.v(0), *sourceClass, a.line, a.col);
		if (nx == me)
			throw ValueError("Audio.DataSource.set_next: a source cannot follow itself; use set_looping", a.line, a.col);
		check(ma_data_source_set_next(me->source(), nx->source()), a, "Audio.DataSource.set_next");
		me->deps.push_back(nx);
		return Value::None();
	});

	// ---------------------------------------------------------------------------------------- decoder
	Class &Dec = m.cls("Decoder", "Reads a WAV, FLAC, MP3 or Ogg Vorbis file (or its bytes) as float samples, converted to the channels and sample rate asked for.");
	Dec.inherits(D);
	Dec.ctor({{"input", "str | list[int]"}, {"options?", "dict"}, {"%channels", "int"}, {"%sample_rate", "int"}, {"%encoding", "Encoding"}}, "input is a path, or the bytes of a file. options: \"channels\", \"sample_rate\" (default: those of the file), \"encoding\" (an Encoding member: WAV, FLAC, MP3 or VORBIS skips format detection).", [](Args &a) -> void * {
		Opts o(a, 1, "Audio.Decoder");
		ma_decoder_config c = decoderConfig(o, a);
		auto b = std::make_shared<DecoderBox>();
		if (a.v(0).type == ValueType::STRING)
			check(ma_decoder_init_file(a.s(0).c_str(), &c, &b->obj), a, "Audio.Decoder");
		else {
			b->bytes = bytesArg(a.v(0), a, "Audio.Decoder");
			check(ma_decoder_init_memory(b->bytes.data(), b->bytes.size(), &c, &b->obj), a, "Audio.Decoder");
		}
		b->live = true;
		b->fin = [](ma_decoder *d) { ma_decoder_uninit(d); };
		return new ResP(b);
	});
	Dec.method("get_available_frames", {}, "int", "Frames left to read.", [](Args &a) {
		ma_uint64 n = 0;
		check(ma_decoder_get_available_frames(self<ma_decoder>(a), &n), a, "Audio.Decoder.get_available_frames");
		return Value::Int((long long)n);
	});
	Dec.staticFn("decode_file", {{"path", "str"}, {"options?", "dict"}, {"%channels", "int"}, {"%sample_rate", "int"}, {"%encoding", "Encoding"}}, "dict[str, list[float] | int]", "Decode a whole file: {\"samples\", \"frames\", \"channels\", \"sample_rate\"}. options as for Decoder.", [](Args &a) {
		Opts o(a, 1, "Audio.Decoder.decode_file");
		ma_decoder_config c = decoderConfig(o, a);
		ma_uint64 frames = 0;
		void *pcm = nullptr;
		check(ma_decode_file(a.s(0).c_str(), &c, &frames, &pcm), a, "Audio.Decoder.decode_file");
		Value v = decoded((const float *)pcm, frames, c.channels, c.sampleRate);
		ma_free(pcm, nullptr);
		return v;
	});
	Dec.staticFn("decode_memory", {{"bytes", "list[int]"}, {"options?", "dict"}, {"%channels", "int"}, {"%sample_rate", "int"}, {"%encoding", "Encoding"}}, "dict[str, list[float] | int]", "Decode the bytes of a whole file. Same result as decode_file.", [](Args &a) {
		std::vector<ma_uint8> bytes = bytesArg(a.v(0), a, "Audio.Decoder.decode_memory");
		Opts o(a, 1, "Audio.Decoder.decode_memory");
		ma_decoder_config c = decoderConfig(o, a);
		ma_uint64 frames = 0;
		void *pcm = nullptr;
		check(ma_decode_memory(bytes.data(), bytes.size(), &c, &frames, &pcm), a, "Audio.Decoder.decode_memory");
		Value v = decoded((const float *)pcm, frames, c.channels, c.sampleRate);
		ma_free(pcm, nullptr);
		return v;
	});

	// ---------------------------------------------------------------------------------------- buffer in memory
	Class &B = m.cls("AudioBuffer", "Samples held in memory, readable and playable like a file. Its samples can be read back and changed.");
	B.inherits(D);
	B.ctor({{"samples", "list[float]"}, {"channels", "int"}, {"sample_rate?", "int"}}, "A buffer holding a copy of interleaved samples (sample_rate default 48000).", [](Args &a) -> void * {
		ma_uint32 ch = channelsArg(a, a.i(1), "Audio.AudioBuffer");
		std::vector<float> s = samplesOf(a.v(0), a, "Audio.AudioBuffer");
		if (s.size() % ch)
			throw ValueError("Audio.AudioBuffer: the number of samples (" + std::to_string(s.size()) + ") is not a multiple of the channels (" + std::to_string(ch) + ")", a.line, a.col);
		ma_audio_buffer_config c = ma_audio_buffer_config_init(ma_format_f32, ch, s.size() / ch, s.data(), nullptr);
		c.sampleRate = a.has(2) ? (ma_uint32)a.i(2) : 48000;
		auto b = std::make_shared<BufferBox>();
		check(ma_audio_buffer_init_copy(&c, &b->obj), a, "Audio.AudioBuffer");
		b->live = true;
		b->fin = ma_audio_buffer_uninit;
		return new ResP(b);
	});
	B.method("at_end", {}, "bool", "True when everything was read.", [](Args &a) { return Value::Bool(ma_audio_buffer_at_end(self<ma_audio_buffer>(a))); });
	B.method("get_available_frames", {}, "int", "Frames left to read.", [](Args &a) {
		ma_uint64 n = 0;
		check(ma_audio_buffer_get_available_frames(self<ma_audio_buffer>(a), &n), a, "Audio.AudioBuffer.get_available_frames");
		return Value::Int((long long)n);
	});
	B.method("get_samples", {}, "list[float]", "All the samples in the buffer, whatever the reading position.", [](Args &a) {
		ma_audio_buffer *b = self<ma_audio_buffer>(a);
		return samplesValue((const float *)b->ref.pData, (size_t)(b->ref.sizeInFrames * b->ref.channels));
	});
	B.method("set_samples", {{"samples", "list[float]"}, {"first_frame?", "int"}}, "None", "Overwrite samples in place, from a frame on (default 0). The buffer does not grow.", [](Args &a) {
		ma_audio_buffer *b = self<ma_audio_buffer>(a);
		std::vector<float> s = samplesOf(a.v(0), a, "Audio.AudioBuffer.set_samples");
		ma_uint64 first = a.has(1) ? frameArg(a, 1) : 0, total = b->ref.sizeInFrames * b->ref.channels;
		if (first * b->ref.channels + s.size() > total)
			throw IndexError("Audio.AudioBuffer.set_samples: the samples do not fit (the buffer has " + std::to_string(b->ref.sizeInFrames) + " frames)", a.line, a.col);
		std::copy(s.begin(), s.end(), static_cast<float *>(const_cast<void *>(b->ref.pData)) + first * b->ref.channels);
		return Value::None();
	});

	// ---------------------------------------------------------------------------------------- generators
	Class &W = m.cls("Waveform", "An endless sine, square, triangle or sawtooth wave.");
	W.inherits(D);
	W.ctor({{"type", "WaveformType"}, {"amplitude", "float"}, {"frequency", "float"}, {"options?", "dict"}, {"%channels", "int"}, {"%sample_rate", "int"}}, "type: a WaveformType member; frequency in Hz. options: \"channels\" (default 2), \"sample_rate\" (default 48000).", [](Args &a) -> void * {
		Opts o(a, 3, "Audio.Waveform");
		ma_uint32 ch = channelsArg(a, o.i("channels", 2), "Audio.Waveform"), sr = (ma_uint32)o.i("sample_rate", 48000);
		o.done("channels, sample_rate");
		ma_waveform_config c = ma_waveform_config_init(ma_format_f32, ch, sr, enumOf(a.i(0), WAVES, a, "Audio.Waveform", "wave type"), a.f(1), a.f(2));
		auto b = std::make_shared<SourceBox<ma_waveform>>();
		check(ma_waveform_init(&c, &b->obj), a, "Audio.Waveform");
		b->live = true;
		b->fin = ma_waveform_uninit;
		return new ResP(b);
	});
	W.method("set_amplitude", {{"amplitude", "float"}}, "None", "Peak level.", [](Args &a) { check(ma_waveform_set_amplitude(self<ma_waveform>(a), a.f(0)), a, "Audio.Waveform.set_amplitude"); return Value::None(); });
	W.method("set_frequency", {{"frequency", "float"}}, "None", "Frequency in Hz.", [](Args &a) { check(ma_waveform_set_frequency(self<ma_waveform>(a), a.f(0)), a, "Audio.Waveform.set_frequency"); return Value::None(); });
	W.method("set_type", {{"type", "WaveformType"}}, "None", "A WaveformType member.", [](Args &a) { check(ma_waveform_set_type(self<ma_waveform>(a), enumOf(a.i(0), WAVES, a, "Audio.Waveform.set_type", "wave type")), a, "Audio.Waveform.set_type"); return Value::None(); });
	W.method("set_sample_rate", {{"rate", "int"}}, "None", "Sample rate.", [](Args &a) { check(ma_waveform_set_sample_rate(self<ma_waveform>(a), (ma_uint32)a.i(0)), a, "Audio.Waveform.set_sample_rate"); return Value::None(); });

	Class &No = m.cls("Noise", "Endless white, pink or brownian noise.");
	No.inherits(D);
	No.ctor({{"type", "NoiseType"}, {"amplitude", "float"}, {"options?", "dict"}, {"%channels", "int"}, {"%seed", "int"}}, "type: a NoiseType member. options: \"channels\" (default 2), \"seed\" (default 0: the same noise every time).", [](Args &a) -> void * {
		Opts o(a, 2, "Audio.Noise");
		ma_uint32 ch = channelsArg(a, o.i("channels", 2), "Audio.Noise");
		ma_int32 seed = (ma_int32)o.i("seed", 0);
		o.done("channels, seed");
		ma_noise_config c = ma_noise_config_init(ma_format_f32, ch, enumOf(a.i(0), NOISES, a, "Audio.Noise", "noise type"), seed, a.f(1));
		auto b = std::make_shared<SourceBox<ma_noise>>();
		check(ma_noise_init(&c, nullptr, &b->obj), a, "Audio.Noise");
		b->live = true;
		b->fin = [](ma_noise *n) { ma_noise_uninit(n, nullptr); };
		return new ResP(b);
	});
	No.method("set_amplitude", {{"amplitude", "float"}}, "None", "Peak level.", [](Args &a) { check(ma_noise_set_amplitude(self<ma_noise>(a), a.f(0)), a, "Audio.Noise.set_amplitude"); return Value::None(); });
	No.method("set_seed", {{"seed", "int"}}, "None", "Start a new noise sequence.", [](Args &a) { check(ma_noise_set_seed(self<ma_noise>(a), (ma_int32)a.i(0)), a, "Audio.Noise.set_seed"); return Value::None(); });
	No.method("set_type", {{"type", "NoiseType"}}, "None", "A NoiseType member.", [](Args &a) { check(ma_noise_set_type(self<ma_noise>(a), enumOf(a.i(0), NOISES, a, "Audio.Noise.set_type", "noise type")), a, "Audio.Noise.set_type"); return Value::None(); });

	Class &P = m.cls("PulseWave", "An endless pulse wave: a square wave whose high part lasts a chosen share of each period.");
	P.inherits(D);
	P.ctor({{"duty_cycle", "float"}, {"amplitude", "float"}, {"frequency", "float"}, {"options?", "dict"}, {"%channels", "int"}, {"%sample_rate", "int"}}, "duty_cycle from 0 to 1 (0.5 is a square wave). options: \"channels\" (default 2), \"sample_rate\" (default 48000).", [](Args &a) -> void * {
		Opts o(a, 3, "Audio.PulseWave");
		ma_uint32 ch = channelsArg(a, o.i("channels", 2), "Audio.PulseWave"), sr = (ma_uint32)o.i("sample_rate", 48000);
		o.done("channels, sample_rate");
		if (a.f(0) < 0 || a.f(0) > 1)
			throw ValueError("Audio.PulseWave: duty_cycle must be from 0 to 1", a.line, a.col);
		ma_pulsewave_config c = ma_pulsewave_config_init(ma_format_f32, ch, sr, a.f(0), a.f(1), a.f(2));
		auto b = std::make_shared<SourceBox<ma_pulsewave>>();
		check(ma_pulsewave_init(&c, &b->obj), a, "Audio.PulseWave");
		b->live = true;
		b->fin = ma_pulsewave_uninit;
		return new ResP(b);
	});
	P.method("set_amplitude", {{"amplitude", "float"}}, "None", "Peak level.", [](Args &a) { check(ma_pulsewave_set_amplitude(self<ma_pulsewave>(a), a.f(0)), a, "Audio.PulseWave.set_amplitude"); return Value::None(); });
	P.method("set_frequency", {{"frequency", "float"}}, "None", "Frequency in Hz.", [](Args &a) { check(ma_pulsewave_set_frequency(self<ma_pulsewave>(a), a.f(0)), a, "Audio.PulseWave.set_frequency"); return Value::None(); });
	P.method("set_duty_cycle", {{"duty_cycle", "float"}}, "None", "Share of each period that is high, 0 to 1.", [](Args &a) {
		if (a.f(0) < 0 || a.f(0) > 1) throw ValueError("Audio.PulseWave.set_duty_cycle: duty_cycle must be from 0 to 1", a.line, a.col);
		check(ma_pulsewave_set_duty_cycle(self<ma_pulsewave>(a), a.f(0)), a, "Audio.PulseWave.set_duty_cycle");
		return Value::None();
	});
	P.method("set_sample_rate", {{"rate", "int"}}, "None", "Sample rate.", [](Args &a) { check(ma_pulsewave_set_sample_rate(self<ma_pulsewave>(a), (ma_uint32)a.i(0)), a, "Audio.PulseWave.set_sample_rate"); return Value::None(); });

	// ---------------------------------------------------------------------------------------- encoder
	Class &En = m.cls("Encoder", "Writes samples to a WAV file. The file is finished when the encoder goes (or on close()).");
	En.resource(releaseRes);
	En.ctor({{"path", "str"}, {"options?", "dict"}, {"%channels", "int"}, {"%sample_rate", "int"}, {"%format", "Format"}}, "options: \"channels\", \"sample_rate\" (both required), \"format\": how samples are stored, a Format member (S16 is the default; U8, S24, S32 or F32).", [](Args &a) -> void * {
		Opts o(a, 1, "Audio.Encoder");
		if (!o.has("channels") || !o.has("sample_rate"))
			throw ValueError("Audio.Encoder: give \"channels\" and \"sample_rate\"", a.line, a.col);
		ma_uint32 ch = channelsArg(a, o.i("channels", 0), "Audio.Encoder"), sr = (ma_uint32)o.i("sample_rate", 0);
		ma_format f = formatOf(o.i("format", ma_format_s16), a, "Audio.Encoder");
		o.done("channels, sample_rate, format");
		ma_encoder_config c = ma_encoder_config_init(ma_encoding_format_wav, f, ch, sr);
		auto b = std::make_shared<Box<ma_encoder>>();
		check(ma_encoder_init_file(a.s(0).c_str(), &c, &b->obj), a, "Audio.Encoder");
		b->live = true;
		b->fin = ma_encoder_uninit;
		return new ResP(b);
	});
	En.method("write_pcm_frames", {{"samples", "list[float]"}}, "int", "Append interleaved float samples (from -1 to 1); returns the frames written.", [](Args &a) {
		ma_encoder *e = self<ma_encoder>(a);
		std::vector<float> s = samplesOf(a.v(0), a, "Audio.Encoder.write_pcm_frames");
		ma_uint32 ch = e->config.channels;
		if (s.size() % ch)
			throw ValueError("Audio.Encoder.write_pcm_frames: the number of samples is not a multiple of the channels (" + std::to_string(ch) + ")", a.line, a.col);
		std::vector<ma_uint8> out(s.size() * ma_get_bytes_per_sample(e->config.format));
		ma_pcm_convert(out.data(), e->config.format, s.data(), ma_format_f32, s.size(), ma_dither_mode_none);
		ma_uint64 written = 0;
		check(ma_encoder_write_pcm_frames(e, out.data(), s.size() / ch, &written), a, "Audio.Encoder.write_pcm_frames");
		return Value::Int((long long)written);
	});

	// ---------------------------------------------------------------------------------------- functions
	m.fn("poll", {}, "int", "Run the end callbacks of the sounds that finished (Sound.set_end_callback); returns how many ran. Call it in the program's loop.", [](Args &) { return Value::Int(pollEnds()); });
	m.fn("version_string", {}, "str", "The version of miniaudio.", [](Args &) { return Value::String(ma_version_string()); });
	m.fn("volume_linear_to_db", {{"factor", "float"}}, "float", "A volume factor in decibels.", [](Args &a) { return Value::Float(ma_volume_linear_to_db((float)a.f(0))); });
	m.fn("volume_db_to_linear", {{"db", "float"}}, "float", "Decibels as a volume factor.", [](Args &a) { return Value::Float(ma_volume_db_to_linear((float)a.f(0))); });
	m.fn("interleave", {{"channels", "list[list[float]]"}}, "list[float]", "One list per channel -> one list, frame by frame.", [](Args &a) {
		const auto &chs = static_cast<ListObject *>(a.v(0).ref.get())->elements;
		std::vector<std::vector<float>> c;
		for (const auto &e : chs)
			c.push_back(samplesOf(e, a, "Audio.interleave"));
		size_t frames = c.empty() ? 0 : c[0].size();
		for (const auto &x : c)
			if (x.size() != frames)
				throw ValueError("Audio.interleave: every channel must have the same number of samples", a.line, a.col);
		std::vector<float> out;
		out.reserve(frames * c.size());
		for (size_t f = 0; f < frames; f++)
			for (const auto &x : c)
				out.push_back(x[f]);
		return samplesValue(out.data(), out.size());
	});
	m.fn("deinterleave", {{"samples", "list[float]"}, {"channels", "int"}}, "list[list[float]]", "Interleaved samples -> one list per channel.", [](Args &a) {
		ma_uint32 ch = channelsArg(a, a.i(1), "Audio.deinterleave");
		std::vector<float> s = samplesOf(a.v(0), a, "Audio.deinterleave");
		if (s.size() % ch)
			throw ValueError("Audio.deinterleave: the number of samples is not a multiple of the channels", a.line, a.col);
		std::vector<Value> out;
		for (ma_uint32 c = 0; c < ch; c++) {
			std::vector<float> x;
			for (size_t i = c; i < s.size(); i += ch)
				x.push_back(s[i]);
			out.push_back(samplesValue(x.data(), x.size()));
		}
		return Value::List(out);
	});
	m.fn("to_integer_samples", {{"samples", "list[float]"}, {"format", "Format"}}, "list[int]", "Float samples as integers of a format: Format.S16 (-32768 to 32767), S32, S24 (stored as -8388608 to 8388607) or U8 (0 to 255).", [](Args &a) {
		std::vector<float> s = samplesOf(a.v(0), a, "Audio.to_integer_samples");
		ma_format mf = formatOf(a.i(1), a, "Audio.to_integer_samples");
		std::vector<Value> out;
		out.reserve(s.size());
		if (mf != ma_format_f32) {
			std::vector<ma_uint8> raw(s.size() * ma_get_bytes_per_sample(mf));
			ma_pcm_convert(raw.data(), mf, s.data(), ma_format_f32, s.size(), ma_dither_mode_none);
			for (size_t i = 0; i < s.size(); i++) {
				if (mf == ma_format_s16) out.push_back(Value::Int(((ma_int16 *)raw.data())[i]));
				else if (mf == ma_format_s32) out.push_back(Value::Int(((ma_int32 *)raw.data())[i]));
				else if (mf == ma_format_u8) out.push_back(Value::Int(raw[i]));
				else {
					ma_uint8 *p = raw.data() + i * 3;
					ma_int32 v = (ma_int32)((ma_uint32)p[0] | ((ma_uint32)p[1] << 8) | ((ma_uint32)p[2] << 16));
					out.push_back(Value::Int(v & 0x800000 ? v - 0x1000000 : v));
				}
			}
			return Value::List(out);
		}
		throw ValueError("Audio.to_integer_samples: format must be Format.S16, S24, S32 or U8", a.line, a.col);
	});
	m.fn("from_integer_samples", {{"samples", "list[int]"}, {"format", "Format"}}, "list[float]", "Integer samples of a format back to floats from -1 to 1.", [](Args &a) {
		ma_format mf = formatOf(a.i(1), a, "Audio.from_integer_samples");
		if (mf == ma_format_f32)
			throw ValueError("Audio.from_integer_samples: format must be Format.S16, S24, S32 or U8", a.line, a.col);
		const auto &e = static_cast<ListObject *>(a.v(0).ref.get())->elements;
		std::vector<ma_uint8> raw(e.size() * ma_get_bytes_per_sample(mf));
		for (size_t i = 0; i < e.size(); i++) {
			long long v = e[i].asInt();
			if (mf == ma_format_s16) ((ma_int16 *)raw.data())[i] = (ma_int16)std::max(-32768LL, std::min(32767LL, v));
			else if (mf == ma_format_s32) ((ma_int32 *)raw.data())[i] = (ma_int32)std::max(-2147483648LL, std::min(2147483647LL, v));
			else if (mf == ma_format_u8) raw[i] = (ma_uint8)std::max(0LL, std::min(255LL, v));
			else {
				ma_int32 x = (ma_int32)std::max(-8388608LL, std::min(8388607LL, v));
				raw[i * 3] = (ma_uint8)(x & 0xFF);
				raw[i * 3 + 1] = (ma_uint8)((x >> 8) & 0xFF);
				raw[i * 3 + 2] = (ma_uint8)((x >> 16) & 0xFF);
			}
		}
		std::vector<float> out(e.size());
		ma_pcm_convert(out.data(), ma_format_f32, raw.data(), mf, e.size(), ma_dither_mode_none);
		return samplesValue(out.data(), out.size());
	});
}
} // namespace yaudio
