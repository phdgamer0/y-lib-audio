// Processors that work on lists of samples: filters, delay, gain, pan, fade, 3D spatialization, resampling and
// channel conversion. Each keeps its state between calls, so a long signal can go through in pieces.
#include "core.hpp"

namespace yaudio {
template <class T> struct ProcBox : Box<T> {
	ma_uint32 chIn = 1, chOut = 1, rate = 48000;
};
template <class T> ProcBox<T> *proc(Args &a) {
	auto *b = dynamic_cast<ProcBox<T> *>(selfRes(a).get());
	if (!b)
		throw TypeError("Audio: this object is not of the kind the call needs", a.line, a.col);
	return b;
}
static ma_uint32 chArg(Args &a, size_t i, const std::string &fn) {
	if (a.i(i) < 1 || a.i(i) > MA_MAX_CHANNELS)
		throw ValueError(fn + ": channels must be from 1 to " + std::to_string(MA_MAX_CHANNELS), a.line, a.col);
	return (ma_uint32)a.i(i);
}
static ma_uint32 rateArg(Args &a, size_t i, const std::string &fn) {
	if (a.i(i) < 1 || a.i(i) > 1000000)
		throw ValueError(fn + ": sample_rate must be from 1 to 1000000", a.line, a.col);
	return (ma_uint32)a.i(i);
}
static ma_uint32 orderArg(Args &a, size_t i, const std::string &fn) {
	long long o = a.has(i) ? a.i(i) : 2;
	if (o < 1 || o > MA_MAX_FILTER_ORDER)
		throw ValueError(fn + ": order must be from 1 to " + std::to_string(MA_MAX_FILTER_ORDER), a.line, a.col);
	return (ma_uint32)o;
}
// interleaved input with chIn channels -> frame count, checked
static std::vector<float> framesIn(Args &a, size_t i, ma_uint32 ch, const std::string &fn, ma_uint64 &frames) {
	std::vector<float> s = samplesOf(a.v(i), a, fn);
	if (s.size() % ch)
		throw ValueError(fn + ": the number of samples (" + std::to_string(s.size()) + ") is not a multiple of the channels (" + std::to_string(ch) + ")", a.line, a.col);
	frames = s.size() / ch;
	return s;
}

void registerDsp(Module &m) {
	Class &F = m.cls("Processor", "Changes a list of interleaved samples and keeps its state between calls (filters, effects, converters).");
	F.resource(releaseRes);

	// ---------------------------------------------------------------------------------------- the biquad family
#define FILTER(Cls, T, cfgT, params, doc, makeCfg, uninitCall, procCall, reinitCall)                                   \
	Class &Cls##_c = m.cls(#Cls, doc);                                                                                 \
	Cls##_c.inherits(F);                                                                                               \
	Cls##_c.ctor(params, doc, [](Args &a) -> void * {                                                                  \
		const std::string fn = "Audio." #Cls;                                                                          \
		auto b = std::make_shared<ProcBox<T>>();                                                                       \
		cfgT c = makeCfg;                                                                                              \
		check(T##_init(&c, nullptr, &b->obj), a, fn);                                                                  \
		b->chIn = b->chOut = c.channels;                                                                               \
		b->rate = a.v(1).type == ValueType::INT ? (ma_uint32)a.i(1) : 0;                                               \
		b->live = true;                                                                                                \
		b->fin = [](T *x) { uninitCall(x, nullptr); };                                                                 \
		return new ResP(b);                                                                                            \
	});                                                                                                                \
	Cls##_c.method("process_pcm_frames", {{"samples", "list[float]"}}, "list[float]", "Filter interleaved samples.", [](Args &a) { \
		const std::string fn = "Audio." #Cls ".process_pcm_frames";                                                    \
		auto *b = proc<T>(a);                                                                                          \
		ma_uint64 n = 0;                                                                                               \
		std::vector<float> in = framesIn(a, 0, b->chIn, fn, n), out(in.size());                                        \
		check(procCall(&b->obj, out.data(), in.data(), n), a, fn);                                                     \
		return samplesValue(out.data(), out.size());                                                                   \
	});
	FILTER(Biquad, ma_biquad, ma_biquad_config, (std::vector<Param>{{"channels", "int"}, {"b0", "float"}, {"b1", "float"}, {"b2", "float"}, {"a0", "float"}, {"a1", "float"}, {"a2", "float"}}), "A biquad filter from its six coefficients.",
		ma_biquad_config_init(ma_format_f32, chArg(a, 0, fn), a.f(1), a.f(2), a.f(3), a.f(4), a.f(5), a.f(6)), ma_biquad_uninit, ma_biquad_process_pcm_frames, ma_biquad_reinit)
	FILTER(Lpf, ma_lpf, ma_lpf_config, (std::vector<Param>{{"channels", "int"}, {"sample_rate", "int"}, {"cutoff", "float"}, {"order?", "int"}}), "A low-pass filter (Butterworth), order 1 to 8 (default 2).",
		ma_lpf_config_init(ma_format_f32, chArg(a, 0, fn), rateArg(a, 1, fn), a.f(2), orderArg(a, 3, fn)), ma_lpf_uninit, ma_lpf_process_pcm_frames, ma_lpf_reinit)
	FILTER(Hpf, ma_hpf, ma_hpf_config, (std::vector<Param>{{"channels", "int"}, {"sample_rate", "int"}, {"cutoff", "float"}, {"order?", "int"}}), "A high-pass filter, order 1 to 8 (default 2).",
		ma_hpf_config_init(ma_format_f32, chArg(a, 0, fn), rateArg(a, 1, fn), a.f(2), orderArg(a, 3, fn)), ma_hpf_uninit, ma_hpf_process_pcm_frames, ma_hpf_reinit)
	FILTER(Bpf, ma_bpf, ma_bpf_config, (std::vector<Param>{{"channels", "int"}, {"sample_rate", "int"}, {"cutoff", "float"}, {"order?", "int"}}), "A band-pass filter around a frequency, even order 2 to 8 (default 2).",
		ma_bpf_config_init(ma_format_f32, chArg(a, 0, fn), rateArg(a, 1, fn), a.f(2), orderArg(a, 3, fn)), ma_bpf_uninit, ma_bpf_process_pcm_frames, ma_bpf_reinit)
	FILTER(Notch, ma_notch2, ma_notch2_config, (std::vector<Param>{{"channels", "int"}, {"sample_rate", "int"}, {"q", "float"}, {"frequency", "float"}}), "A notch filter: removes one frequency.",
		ma_notch2_config_init(ma_format_f32, chArg(a, 0, fn), rateArg(a, 1, fn), a.f(2), a.f(3)), ma_notch2_uninit, ma_notch2_process_pcm_frames, ma_notch2_reinit)
	FILTER(Peak, ma_peak2, ma_peak2_config, (std::vector<Param>{{"channels", "int"}, {"sample_rate", "int"}, {"gain_db", "float"}, {"q", "float"}, {"frequency", "float"}}), "A peaking equalizer.",
		ma_peak2_config_init(ma_format_f32, chArg(a, 0, fn), rateArg(a, 1, fn), a.f(2), a.f(3), a.f(4)), ma_peak2_uninit, ma_peak2_process_pcm_frames, ma_peak2_reinit)
	FILTER(Loshelf, ma_loshelf2, ma_loshelf2_config, (std::vector<Param>{{"channels", "int"}, {"sample_rate", "int"}, {"gain_db", "float"}, {"slope", "float"}, {"frequency", "float"}}), "A low-shelf equalizer.",
		ma_loshelf2_config_init(ma_format_f32, chArg(a, 0, fn), rateArg(a, 1, fn), a.f(2), a.f(3), a.f(4)), ma_loshelf2_uninit, ma_loshelf2_process_pcm_frames, ma_loshelf2_reinit)
	FILTER(Hishelf, ma_hishelf2, ma_hishelf2_config, (std::vector<Param>{{"channels", "int"}, {"sample_rate", "int"}, {"gain_db", "float"}, {"slope", "float"}, {"frequency", "float"}}), "A high-shelf equalizer.",
		ma_hishelf2_config_init(ma_format_f32, chArg(a, 0, fn), rateArg(a, 1, fn), a.f(2), a.f(3), a.f(4)), ma_hishelf2_uninit, ma_hishelf2_process_pcm_frames, ma_hishelf2_reinit)
#undef FILTER
	Biquad_c.method("reinit", {{"b0", "float"}, {"b1", "float"}, {"b2", "float"}, {"a0", "float"}, {"a1", "float"}, {"a2", "float"}}, "None", "New coefficients; the filter's state is kept.", [](Args &a) {
		auto *b = proc<ma_biquad>(a);
		ma_biquad_config c = ma_biquad_config_init(ma_format_f32, b->chIn, a.f(0), a.f(1), a.f(2), a.f(3), a.f(4), a.f(5));
		check(ma_biquad_reinit(&c, &b->obj), a, "Audio.Biquad.reinit");
		return Value::None();
	});
	Lpf_c.method("reinit", {{"cutoff", "float"}}, "None", "New cutoff (the order stays).", [](Args &a) {
		auto *b = proc<ma_lpf>(a);
		ma_lpf_config c = ma_lpf_config_init(ma_format_f32, b->chIn, b->rate, a.f(0), b->obj.lpf1Count + 2 * b->obj.lpf2Count);
		check(ma_lpf_reinit(&c, &b->obj), a, "Audio.Lpf.reinit");
		return Value::None();
	});
	Hpf_c.method("reinit", {{"cutoff", "float"}}, "None", "New cutoff (the order stays).", [](Args &a) {
		auto *b = proc<ma_hpf>(a);
		ma_hpf_config c = ma_hpf_config_init(ma_format_f32, b->chIn, b->rate, a.f(0), b->obj.hpf1Count + 2 * b->obj.hpf2Count);
		check(ma_hpf_reinit(&c, &b->obj), a, "Audio.Hpf.reinit");
		return Value::None();
	});
	Bpf_c.method("reinit", {{"cutoff", "float"}}, "None", "New frequency (the order stays).", [](Args &a) {
		auto *b = proc<ma_bpf>(a);
		ma_bpf_config c = ma_bpf_config_init(ma_format_f32, b->chIn, b->rate, a.f(0), 2 * b->obj.bpf2Count);
		check(ma_bpf_reinit(&c, &b->obj), a, "Audio.Bpf.reinit");
		return Value::None();
	});
	Notch_c.method("reinit", {{"q", "float"}, {"frequency", "float"}}, "None", "New width and frequency.", [](Args &a) {
		auto *b = proc<ma_notch2>(a);
		ma_notch2_config c = ma_notch2_config_init(ma_format_f32, b->chIn, b->rate, a.f(0), a.f(1));
		check(ma_notch2_reinit(&c, &b->obj), a, "Audio.Notch.reinit");
		return Value::None();
	});
	Peak_c.method("reinit", {{"gain_db", "float"}, {"q", "float"}, {"frequency", "float"}}, "None", "New gain, width and frequency.", [](Args &a) {
		auto *b = proc<ma_peak2>(a);
		ma_peak2_config c = ma_peak2_config_init(ma_format_f32, b->chIn, b->rate, a.f(0), a.f(1), a.f(2));
		check(ma_peak2_reinit(&c, &b->obj), a, "Audio.Peak.reinit");
		return Value::None();
	});
	Loshelf_c.method("reinit", {{"gain_db", "float"}, {"slope", "float"}, {"frequency", "float"}}, "None", "New gain, slope and frequency.", [](Args &a) {
		auto *b = proc<ma_loshelf2>(a);
		ma_loshelf2_config c = ma_loshelf2_config_init(ma_format_f32, b->chIn, b->rate, a.f(0), a.f(1), a.f(2));
		check(ma_loshelf2_reinit(&c, &b->obj), a, "Audio.Loshelf.reinit");
		return Value::None();
	});
	Hishelf_c.method("reinit", {{"gain_db", "float"}, {"slope", "float"}, {"frequency", "float"}}, "None", "New gain, slope and frequency.", [](Args &a) {
		auto *b = proc<ma_hishelf2>(a);
		ma_hishelf2_config c = ma_hishelf2_config_init(ma_format_f32, b->chIn, b->rate, a.f(0), a.f(1), a.f(2));
		check(ma_hishelf2_reinit(&c, &b->obj), a, "Audio.Hishelf.reinit");
		return Value::None();
	});

	// ---------------------------------------------------------------------------------------- delay, gain, pan, fade
	Class &De = m.cls("Delay", "An echo on a list of samples.");
	De.inherits(F);
	De.ctor({{"channels", "int"}, {"sample_rate", "int"}, {"delay_frames", "int"}, {"decay", "float"}}, "The input comes back after delay_frames, each repeat decay times quieter.", [](Args &a) -> void * {
		const std::string fn = "Audio.Delay";
		if (a.i(2) < 1)
			throw ValueError(fn + ": delay_frames must be at least 1", a.line, a.col);
		auto b = std::make_shared<ProcBox<ma_delay>>();
		ma_delay_config c = ma_delay_config_init(chArg(a, 0, fn), rateArg(a, 1, fn), (ma_uint32)a.i(2), (float)a.f(3));
		check(ma_delay_init(&c, nullptr, &b->obj), a, fn);
		b->chIn = b->chOut = c.channels;
		b->live = true;
		b->fin = [](ma_delay *x) { ma_delay_uninit(x, nullptr); };
		return new ResP(b);
	});
	De.method("process_pcm_frames", {{"samples", "list[float]"}}, "list[float]", "Add the echo to interleaved samples.", [](Args &a) {
		auto *b = proc<ma_delay>(a);
		ma_uint64 n = 0;
		std::vector<float> in = framesIn(a, 0, b->chIn, "Audio.Delay.process_pcm_frames", n), out(in.size());
		check(ma_delay_process_pcm_frames(&b->obj, out.data(), in.data(), (ma_uint32)n), a, "Audio.Delay.process_pcm_frames");
		return samplesValue(out.data(), out.size());
	});
	De.method("set_wet", {{"value", "float"}}, "None", "Level of the echo.", [](Args &a) { ma_delay_set_wet(&proc<ma_delay>(a)->obj, (float)a.f(0)); return Value::None(); });
	De.method("get_wet", {}, "float", "Level of the echo.", [](Args &a) { return Value::Float(ma_delay_get_wet(&proc<ma_delay>(a)->obj)); });
	De.method("set_dry", {{"value", "float"}}, "None", "Level of the original.", [](Args &a) { ma_delay_set_dry(&proc<ma_delay>(a)->obj, (float)a.f(0)); return Value::None(); });
	De.method("get_dry", {}, "float", "Level of the original.", [](Args &a) { return Value::Float(ma_delay_get_dry(&proc<ma_delay>(a)->obj)); });
	De.method("set_decay", {{"value", "float"}}, "None", "How much quieter each repeat is.", [](Args &a) { ma_delay_set_decay(&proc<ma_delay>(a)->obj, (float)a.f(0)); return Value::None(); });
	De.method("get_decay", {}, "float", "How much quieter each repeat is.", [](Args &a) { return Value::Float(ma_delay_get_decay(&proc<ma_delay>(a)->obj)); });

	Class &G = m.cls("Gainer", "Applies a gain per channel, smoothed over a number of frames so changes do not click.");
	G.inherits(F);
	G.ctor({{"channels", "int"}, {"smooth_frames", "int"}}, "smooth_frames: how long a gain change takes.", [](Args &a) -> void * {
		if (a.i(1) < 0)
			throw ValueError("Audio.Gainer: smooth_frames must not be negative", a.line, a.col);
		auto b = std::make_shared<ProcBox<ma_gainer>>();
		ma_gainer_config c = ma_gainer_config_init(chArg(a, 0, "Audio.Gainer"), (ma_uint32)a.i(1));
		check(ma_gainer_init(&c, nullptr, &b->obj), a, "Audio.Gainer");
		b->chIn = b->chOut = c.channels;
		b->live = true;
		b->fin = [](ma_gainer *x) { ma_gainer_uninit(x, nullptr); };
		return new ResP(b);
	});
	G.method("process_pcm_frames", {{"samples", "list[float]"}}, "list[float]", "Apply the gains.", [](Args &a) {
		auto *b = proc<ma_gainer>(a);
		ma_uint64 n = 0;
		std::vector<float> in = framesIn(a, 0, b->chIn, "Audio.Gainer.process_pcm_frames", n), out(in.size());
		check(ma_gainer_process_pcm_frames(&b->obj, out.data(), in.data(), n), a, "Audio.Gainer.process_pcm_frames");
		return samplesValue(out.data(), out.size());
	});
	G.method("set_gain", {{"gain", "float"}}, "None", "One gain for every channel.", [](Args &a) { check(ma_gainer_set_gain(&proc<ma_gainer>(a)->obj, (float)a.f(0)), a, "Audio.Gainer.set_gain"); return Value::None(); });
	G.method("set_gains", {{"gains", "list[float]"}}, "None", "One gain per channel.", [](Args &a) {
		auto *b = proc<ma_gainer>(a);
		std::vector<float> g = samplesOf(a.v(0), a, "Audio.Gainer.set_gains");
		if (g.size() != b->chIn)
			throw ValueError("Audio.Gainer.set_gains: give one gain per channel (" + std::to_string(b->chIn) + ")", a.line, a.col);
		check(ma_gainer_set_gains(&b->obj, g.data()), a, "Audio.Gainer.set_gains");
		return Value::None();
	});
	G.method("set_master_volume", {{"volume", "float"}}, "None", "A volume applied on top of the gains.", [](Args &a) { check(ma_gainer_set_master_volume(&proc<ma_gainer>(a)->obj, (float)a.f(0)), a, "Audio.Gainer.set_master_volume"); return Value::None(); });
	G.method("get_master_volume", {}, "float", "The volume on top of the gains.", [](Args &a) {
		float v = 0;
		check(ma_gainer_get_master_volume(&proc<ma_gainer>(a)->obj, &v), a, "Audio.Gainer.get_master_volume");
		return Value::Float(v);
	});

	Class &Pa = m.cls("Panner", "Moves a stereo signal left or right.");
	Pa.inherits(F);
	Pa.ctor({{"channels", "int"}, {"mode?", "PanMode"}}, "mode: PanMode.BALANCE (default) or PanMode.PAN.", [](Args &a) -> void * {
		auto b = std::make_shared<ProcBox<ma_panner>>();
		ma_panner_config c = ma_panner_config_init(ma_format_f32, chArg(a, 0, "Audio.Panner"));
		if (a.has(1))
			c.mode = enumOf(a.i(1), PAN_MODES, a, "Audio.Panner", "pan mode");
		check(ma_panner_init(&c, &b->obj), a, "Audio.Panner");
		b->chIn = b->chOut = c.channels;
		b->live = true;
		return new ResP(b);
	});
	Pa.method("process_pcm_frames", {{"samples", "list[float]"}}, "list[float]", "Pan the samples.", [](Args &a) {
		auto *b = proc<ma_panner>(a);
		ma_uint64 n = 0;
		std::vector<float> in = framesIn(a, 0, b->chIn, "Audio.Panner.process_pcm_frames", n), out(in.size());
		check(ma_panner_process_pcm_frames(&b->obj, out.data(), in.data(), n), a, "Audio.Panner.process_pcm_frames");
		return samplesValue(out.data(), out.size());
	});
	Pa.method("set_pan", {{"pan", "float"}}, "None", "From -1 (left) to 1 (right).", [](Args &a) { ma_panner_set_pan(&proc<ma_panner>(a)->obj, (float)a.f(0)); return Value::None(); });
	Pa.method("get_pan", {}, "float", "The pan.", [](Args &a) { return Value::Float(ma_panner_get_pan(&proc<ma_panner>(a)->obj)); });
	Pa.method("set_mode", {{"mode", "PanMode"}}, "None", "A PanMode member.", [](Args &a) { ma_panner_set_mode(&proc<ma_panner>(a)->obj, enumOf(a.i(0), PAN_MODES, a, "Audio.Panner.set_mode", "pan mode")); return Value::None(); });
	Pa.method("get_mode", {}, "PanMode", "A PanMode member.", [](Args &a) { return enumValue(ma_panner_get_mode(&proc<ma_panner>(a)->obj)); });

	Class &Fa = m.cls("Fader", "Fades the volume of a signal from one level to another over a number of frames.");
	Fa.inherits(F);
	Fa.ctor({{"channels", "int"}, {"sample_rate", "int"}}, "A fader at full volume.", [](Args &a) -> void * {
		auto b = std::make_shared<ProcBox<ma_fader>>();
		ma_fader_config c = ma_fader_config_init(ma_format_f32, chArg(a, 0, "Audio.Fader"), rateArg(a, 1, "Audio.Fader"));
		check(ma_fader_init(&c, &b->obj), a, "Audio.Fader");
		b->chIn = b->chOut = c.channels;
		b->live = true;
		return new ResP(b);
	});
	Fa.method("process_pcm_frames", {{"samples", "list[float]"}}, "list[float]", "Apply the fade.", [](Args &a) {
		auto *b = proc<ma_fader>(a);
		ma_uint64 n = 0;
		std::vector<float> in = framesIn(a, 0, b->chIn, "Audio.Fader.process_pcm_frames", n), out(in.size());
		check(ma_fader_process_pcm_frames(&b->obj, out.data(), in.data(), n), a, "Audio.Fader.process_pcm_frames");
		return samplesValue(out.data(), out.size());
	});
	Fa.method("set_fade", {{"from_volume", "float"}, {"to_volume", "float"}, {"frames", "int"}, {"start_offset?", "int"}}, "None", "Fade from one volume to another over a number of frames; from -1 starts at the current volume. start_offset delays the start by that many frames.", [](Args &a) {
		if (a.i(2) < 0) throw ValueError("Audio.Fader.set_fade: frames must not be negative", a.line, a.col);
		ma_fader_set_fade_ex(&proc<ma_fader>(a)->obj, (float)a.f(0), (float)a.f(1), (ma_uint64)a.i(2), a.has(3) ? a.i(3) : 0);
		return Value::None();
	});
	Fa.method("get_current_volume", {}, "float", "The volume now.", [](Args &a) { return Value::Float(ma_fader_get_current_volume(&proc<ma_fader>(a)->obj)); });

	// ---------------------------------------------------------------------------------------- 3D
	static Class *listenerClass = nullptr;
	Class &L = m.cls("SpatializerListener", "Where a listener is, for Spatializer: position, direction, velocity, cone.");
	L.resource(releaseRes);
	listenerClass = &L;
	L.ctor({{"channels", "int"}}, "A listener whose output has this many channels.", [](Args &a) -> void * {
		auto b = std::make_shared<ProcBox<ma_spatializer_listener>>();
		ma_spatializer_listener_config c = ma_spatializer_listener_config_init(chArg(a, 0, "Audio.SpatializerListener"));
		check(ma_spatializer_listener_init(&c, nullptr, &b->obj), a, "Audio.SpatializerListener");
		b->chOut = c.channelsOut;
		b->live = true;
		b->fin = [](ma_spatializer_listener *x) { ma_spatializer_listener_uninit(x, nullptr); };
		return new ResP(b);
	});
	auto lis = [](Args &a) { return &proc<ma_spatializer_listener>(a)->obj; };
	auto lvec = [&L, lis](const char *w, void (*set)(ma_spatializer_listener *, float, float, float), ma_vec3f (*get)(const ma_spatializer_listener *)) {
		std::string n = w;
		L.method("set_" + n, {{"x", "float"}, {"y", "float"}, {"z", "float"}}, "None", "Set the " + n + ".", [lis, set](Args &a) { set(lis(a), (float)a.f(0), (float)a.f(1), (float)a.f(2)); return Value::None(); });
		L.method("get_" + n, {}, "list[float]", "The " + n + " as [x, y, z].", [lis, get](Args &a) { return vec3(get(lis(a))); });
	};
	lvec("position", ma_spatializer_listener_set_position, ma_spatializer_listener_get_position);
	lvec("direction", ma_spatializer_listener_set_direction, ma_spatializer_listener_get_direction);
	lvec("velocity", ma_spatializer_listener_set_velocity, ma_spatializer_listener_get_velocity);
	lvec("world_up", ma_spatializer_listener_set_world_up, ma_spatializer_listener_get_world_up);
	L.method("set_cone", {{"inner_angle", "float"}, {"outer_angle", "float"}, {"outer_gain", "float"}}, "None", "The listener's cone in radians.", [lis](Args &a) { ma_spatializer_listener_set_cone(lis(a), (float)a.f(0), (float)a.f(1), (float)a.f(2)); return Value::None(); });
	L.method("get_cone", {}, "list[float]", "[inner_angle, outer_angle, outer_gain].", [lis](Args &a) {
		float i = 0, o = 0, g = 0;
		ma_spatializer_listener_get_cone(lis(a), &i, &o, &g);
		return Value::List({Value::Float(i), Value::Float(o), Value::Float(g)});
	});
	L.method("set_speed_of_sound", {{"speed", "float"}}, "None", "Speed of sound for the Doppler effect (default 343.3).", [lis](Args &a) { ma_spatializer_listener_set_speed_of_sound(lis(a), (float)a.f(0)); return Value::None(); });
	L.method("get_speed_of_sound", {}, "float", "Speed of sound.", [lis](Args &a) { return Value::Float(ma_spatializer_listener_get_speed_of_sound(lis(a))); });
	L.method("set_enabled", {{"enabled", "bool"}}, "None", "A disabled listener hears nothing.", [lis](Args &a) { ma_spatializer_listener_set_enabled(lis(a), a.b(0)); return Value::None(); });
	L.method("is_enabled", {}, "bool", "True when enabled.", [lis](Args &a) { return Value::Bool(ma_spatializer_listener_is_enabled(lis(a))); });

	Class &Sp = m.cls("Spatializer", "Places a signal in 3D relative to a SpatializerListener: distance attenuation, direction, cones, Doppler.");
	Sp.inherits(F);
	Sp.ctor({{"channels_in", "int"}, {"channels_out", "int"}}, "A spatializer from channels_in to channels_out.", [](Args &a) -> void * {
		auto b = std::make_shared<ProcBox<ma_spatializer>>();
		ma_spatializer_config c = ma_spatializer_config_init(chArg(a, 0, "Audio.Spatializer"), chArg(a, 1, "Audio.Spatializer"));
		check(ma_spatializer_init(&c, nullptr, &b->obj), a, "Audio.Spatializer");
		b->chIn = c.channelsIn;
		b->chOut = c.channelsOut;
		b->live = true;
		b->fin = [](ma_spatializer *x) { ma_spatializer_uninit(x, nullptr); };
		return new ResP(b);
	});
	auto spz = [](Args &a) { return &proc<ma_spatializer>(a)->obj; };
	Sp.method("process_pcm_frames", {{"listener", "SpatializerListener"}, {"samples", "list[float]"}}, "list[float]", "Spatialize interleaved samples (channels_in) for a listener; the result has channels_out channels.", [](Args &a) {
		Class *listenerClass_ = listenerClass;
		(void)listenerClass_;
		auto *b = proc<ma_spatializer>(a);
		ResP lr = resOf(a.v(0), *listenerClass, a.line, a.col);
		auto *l = dynamic_cast<ProcBox<ma_spatializer_listener> *>(lr.get());
		if (!l)
			throw TypeError("Audio.Spatializer.process_pcm_frames: argument 1 must be a SpatializerListener", a.line, a.col);
		if (l->chOut != b->chOut)
			throw ValueError("Audio.Spatializer.process_pcm_frames: the listener has " + std::to_string(l->chOut) + " channels, the spatializer outputs " + std::to_string(b->chOut), a.line, a.col);
		ma_uint64 n = 0;
		std::vector<float> in = framesIn(a, 1, b->chIn, "Audio.Spatializer.process_pcm_frames", n), out(n * b->chOut);
		check(ma_spatializer_process_pcm_frames(&b->obj, &l->obj, out.data(), in.data(), n), a, "Audio.Spatializer.process_pcm_frames");
		return samplesValue(out.data(), out.size());
	});
	auto svec = [&Sp, spz](const char *w, void (*set)(ma_spatializer *, float, float, float), ma_vec3f (*get)(const ma_spatializer *)) {
		std::string n = w;
		Sp.method("set_" + n, {{"x", "float"}, {"y", "float"}, {"z", "float"}}, "None", "Set the " + n + ".", [spz, set](Args &a) { set(spz(a), (float)a.f(0), (float)a.f(1), (float)a.f(2)); return Value::None(); });
		Sp.method("get_" + n, {}, "list[float]", "The " + n + " as [x, y, z].", [spz, get](Args &a) { return vec3(get(spz(a))); });
	};
	svec("position", ma_spatializer_set_position, ma_spatializer_get_position);
	svec("direction", ma_spatializer_set_direction, ma_spatializer_get_direction);
	svec("velocity", ma_spatializer_set_velocity, ma_spatializer_get_velocity);
#define SFLOAT(n, doc)                                                                                                                       \
	Sp.method("set_" #n, {{"value", "float"}}, "None", doc, [spz](Args &a) { ma_spatializer_set_##n(spz(a), (float)a.f(0)); return Value::None(); }); \
	Sp.method("get_" #n, {}, "float", doc, [spz](Args &a) { return Value::Float(ma_spatializer_get_##n(spz(a))); });
	SFLOAT(rolloff, "How fast the volume falls with distance.")
	SFLOAT(min_gain, "Lowest gain from distance.")
	SFLOAT(max_gain, "Highest gain from distance.")
	SFLOAT(min_distance, "Distance below which there is no attenuation.")
	SFLOAT(max_distance, "Distance beyond which there is no more attenuation.")
	SFLOAT(doppler_factor, "Strength of the Doppler effect.")
	SFLOAT(directional_attenuation_factor, "Strength of the cone's attenuation.")
#undef SFLOAT
	Sp.method("set_attenuation_model", {{"model", "AttenuationModel"}}, "None", "An AttenuationModel member.", [spz](Args &a) { ma_spatializer_set_attenuation_model(spz(a), enumOf(a.i(0), ATTENUATION, a, "Audio.Spatializer.set_attenuation_model", "attenuation model")); return Value::None(); });
	Sp.method("get_attenuation_model", {}, "AttenuationModel", "The attenuation model.", [spz](Args &a) { return enumValue(ma_spatializer_get_attenuation_model(spz(a))); });
	Sp.method("set_positioning", {{"positioning", "Positioning"}}, "None", "A Positioning member.", [spz](Args &a) { ma_spatializer_set_positioning(spz(a), enumOf(a.i(0), POSITIONING, a, "Audio.Spatializer.set_positioning", "positioning")); return Value::None(); });
	Sp.method("get_positioning", {}, "Positioning", "A Positioning member.", [spz](Args &a) { return enumValue(ma_spatializer_get_positioning(spz(a))); });
	Sp.method("set_cone", {{"inner_angle", "float"}, {"outer_angle", "float"}, {"outer_gain", "float"}}, "None", "The source's cone in radians.", [spz](Args &a) { ma_spatializer_set_cone(spz(a), (float)a.f(0), (float)a.f(1), (float)a.f(2)); return Value::None(); });
	Sp.method("get_cone", {}, "list[float]", "[inner_angle, outer_angle, outer_gain].", [spz](Args &a) {
		float i = 0, o = 0, g = 0;
		ma_spatializer_get_cone(spz(a), &i, &o, &g);
		return Value::List({Value::Float(i), Value::Float(o), Value::Float(g)});
	});
	Sp.method("set_master_volume", {{"volume", "float"}}, "None", "Volume on top of the spatialization.", [spz](Args &a) { check(ma_spatializer_set_master_volume(spz(a), (float)a.f(0)), a, "Audio.Spatializer.set_master_volume"); return Value::None(); });
	Sp.method("get_input_channels", {}, "int", "channels_in.", [spz](Args &a) { return Value::Int(ma_spatializer_get_input_channels(spz(a))); });
	Sp.method("get_output_channels", {}, "int", "channels_out.", [spz](Args &a) { return Value::Int(ma_spatializer_get_output_channels(spz(a))); });

	// ---------------------------------------------------------------------------------------- converters
	static const EnumTable<ma_resample_algorithm> ALGOS{{"linear", ma_resample_algorithm_linear}};
	defEnum(m, "ResampleAlgorithm", "How a Resampler changes the rate.", ALGOS);
	Class &R = m.cls("Resampler", "Changes the sample rate of a signal, in pieces.");
	R.inherits(F);
	R.ctor({{"channels", "int"}, {"rate_in", "int"}, {"rate_out", "int"}, {"options?", "dict"}, {"%algorithm", "ResampleAlgorithm"}, {"%order", "int"}}, "options: \"algorithm\" (a ResampleAlgorithm member), \"order\" (low-pass order of the linear resampler, 0 to 8, default 4).", [](Args &a) -> void * {
		const std::string fn = "Audio.Resampler";
		Opts o(a, 3, fn);
		ma_resample_algorithm alg = enumOf(o.i("algorithm", ma_resample_algorithm_linear), ALGOS, a, fn, "algorithm");
		long long order = o.i("order", 4);
		o.done("algorithm, order");
		ma_resampler_config c = ma_resampler_config_init(ma_format_f32, chArg(a, 0, fn), rateArg(a, 1, fn), rateArg(a, 2, fn), alg);
		if (order < 0 || order > MA_MAX_FILTER_ORDER)
			throw ValueError(fn + ": order must be from 0 to " + std::to_string(MA_MAX_FILTER_ORDER), a.line, a.col);
		c.linear.lpfOrder = (ma_uint32)order;
		auto b = std::make_shared<ProcBox<ma_resampler>>();
		check(ma_resampler_init(&c, nullptr, &b->obj), a, fn);
		b->chIn = b->chOut = c.channels;
		b->live = true;
		b->fin = [](ma_resampler *x) { ma_resampler_uninit(x, nullptr); };
		return new ResP(b);
	});
	R.method("process_pcm_frames", {{"samples", "list[float]"}}, "list[float]", "Resample interleaved samples; the result has about rate_out/rate_in as many frames (a few are held back between calls).", [](Args &a) {
		auto *b = proc<ma_resampler>(a);
		ma_uint64 n = 0, outN = 0;
		std::vector<float> in = framesIn(a, 0, b->chIn, "Audio.Resampler.process_pcm_frames", n);
		check(ma_resampler_get_expected_output_frame_count(&b->obj, n, &outN), a, "Audio.Resampler.process_pcm_frames");
		std::vector<float> out((size_t)((outN + 16) * b->chOut));
		ma_uint64 inUsed = n, made = outN + 16;
		check(ma_resampler_process_pcm_frames(&b->obj, in.data(), &inUsed, out.data(), &made), a, "Audio.Resampler.process_pcm_frames");
		return samplesValue(out.data(), (size_t)(made * b->chOut));
	});
	R.method("set_rate", {{"rate_in", "int"}, {"rate_out", "int"}}, "None", "New rates.", [](Args &a) { check(ma_resampler_set_rate(&proc<ma_resampler>(a)->obj, rateArg(a, 0, "Audio.Resampler.set_rate"), rateArg(a, 1, "Audio.Resampler.set_rate")), a, "Audio.Resampler.set_rate"); return Value::None(); });
	R.method("set_rate_ratio", {{"ratio", "float"}}, "None", "New ratio rate_in / rate_out.", [](Args &a) {
		if (a.f(0) <= 0) throw ValueError("Audio.Resampler.set_rate_ratio: ratio must be greater than 0", a.line, a.col);
		check(ma_resampler_set_rate_ratio(&proc<ma_resampler>(a)->obj, (float)a.f(0)), a, "Audio.Resampler.set_rate_ratio");
		return Value::None();
	});
	R.method("get_input_latency", {}, "int", "Frames of delay on the input side.", [](Args &a) { return Value::Int((long long)ma_resampler_get_input_latency(&proc<ma_resampler>(a)->obj)); });
	R.method("get_output_latency", {}, "int", "Frames of delay on the output side.", [](Args &a) { return Value::Int((long long)ma_resampler_get_output_latency(&proc<ma_resampler>(a)->obj)); });
	R.method("get_expected_output_frame_count", {{"input_frames", "int"}}, "int", "Frames a call with this many input frames makes.", [](Args &a) {
		ma_uint64 o = 0;
		check(ma_resampler_get_expected_output_frame_count(&proc<ma_resampler>(a)->obj, (ma_uint64)std::max(0LL, a.i(0)), &o), a, "Audio.Resampler.get_expected_output_frame_count");
		return Value::Int((long long)o);
	});
	R.method("get_required_input_frame_count", {{"output_frames", "int"}}, "int", "Input frames needed for this many output frames.", [](Args &a) {
		ma_uint64 o = 0;
		check(ma_resampler_get_required_input_frame_count(&proc<ma_resampler>(a)->obj, (ma_uint64)std::max(0LL, a.i(0)), &o), a, "Audio.Resampler.get_required_input_frame_count");
		return Value::Int((long long)o);
	});
	R.method("reset", {}, "None", "Forget the held-back frames.", [](Args &a) { check(ma_resampler_reset(&proc<ma_resampler>(a)->obj), a, "Audio.Resampler.reset"); return Value::None(); });

	static const EnumTable<ma_channel_mix_mode> MIX{{"rectangular", ma_channel_mix_mode_rectangular}, {"simple", ma_channel_mix_mode_simple}};
	defEnum(m, "ChannelMixMode", "How channels are mixed when their number changes.", MIX);
	Class &Cc = m.cls("ChannelConverter", "Changes the number of channels (mono to stereo, 5.1 to stereo, ...).");
	Cc.inherits(F);
	Cc.ctor({{"channels_in", "int"}, {"channels_out", "int"}, {"mix_mode?", "ChannelMixMode"}}, "mix_mode: ChannelMixMode.RECTANGULAR (default: mix by speaker position) or SIMPLE (drop or copy channels).", [](Args &a) -> void * {
		const std::string fn = "Audio.ChannelConverter";
		ma_channel_converter_config c = ma_channel_converter_config_init(ma_format_f32, chArg(a, 0, fn), nullptr, chArg(a, 1, fn), nullptr, a.has(2) ? enumOf(a.i(2), MIX, a, fn, "mix mode") : ma_channel_mix_mode_rectangular);
		auto b = std::make_shared<ProcBox<ma_channel_converter>>();
		check(ma_channel_converter_init(&c, nullptr, &b->obj), a, fn);
		b->chIn = c.channelsIn;
		b->chOut = c.channelsOut;
		b->live = true;
		b->fin = [](ma_channel_converter *x) { ma_channel_converter_uninit(x, nullptr); };
		return new ResP(b);
	});
	Cc.method("process_pcm_frames", {{"samples", "list[float]"}}, "list[float]", "Convert interleaved samples.", [](Args &a) {
		auto *b = proc<ma_channel_converter>(a);
		ma_uint64 n = 0;
		std::vector<float> in = framesIn(a, 0, b->chIn, "Audio.ChannelConverter.process_pcm_frames", n), out(n * b->chOut);
		check(ma_channel_converter_process_pcm_frames(&b->obj, out.data(), in.data(), n), a, "Audio.ChannelConverter.process_pcm_frames");
		return samplesValue(out.data(), out.size());
	});

	Class &Dc = m.cls("DataConverter", "Changes channels and sample rate in one step.");
	Dc.inherits(F);
	Dc.ctor({{"channels_in", "int"}, {"channels_out", "int"}, {"rate_in", "int"}, {"rate_out", "int"}, {"options?", "dict"}, {"%mix_mode", "ChannelMixMode"}, {"%allow_dynamic_sample_rate", "bool"}}, "options: \"mix_mode\" (a ChannelMixMode member), \"allow_dynamic_sample_rate\" (bool: lets set_rate be used later).", [](Args &a) -> void * {
		const std::string fn = "Audio.DataConverter";
		Opts o(a, 4, fn);
		ma_data_converter_config c = ma_data_converter_config_init(ma_format_f32, ma_format_f32, chArg(a, 0, fn), chArg(a, 1, fn), rateArg(a, 2, fn), rateArg(a, 3, fn));
		c.channelMixMode = enumOf(o.i("mix_mode", ma_channel_mix_mode_rectangular), MIX, a, fn, "mix mode");
		c.allowDynamicSampleRate = o.b("allow_dynamic_sample_rate", false);
		o.done("mix_mode, allow_dynamic_sample_rate");
		auto b = std::make_shared<ProcBox<ma_data_converter>>();
		check(ma_data_converter_init(&c, nullptr, &b->obj), a, fn);
		b->chIn = c.channelsIn;
		b->chOut = c.channelsOut;
		b->live = true;
		b->fin = [](ma_data_converter *x) { ma_data_converter_uninit(x, nullptr); };
		return new ResP(b);
	});
	Dc.method("process_pcm_frames", {{"samples", "list[float]"}}, "list[float]", "Convert interleaved samples.", [](Args &a) {
		auto *b = proc<ma_data_converter>(a);
		ma_uint64 n = 0, outN = 0;
		std::vector<float> in = framesIn(a, 0, b->chIn, "Audio.DataConverter.process_pcm_frames", n);
		check(ma_data_converter_get_expected_output_frame_count(&b->obj, n, &outN), a, "Audio.DataConverter.process_pcm_frames");
		std::vector<float> out((size_t)((outN + 16) * b->chOut));
		ma_uint64 inUsed = n, made = outN + 16;
		check(ma_data_converter_process_pcm_frames(&b->obj, in.data(), &inUsed, out.data(), &made), a, "Audio.DataConverter.process_pcm_frames");
		return samplesValue(out.data(), (size_t)(made * b->chOut));
	});
	Dc.method("set_rate", {{"rate_in", "int"}, {"rate_out", "int"}}, "None", "New rates (needs allow_dynamic_sample_rate).", [](Args &a) { check(ma_data_converter_set_rate(&proc<ma_data_converter>(a)->obj, rateArg(a, 0, "Audio.DataConverter.set_rate"), rateArg(a, 1, "Audio.DataConverter.set_rate")), a, "Audio.DataConverter.set_rate"); return Value::None(); });
	Dc.method("set_rate_ratio", {{"ratio", "float"}}, "None", "New ratio (needs allow_dynamic_sample_rate).", [](Args &a) {
		if (a.f(0) <= 0) throw ValueError("Audio.DataConverter.set_rate_ratio: ratio must be greater than 0", a.line, a.col);
		check(ma_data_converter_set_rate_ratio(&proc<ma_data_converter>(a)->obj, (float)a.f(0)), a, "Audio.DataConverter.set_rate_ratio");
		return Value::None();
	});
	Dc.method("get_input_latency", {}, "int", "Frames of delay on the input side.", [](Args &a) { return Value::Int((long long)ma_data_converter_get_input_latency(&proc<ma_data_converter>(a)->obj)); });
	Dc.method("get_output_latency", {}, "int", "Frames of delay on the output side.", [](Args &a) { return Value::Int((long long)ma_data_converter_get_output_latency(&proc<ma_data_converter>(a)->obj)); });
	Dc.method("reset", {}, "None", "Forget held-back frames.", [](Args &a) { check(ma_data_converter_reset(&proc<ma_data_converter>(a)->obj), a, "Audio.DataConverter.reset"); return Value::None(); });
}
} // namespace yaudio
