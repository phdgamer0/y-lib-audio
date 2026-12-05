// The engine (mixing, spatial audio, listeners), its node graph, sounds, sound groups and effect nodes.
#include "core.hpp"

namespace yaudio {
// a node held by another object (the engine's endpoint): keeps that object alive
struct NodeRef : Res {
	ma_node *n;
	explicit NodeRef(ma_node *x) : n(x) {}
	ma_node *node() override { return n; }
};
struct EngineBox : Box<ma_engine> {};
template <class T> struct NodeBox : Box<T> {
	ma_node *node() override { return (ma_node *)&this->obj; }
};
struct SoundBox : NodeBox<ma_sound> {
	std::shared_ptr<EndWatch> end;
	ma_data_source *source() override { return ma_sound_get_data_source(&obj); }
};

static ma_node *nodeOf(Args &a) {
	ma_node *n = selfRes(a)->node();
	if (!n)
		throw TypeError("Audio: this object is not a node", a.line, a.col);
	return n;
}
static ma_node *nodeArg(Args &a, size_t i) {
	ma_node *n = resOf(a.v(i), *nodeClass, a.line, a.col)->node();
	if (!n)
		throw TypeError("Audio: argument " + std::to_string(i + 1) + " is not a node", a.line, a.col);
	return n;
}
static ma_sound *snd(Args &a) {
	auto *b = dynamic_cast<SoundBox *>(selfRes(a).get());
	if (!b)
		throw TypeError("Audio: this object is not a sound or sound group", a.line, a.col);
	return &b->obj;
}
static BoxP<ma_engine> engineArg(Args &a, size_t i) {
	return std::static_pointer_cast<Box<ma_engine>>(resOf(a.v(i), *engineClass, a.line, a.col));
}
static ma_uint32 u32(Args &a, size_t i, const char *what) {
	if (a.i(i) < 0 || a.i(i) > 0xFFFFFFFFLL)
		throw ValueError(std::string("Audio: ") + what + " must be from 0 to 4294967295", a.line, a.col);
	return (ma_uint32)a.i(i);
}
static ma_uint64 u64(Args &a, size_t i, const char *what) {
	if (a.i(i) < 0)
		throw ValueError(std::string("Audio: ") + what + " must not be negative", a.line, a.col);
	return (ma_uint64)a.i(i);
}
static ma_uint32 listenerArg(Args &a, size_t i, ma_engine *e) {
	if (a.i(i) < 0 || (ma_uint64)a.i(i) >= ma_engine_get_listener_count(e))
		throw IndexError("Audio: listener index " + std::to_string(a.i(i)) + " is out of range (the engine has " + std::to_string(ma_engine_get_listener_count(e)) + ")", a.line, a.col);
	return (ma_uint32)a.i(i);
}
static void busCheck(Args &a, size_t i, ma_uint32 count, const char *what) {
	if (a.i(i) < 0 || (ma_uint64)a.i(i) >= count)
		throw IndexError(std::string("Audio: ") + what + " bus " + std::to_string(a.i(i)) + " is out of range (there are " + std::to_string(count) + ")", a.line, a.col);
}

void registerEngine(Module &m) {
	// ---------------------------------------------------------------------------------------- engine
	Class &E = m.cls("Engine", "Mixes sounds and plays them on the default playback device, with 3D positions and listeners. With the option noDevice it plays nothing and read() returns the mixed samples instead (for offline rendering and tests).");
	engineClass = &E;
	E.resource(releaseRes);
	E.ctor({{"options?", "dict"}}, "options: \"sampleRate\", \"channels\" (default: those of the device; required with noDevice), \"listeners\" (1 to 4, default 1), \"noDevice\" (bool), \"noAutoStart\" (bool), \"periodFrames\", \"periodMilliseconds\", \"volume\".", [](Args &a) -> void * {
		Opts o(a, 0, "Audio.Engine");
		ma_engine_config cfg = ma_engine_config_init();
		cfg.sampleRate = (ma_uint32)o.i("sampleRate", 0);
		cfg.channels = (ma_uint32)o.i("channels", 0);
		cfg.listenerCount = (ma_uint32)o.i("listeners", 1);
		cfg.noDevice = o.b("noDevice", false);
		cfg.noAutoStart = o.b("noAutoStart", false);
		cfg.periodSizeInFrames = (ma_uint32)o.i("periodFrames", 0);
		cfg.periodSizeInMilliseconds = (ma_uint32)o.i("periodMilliseconds", 0);
		double volume = o.f("volume", 1.0);
		o.done("sampleRate, channels, listeners, noDevice, noAutoStart, periodFrames, periodMilliseconds, volume");
		if (cfg.listenerCount < 1 || cfg.listenerCount > MA_ENGINE_MAX_LISTENERS)
			throw ValueError("Audio.Engine: listeners must be from 1 to " + std::to_string(MA_ENGINE_MAX_LISTENERS), a.line, a.col);
		if (cfg.noDevice && (cfg.channels == 0 || cfg.sampleRate == 0))
			throw ValueError("Audio.Engine: with noDevice, give \"channels\" and \"sampleRate\"", a.line, a.col);
		auto b = std::make_shared<EngineBox>();
		check(ma_engine_init(&cfg, &b->obj), a, "Audio.Engine");
		b->live = true;
		b->fin = ma_engine_uninit;
		ma_engine_set_volume(&b->obj, (float)volume);
		return new ResP(b);
	});
	auto eng = [](Args &a) { return self<ma_engine>(a); };
	E.method("read_pcm_frames", {{"frames", "int"}}, "list[float]", "Mix and return the next frames (interleaved samples). For an engine made with noDevice.", [eng](Args &a) {
		ma_engine *e = eng(a);
		if (ma_engine_get_device(e))
			throw ValueError("Audio.Engine.read_pcm_frames: this engine plays on a device; make it with {\"noDevice\": true} to read its output", a.line, a.col);
		ma_uint64 n = u64(a, 0, "frames"), got = 0;
		std::vector<float> buf((size_t)(n * ma_engine_get_channels(e)));
		check(ma_engine_read_pcm_frames(e, buf.data(), n, &got), a, "Audio.Engine.read_pcm_frames");
		pollEnds();
		return samplesValue(buf.data(), (size_t)(got * ma_engine_get_channels(e)));
	});
	E.method("start", {}, "None", "Start playback on the device (it starts by itself unless noAutoStart was given).", [eng](Args &a) { check(ma_engine_start(eng(a)), a, "Audio.Engine.start"); return Value::None(); });
	E.method("stop", {}, "None", "Stop playback on the device.", [eng](Args &a) { check(ma_engine_stop(eng(a)), a, "Audio.Engine.stop"); return Value::None(); });
	E.method("set_volume", {{"volume", "float"}}, "None", "Master volume (1 is unchanged).", [eng](Args &a) { check(ma_engine_set_volume(eng(a), (float)a.f(0)), a, "Audio.Engine.set_volume"); return Value::None(); });
	E.method("get_volume", {}, "float", "Master volume.", [eng](Args &a) { return Value::Float(ma_engine_get_volume(eng(a))); });
	E.method("set_gain_db", {{"db", "float"}}, "None", "Master gain in decibels.", [eng](Args &a) { check(ma_engine_set_gain_db(eng(a), (float)a.f(0)), a, "Audio.Engine.set_gain_db"); return Value::None(); });
	E.method("get_gain_db", {}, "float", "Master gain in decibels.", [eng](Args &a) { return Value::Float(ma_engine_get_gain_db(eng(a))); });
	E.method("get_time_in_pcm_frames", {}, "int", "The engine's clock in frames: the time scheduled starts and stops refer to.", [eng](Args &a) { return Value::Int((long long)ma_engine_get_time_in_pcm_frames(eng(a))); });
	E.method("get_time_in_milliseconds", {}, "int", "The engine's clock in milliseconds.", [eng](Args &a) { return Value::Int((long long)ma_engine_get_time_in_milliseconds(eng(a))); });
	E.method("set_time_in_pcm_frames", {{"frames", "int"}}, "None", "Set the engine's clock.", [eng](Args &a) { check(ma_engine_set_time_in_pcm_frames(eng(a), u64(a, 0, "time")), a, "Audio.Engine.set_time_in_pcm_frames"); return Value::None(); });
	E.method("set_time_in_milliseconds", {{"milliseconds", "int"}}, "None", "Set the engine's clock.", [eng](Args &a) { check(ma_engine_set_time_in_milliseconds(eng(a), u64(a, 0, "time")), a, "Audio.Engine.set_time_in_milliseconds"); return Value::None(); });
	E.method("get_channels", {}, "int", "Number of channels the engine mixes.", [eng](Args &a) { return Value::Int(ma_engine_get_channels(eng(a))); });
	E.method("get_sample_rate", {}, "int", "Sample rate the engine mixes at.", [eng](Args &a) { return Value::Int(ma_engine_get_sample_rate(eng(a))); });
	E.method("has_device", {}, "bool", "True when the engine plays on a device (false with noDevice).", [eng](Args &a) { return Value::Bool(ma_engine_get_device(eng(a)) != nullptr); });
	E.method("get_listener_count", {}, "int", "Number of listeners.", [eng](Args &a) { return Value::Int(ma_engine_get_listener_count(eng(a))); });
	E.method("find_closest_listener", {{"x", "float"}, {"y", "float"}, {"z", "float"}}, "int", "Index of the listener closest to a point.", [eng](Args &a) { return Value::Int(ma_engine_find_closest_listener(eng(a), (float)a.f(0), (float)a.f(1), (float)a.f(2))); });
	auto lvec = [&E, eng](const char *what, void (*set)(ma_engine *, ma_uint32, float, float, float), ma_vec3f (*get)(const ma_engine *, ma_uint32)) {
		std::string w = what;
		E.method("listener_set_" + w, {{"listener", "int"}, {"x", "float"}, {"y", "float"}, {"z", "float"}}, "None", "Set the " + w + " of a listener.", [eng, set](Args &a) {
			ma_engine *e = eng(a);
			set(e, listenerArg(a, 0, e), (float)a.f(1), (float)a.f(2), (float)a.f(3));
			return Value::None();
		});
		E.method("listener_get_" + w, {{"listener", "int"}}, "list[float]", "The " + w + " of a listener as [x, y, z].", [eng, get](Args &a) {
			ma_engine *e = eng(a);
			return vec3(get(e, listenerArg(a, 0, e)));
		});
	};
	lvec("position", ma_engine_listener_set_position, ma_engine_listener_get_position);
	lvec("direction", ma_engine_listener_set_direction, ma_engine_listener_get_direction);
	lvec("velocity", ma_engine_listener_set_velocity, ma_engine_listener_get_velocity);
	lvec("world_up", ma_engine_listener_set_world_up, ma_engine_listener_get_world_up);
	E.method("listener_set_cone", {{"listener", "int"}, {"innerAngle", "float"}, {"outerAngle", "float"}, {"outerGain", "float"}}, "None", "The cone of a listener: full volume inside innerAngle, outerGain outside outerAngle (radians).", [eng](Args &a) {
		ma_engine *e = eng(a);
		ma_engine_listener_set_cone(e, listenerArg(a, 0, e), (float)a.f(1), (float)a.f(2), (float)a.f(3));
		return Value::None();
	});
	E.method("listener_get_cone", {{"listener", "int"}}, "list[float]", "The cone of a listener as [innerAngle, outerAngle, outerGain].", [eng](Args &a) {
		ma_engine *e = eng(a);
		float i = 0, o = 0, g = 0;
		ma_engine_listener_get_cone(e, listenerArg(a, 0, e), &i, &o, &g);
		return Value::List({Value::Float(i), Value::Float(o), Value::Float(g)});
	});
	E.method("listener_set_enabled", {{"listener", "int"}, {"on", "bool"}}, "None", "Turn a listener on or off.", [eng](Args &a) {
		ma_engine *e = eng(a);
		ma_engine_listener_set_enabled(e, listenerArg(a, 0, e), a.b(1));
		return Value::None();
	});
	E.method("listener_is_enabled", {{"listener", "int"}}, "bool", "True when the listener is on.", [eng](Args &a) {
		ma_engine *e = eng(a);
		return Value::Bool(ma_engine_listener_is_enabled(e, listenerArg(a, 0, e)));
	});
	E.method("play_sound", {{"path", "str"}, {"group?", "SoundGroup"}}, "None", "Play a file once, without keeping an object for it (fire and forget).", [eng](Args &a) {
		ma_sound *group = a.has(1) ? &static_cast<SoundBox *>(resOf(a.v(1), *groupClass, a.line, a.col).get())->obj : nullptr;
		check(ma_engine_play_sound(eng(a), a.s(0).c_str(), group), a, "Audio.Engine.play_sound");
		return Value::None();
	});

	// ---------------------------------------------------------------------------------------- nodes
	Class &N = m.cls("Node", "A stage of the engine's node graph: sounds, sound groups, effect nodes and the engine's endpoint. A node's output buses are attached to other nodes' input buses; a new sound is attached to the endpoint.");
	nodeClass = &N;
	N.resource(releaseRes);
	E.method("get_endpoint", {}, "Node", "The final node of the engine's graph: what reaches it is played (or returned by read_pcm_frames).", [](Args &a) {
		ResP e = selfRes(a);
		auto r = std::make_shared<NodeRef>((ma_node *)ma_engine_get_endpoint(&static_cast<Box<ma_engine> *>(e.get())->obj));
		r->deps.push_back(e);
		return made(*nodeClass, r);
	});
	N.method("attach_output_bus", {{"outputBus", "int"}, {"other", "Node"}, {"otherInputBus", "int"}}, "None", "Send this node's output bus into an input bus of another node (of the same engine). A bus has one destination: attaching again moves it.", [](Args &a) {
		ma_node *n = nodeOf(a), *o = nodeArg(a, 1);
		busCheck(a, 0, ma_node_get_output_bus_count(n), "output");
		busCheck(a, 2, ma_node_get_input_bus_count(o), "input");
		if (ma_node_get_node_graph(n) != ma_node_get_node_graph(o))
			throw ValueError("Audio.Node.attach_output_bus: the two nodes belong to different engines", a.line, a.col);
		check(ma_node_attach_output_bus(n, (ma_uint32)a.i(0), o, (ma_uint32)a.i(2)), a, "Audio.Node.attach_output_bus");
		// the destination must outlive the link: the source keeps it alive
		selfRes(a)->deps.push_back(resOf(a.v(1), *nodeClass, a.line, a.col));
		return Value::None();
	});
	N.method("detach_output_bus", {{"outputBus", "int"}}, "None", "Disconnect one output bus.", [](Args &a) {
		ma_node *n = nodeOf(a);
		busCheck(a, 0, ma_node_get_output_bus_count(n), "output");
		check(ma_node_detach_output_bus(n, (ma_uint32)a.i(0)), a, "Audio.Node.detach_output_bus");
		return Value::None();
	});
	N.method("detach_all_output_buses", {}, "None", "Disconnect every output bus.", [](Args &a) { check(ma_node_detach_all_output_buses(nodeOf(a)), a, "Audio.Node.detach_all_output_buses"); return Value::None(); });
	N.method("get_input_bus_count", {}, "int", "Number of input buses.", [](Args &a) { return Value::Int(ma_node_get_input_bus_count(nodeOf(a))); });
	N.method("get_output_bus_count", {}, "int", "Number of output buses.", [](Args &a) { return Value::Int(ma_node_get_output_bus_count(nodeOf(a))); });
	N.method("get_input_channels", {{"bus", "int"}}, "int", "Channels of an input bus.", [](Args &a) {
		ma_node *n = nodeOf(a);
		busCheck(a, 0, ma_node_get_input_bus_count(n), "input");
		return Value::Int(ma_node_get_input_channels(n, (ma_uint32)a.i(0)));
	});
	N.method("get_output_channels", {{"bus", "int"}}, "int", "Channels of an output bus.", [](Args &a) {
		ma_node *n = nodeOf(a);
		busCheck(a, 0, ma_node_get_output_bus_count(n), "output");
		return Value::Int(ma_node_get_output_channels(n, (ma_uint32)a.i(0)));
	});
	N.method("set_output_bus_volume", {{"bus", "int"}, {"volume", "float"}}, "None", "Volume of one output bus.", [](Args &a) {
		ma_node *n = nodeOf(a);
		busCheck(a, 0, ma_node_get_output_bus_count(n), "output");
		check(ma_node_set_output_bus_volume(n, (ma_uint32)a.i(0), (float)a.f(1)), a, "Audio.Node.set_output_bus_volume");
		return Value::None();
	});
	N.method("get_output_bus_volume", {{"bus", "int"}}, "float", "Volume of one output bus.", [](Args &a) {
		ma_node *n = nodeOf(a);
		busCheck(a, 0, ma_node_get_output_bus_count(n), "output");
		return Value::Float(ma_node_get_output_bus_volume(n, (ma_uint32)a.i(0)));
	});
	N.method("set_state", {{"state", "str"}}, "None", "\"started\" or \"stopped\": a stopped node outputs silence.", [](Args &a) {
		check(ma_node_set_state(nodeOf(a), enumOf(a.s(0), NODE_STATES, a, "Audio.Node.set_state", "state")), a, "Audio.Node.set_state");
		return Value::None();
	});
	N.method("get_state", {}, "str", "\"started\" or \"stopped\".", [](Args &a) { return Value::String(enumName(ma_node_get_state(nodeOf(a)), NODE_STATES)); });
	N.method("set_state_time", {{"state", "str"}, {"globalTime", "int"}}, "None", "Change to a state when the engine's clock reaches a time (in frames).", [](Args &a) {
		check(ma_node_set_state_time(nodeOf(a), enumOf(a.s(0), NODE_STATES, a, "Audio.Node.set_state_time", "state"), u64(a, 1, "time")), a, "Audio.Node.set_state_time");
		return Value::None();
	});
	N.method("get_state_time", {{"state", "str"}}, "int", "When the node changes to a state, on the engine's clock.", [](Args &a) {
		return Value::Int((long long)ma_node_get_state_time(nodeOf(a), enumOf(a.s(0), NODE_STATES, a, "Audio.Node.get_state_time", "state")));
	});
	N.method("get_state_by_time", {{"globalTime", "int"}}, "str", "The state the node has at a time on the engine's clock.", [](Args &a) { return Value::String(enumName(ma_node_get_state_by_time(nodeOf(a), u64(a, 0, "time")), NODE_STATES)); });
	N.method("get_state_by_time_range", {{"begin", "int"}, {"end", "int"}}, "str", "\"started\" when the node is started anywhere in the time range.", [](Args &a) { return Value::String(enumName(ma_node_get_state_by_time_range(nodeOf(a), u64(a, 0, "time"), u64(a, 1, "time")), NODE_STATES)); });
	N.method("get_time", {}, "int", "The node's own clock in frames.", [](Args &a) { return Value::Int((long long)ma_node_get_time(nodeOf(a))); });
	N.method("set_time", {{"frames", "int"}}, "None", "Set the node's own clock.", [](Args &a) { check(ma_node_set_time(nodeOf(a), u64(a, 0, "time")), a, "Audio.Node.set_time"); return Value::None(); });

	// ---------------------------------------------------------------------------------------- groups and sounds
	Class &G = m.cls("SoundGroup", "A node that mixes the sounds put in it, with all the controls of a sound (volume, pan, pitch, 3D position, fades, scheduling). Groups nest.");
	groupClass = &G;
	G.inherits(N);
	G.ctor({{"engine", "Engine"}, {"options?", "dict"}}, "options: \"parent\" (a SoundGroup), \"noSpatialization\" (bool), \"noPitch\" (bool).", [](Args &a) -> void * {
		auto e = engineArg(a, 0);
		Opts o(a, 1, "Audio.SoundGroup");
		Value parent = o.v("parent");
		ma_uint32 flags = (o.b("noSpatialization", false) ? MA_SOUND_FLAG_NO_SPATIALIZATION : 0) | (o.b("noPitch", false) ? MA_SOUND_FLAG_NO_PITCH : 0);
		o.done("parent, noSpatialization, noPitch");
		auto b = std::make_shared<SoundBox>();
		ma_sound *pg = nullptr;
		if (parent.type != ValueType::NONE) {
			ResP pr = resOf(parent, *groupClass, a.line, a.col);
			pg = &static_cast<SoundBox *>(pr.get())->obj;
			b->deps.push_back(pr);
		}
		check(ma_sound_group_init(&e->obj, flags, pg, &b->obj), a, "Audio.SoundGroup");
		b->deps.push_back(e);
		b->live = true;
		b->fin = ma_sound_group_uninit;
		return new ResP(b);
	});
	G.method("start", {}, "None", "Start playing (a group: let its sounds through).", [](Args &a) { check(ma_sound_start(snd(a)), a, "Audio.Sound.start"); return Value::None(); });
	G.method("stop", {}, "None", "Stop playing; a sound keeps its position.", [](Args &a) { check(ma_sound_stop(snd(a)), a, "Audio.Sound.stop"); return Value::None(); });
	G.method("is_playing", {}, "bool", "True while playing.", [](Args &a) { return Value::Bool(ma_sound_is_playing(snd(a))); });
#define FLOATPAIR(name, doc)                                                                                                                     \
	G.method("set_" #name, {{"value", "float"}}, "None", doc, [](Args &a) { ma_sound_set_##name(snd(a), (float)a.f(0)); return Value::None(); }); \
	G.method("get_" #name, {}, "float", doc, [](Args &a) { return Value::Float(ma_sound_get_##name(snd(a))); });
	FLOATPAIR(volume, "Volume (1 is unchanged, 0 silent).")
	FLOATPAIR(pan, "Pan from -1 (left) to 1 (right).")
	FLOATPAIR(pitch, "Pitch: 2 is an octave up and twice as fast, 0.5 an octave down.")
	FLOATPAIR(rolloff, "How fast the volume falls with distance.")
	FLOATPAIR(min_gain, "The lowest gain distance attenuation may reach.")
	FLOATPAIR(max_gain, "The highest gain distance attenuation may reach.")
	FLOATPAIR(min_distance, "Distance below which there is no attenuation.")
	FLOATPAIR(max_distance, "Distance beyond which there is no more attenuation.")
	FLOATPAIR(doppler_factor, "Strength of the Doppler effect (0 off, 1 natural).")
	FLOATPAIR(directional_attenuation_factor, "Strength of the attenuation by the cone.")
#undef FLOATPAIR
	auto vecpair = [&G](const char *what, void (*set)(ma_sound *, float, float, float), ma_vec3f (*get)(const ma_sound *)) {
		std::string w = what;
		G.method("set_" + w, {{"x", "float"}, {"y", "float"}, {"z", "float"}}, "None", "Set the 3D " + w + ".", [set](Args &a) { set(snd(a), (float)a.f(0), (float)a.f(1), (float)a.f(2)); return Value::None(); });
		G.method("get_" + w, {}, "list[float]", "The 3D " + w + " as [x, y, z].", [get](Args &a) { return vec3(get(snd(a))); });
	};
	vecpair("position", ma_sound_set_position, ma_sound_get_position);
	vecpair("direction", ma_sound_set_direction, ma_sound_get_direction);
	vecpair("velocity", ma_sound_set_velocity, ma_sound_get_velocity);
	G.method("get_direction_to_listener", {}, "list[float]", "Direction from the sound to its listener, [x, y, z].", [](Args &a) { return vec3(ma_sound_get_direction_to_listener(snd(a))); });
	G.method("set_pan_mode", {{"mode", "str"}}, "None", "\"balance\" (default: turn one side down) or \"pan\" (move the sound across).", [](Args &a) { ma_sound_set_pan_mode(snd(a), enumOf(a.s(0), PAN_MODES, a, "Audio.Sound.set_pan_mode", "pan mode")); return Value::None(); });
	G.method("get_pan_mode", {}, "str", "\"balance\" or \"pan\".", [](Args &a) { return Value::String(enumName(ma_sound_get_pan_mode(snd(a)), PAN_MODES)); });
	G.method("set_attenuation_model", {{"model", "str"}}, "None", "Distance attenuation: \"none\", \"inverse\" (default), \"linear\" or \"exponential\".", [](Args &a) { ma_sound_set_attenuation_model(snd(a), enumOf(a.s(0), ATTENUATION, a, "Audio.Sound.set_attenuation_model", "attenuation model")); return Value::None(); });
	G.method("get_attenuation_model", {}, "str", "The distance attenuation model.", [](Args &a) { return Value::String(enumName(ma_sound_get_attenuation_model(snd(a)), ATTENUATION)); });
	G.method("set_positioning", {{"positioning", "str"}}, "None", "\"absolute\" (default: in the world) or \"relative\" (to the listener).", [](Args &a) { ma_sound_set_positioning(snd(a), enumOf(a.s(0), POSITIONING, a, "Audio.Sound.set_positioning", "positioning")); return Value::None(); });
	G.method("get_positioning", {}, "str", "\"absolute\" or \"relative\".", [](Args &a) { return Value::String(enumName(ma_sound_get_positioning(snd(a)), POSITIONING)); });
	G.method("set_spatialization_enabled", {{"on", "bool"}}, "None", "Turn 3D processing on or off.", [](Args &a) { ma_sound_set_spatialization_enabled(snd(a), a.b(0)); return Value::None(); });
	G.method("is_spatialization_enabled", {}, "bool", "True when 3D processing is on.", [](Args &a) { return Value::Bool(ma_sound_is_spatialization_enabled(snd(a))); });
	G.method("set_pinned_listener_index", {{"listener", "int"}}, "None", "Always use this listener (instead of the closest one).", [](Args &a) {
		ma_sound *s = snd(a);
		ma_sound_set_pinned_listener_index(s, listenerArg(a, 0, ma_sound_get_engine(s)));
		return Value::None();
	});
	G.method("get_pinned_listener_index", {}, "int", "The pinned listener, or -1.", [](Args &a) {
		ma_uint32 i = ma_sound_get_pinned_listener_index(snd(a));
		return Value::Int(i == MA_LISTENER_INDEX_CLOSEST ? -1 : (long long)i);
	});
	G.method("get_listener_index", {}, "int", "The listener the sound is heard by.", [](Args &a) { return Value::Int(ma_sound_get_listener_index(snd(a))); });
	G.method("set_cone", {{"innerAngle", "float"}, {"outerAngle", "float"}, {"outerGain", "float"}}, "None", "Directional cone in radians: full volume inside innerAngle, outerGain outside outerAngle.", [](Args &a) { ma_sound_set_cone(snd(a), (float)a.f(0), (float)a.f(1), (float)a.f(2)); return Value::None(); });
	G.method("get_cone", {}, "list[float]", "The cone as [innerAngle, outerAngle, outerGain].", [](Args &a) {
		float i = 0, o = 0, g = 0;
		ma_sound_get_cone(snd(a), &i, &o, &g);
		return Value::List({Value::Float(i), Value::Float(o), Value::Float(g)});
	});
	G.method("set_fade_in_pcm_frames", {{"from", "float"}, {"to", "float"}, {"frames", "int"}}, "None", "Fade the volume from one value to another over a number of frames (from -1: from the current volume).", [](Args &a) { ma_sound_set_fade_in_pcm_frames(snd(a), (float)a.f(0), (float)a.f(1), u64(a, 2, "frames")); return Value::None(); });
	G.method("set_fade_in_milliseconds", {{"from", "float"}, {"to", "float"}, {"milliseconds", "int"}}, "None", "Fade the volume over a time.", [](Args &a) { ma_sound_set_fade_in_milliseconds(snd(a), (float)a.f(0), (float)a.f(1), u64(a, 2, "time")); return Value::None(); });
	G.method("get_current_fade_volume", {}, "float", "The fade's volume now.", [](Args &a) { return Value::Float(ma_sound_get_current_fade_volume(snd(a))); });
	G.method("set_start_time_in_pcm_frames", {{"globalTime", "int"}}, "None", "Start when the engine's clock reaches a time in frames.", [](Args &a) { ma_sound_set_start_time_in_pcm_frames(snd(a), u64(a, 0, "time")); return Value::None(); });
	G.method("set_start_time_in_milliseconds", {{"globalTime", "int"}}, "None", "Start when the engine's clock reaches a time in milliseconds.", [](Args &a) { ma_sound_set_start_time_in_milliseconds(snd(a), u64(a, 0, "time")); return Value::None(); });
	G.method("set_stop_time_in_pcm_frames", {{"globalTime", "int"}}, "None", "Stop when the engine's clock reaches a time in frames.", [](Args &a) { ma_sound_set_stop_time_in_pcm_frames(snd(a), u64(a, 0, "time")); return Value::None(); });
	G.method("set_stop_time_in_milliseconds", {{"globalTime", "int"}}, "None", "Stop when the engine's clock reaches a time in milliseconds.", [](Args &a) { ma_sound_set_stop_time_in_milliseconds(snd(a), u64(a, 0, "time")); return Value::None(); });
	G.method("get_time_in_pcm_frames", {}, "int", "The sound's own clock in frames.", [](Args &a) { return Value::Int((long long)ma_sound_get_time_in_pcm_frames(snd(a))); });
	G.method("get_time_in_milliseconds", {}, "int", "The sound's own clock in milliseconds.", [](Args &a) { return Value::Int((long long)ma_sound_get_time_in_milliseconds(snd(a))); });

	Class &S = m.cls("Sound", "A sound played by an engine, from a file (WAV, FLAC, MP3, Ogg Vorbis) or from a data source (Decoder, AudioBuffer, Waveform, Noise, PulseWave). It is stopped and released when the last reference goes.");
	soundClass = &S;
	S.inherits(G);
	S.ctor({{"engine", "Engine"}, {"source", "str | DataSource"}, {"options?", "dict"}}, "options: \"group\" (a SoundGroup), \"stream\" (read the file while playing instead of loading it), \"decode\" (decode the whole file when loading), \"async\" (load in the background), \"looping\", \"noSpatialization\", \"noPitch\", \"volume\".", [](Args &a) -> void * {
		auto e = engineArg(a, 0);
		Opts o(a, 2, "Audio.Sound");
		Value group = o.v("group");
		ma_uint32 flags = (o.b("stream", false) ? MA_SOUND_FLAG_STREAM : 0) | (o.b("decode", false) ? MA_SOUND_FLAG_DECODE : 0) | (o.b("async", false) ? MA_SOUND_FLAG_ASYNC : 0) |
								(o.b("noSpatialization", false) ? MA_SOUND_FLAG_NO_SPATIALIZATION : 0) | (o.b("noPitch", false) ? MA_SOUND_FLAG_NO_PITCH : 0);
		bool looping = o.b("looping", false);
		double volume = o.f("volume", 1.0);
		o.done("group, stream, decode, async, looping, noSpatialization, noPitch, volume");
		auto b = std::make_shared<SoundBox>();
		ma_sound *pg = nullptr;
		if (group.type != ValueType::NONE) {
			ResP gr = resOf(group, *groupClass, a.line, a.col);
			pg = &static_cast<SoundBox *>(gr.get())->obj;
			b->deps.push_back(gr);
		}
		if (a.v(1).type == ValueType::STRING)
			check(ma_sound_init_from_file(&e->obj, a.s(1).c_str(), flags, pg, nullptr, &b->obj), a, "Audio.Sound");
		else {
			ResP src = resOf(a.v(1), *sourceClass, a.line, a.col);
			check(ma_sound_init_from_data_source(&e->obj, src->source(), flags, pg, &b->obj), a, "Audio.Sound");
			b->deps.push_back(src);
		}
		b->deps.push_back(e);
		b->live = true;
		b->fin = ma_sound_uninit;
		ma_sound_set_looping(&b->obj, looping);
		ma_sound_set_volume(&b->obj, (float)volume);
		return new ResP(b);
	});
	S.method("copy", {{"options?", "dict"}}, "Sound", "A new sound that shares this one's loaded data (cheap for a file loaded whole). options: \"group\", \"noSpatialization\", \"noPitch\".", [](Args &a) {
		ResP me = selfRes(a);
		auto *src = static_cast<SoundBox *>(me.get());
		Opts o(a, 0, "Audio.Sound.copy");
		Value group = o.v("group");
		ma_uint32 flags = (o.b("noSpatialization", false) ? MA_SOUND_FLAG_NO_SPATIALIZATION : 0) | (o.b("noPitch", false) ? MA_SOUND_FLAG_NO_PITCH : 0);
		o.done("group, noSpatialization, noPitch");
		auto b = std::make_shared<SoundBox>();
		ma_sound *pg = nullptr;
		if (group.type != ValueType::NONE) {
			ResP gr = resOf(group, *groupClass, a.line, a.col);
			pg = &static_cast<SoundBox *>(gr.get())->obj;
			b->deps.push_back(gr);
		}
		check(ma_sound_init_copy(ma_sound_get_engine(&src->obj), &src->obj, flags, pg, &b->obj), a, "Audio.Sound.copy");
		b->deps = src->deps; // the engine and the data source
		b->deps.push_back(me);
		b->live = true;
		b->fin = ma_sound_uninit;
		return made(*soundClass, b);
	});
	S.method("set_looping", {{"on", "bool"}}, "None", "Start again at the end.", [](Args &a) { ma_sound_set_looping(snd(a), a.b(0)); return Value::None(); });
	S.method("is_looping", {}, "bool", "True when looping.", [](Args &a) { return Value::Bool(ma_sound_is_looping(snd(a))); });
	S.method("at_end", {}, "bool", "True when the sound has played to its end.", [](Args &a) { return Value::Bool(ma_sound_at_end(snd(a))); });
	S.method("seek_to_pcm_frame", {{"frame", "int"}}, "None", "Move to a frame.", [](Args &a) { check(ma_sound_seek_to_pcm_frame(snd(a), u64(a, 0, "frame")), a, "Audio.Sound.seek_to_pcm_frame"); return Value::None(); });
	S.method("seek_to_second", {{"seconds", "float"}}, "None", "Move to a time.", [](Args &a) {
		if (a.f(0) < 0)
			throw ValueError("Audio.Sound.seek_to_second: seconds must not be negative", a.line, a.col);
		check(ma_sound_seek_to_second(snd(a), (float)a.f(0)), a, "Audio.Sound.seek_to_second");
		return Value::None();
	});
	S.method("get_cursor_in_pcm_frames", {}, "int", "The playing position in frames.", [](Args &a) {
		ma_uint64 c = 0;
		check(ma_sound_get_cursor_in_pcm_frames(snd(a), &c), a, "Audio.Sound.get_cursor_in_pcm_frames");
		return Value::Int((long long)c);
	});
	S.method("get_cursor_in_seconds", {}, "float", "The playing position in seconds.", [](Args &a) {
		float c = 0;
		check(ma_sound_get_cursor_in_seconds(snd(a), &c), a, "Audio.Sound.get_cursor_in_seconds");
		return Value::Float(c);
	});
	S.method("get_length_in_pcm_frames", {}, "int", "Length in frames (0 when unknown, as for some streams).", [](Args &a) {
		ma_uint64 c = 0;
		check(ma_sound_get_length_in_pcm_frames(snd(a), &c), a, "Audio.Sound.get_length_in_pcm_frames");
		return Value::Int((long long)c);
	});
	S.method("get_length_in_seconds", {}, "float", "Length in seconds.", [](Args &a) {
		float c = 0;
		check(ma_sound_get_length_in_seconds(snd(a), &c), a, "Audio.Sound.get_length_in_seconds");
		return Value::Float(c);
	});
	S.method("get_data_format", {}, "dict", "{\"format\", \"channels\", \"sampleRate\"} of the sound's data.", [](Args &a) {
		ma_format f;
		ma_uint32 ch = 0, sr = 0;
		check(ma_sound_get_data_format(snd(a), &f, &ch, &sr, nullptr, 0), a, "Audio.Sound.get_data_format");
		return dictOf({{"format", Value::String(formatName(f))}, {"channels", Value::Int(ch)}, {"sampleRate", Value::Int(sr)}});
	});
	S.method("stop_with_fade_in_pcm_frames", {{"frames", "int"}}, "None", "Fade out over a number of frames, then stop.", [](Args &a) { check(ma_sound_stop_with_fade_in_pcm_frames(snd(a), u64(a, 0, "frames")), a, "Audio.Sound.stop_with_fade_in_pcm_frames"); return Value::None(); });
	S.method("stop_with_fade_in_milliseconds", {{"milliseconds", "int"}}, "None", "Fade out over a time, then stop.", [](Args &a) { check(ma_sound_stop_with_fade_in_milliseconds(snd(a), u64(a, 0, "time")), a, "Audio.Sound.stop_with_fade_in_milliseconds"); return Value::None(); });
	S.method("set_fade_start_in_pcm_frames", {{"from", "float"}, {"to", "float"}, {"frames", "int"}, {"globalTime", "int"}}, "None", "A fade that begins when the engine's clock reaches a time in frames.", [](Args &a) { ma_sound_set_fade_start_in_pcm_frames(snd(a), (float)a.f(0), (float)a.f(1), u64(a, 2, "frames"), u64(a, 3, "time")); return Value::None(); });
	S.method("set_fade_start_in_milliseconds", {{"from", "float"}, {"to", "float"}, {"milliseconds", "int"}, {"globalTime", "int"}}, "None", "A fade that begins when the engine's clock reaches a time in milliseconds.", [](Args &a) { ma_sound_set_fade_start_in_milliseconds(snd(a), (float)a.f(0), (float)a.f(1), u64(a, 2, "time"), u64(a, 3, "time")); return Value::None(); });
	S.method("set_stop_time_with_fade_in_pcm_frames", {{"globalTime", "int"}, {"fadeFrames", "int"}}, "None", "Fade out and stop at a time on the engine's clock (frames).", [](Args &a) { ma_sound_set_stop_time_with_fade_in_pcm_frames(snd(a), u64(a, 0, "time"), u64(a, 1, "frames")); return Value::None(); });
	S.method("set_stop_time_with_fade_in_milliseconds", {{"globalTime", "int"}, {"fadeMilliseconds", "int"}}, "None", "Fade out and stop at a time on the engine's clock (milliseconds).", [](Args &a) { ma_sound_set_stop_time_with_fade_in_milliseconds(snd(a), u64(a, 0, "time"), u64(a, 1, "time")); return Value::None(); });
	S.method("reset_start_time", {}, "None", "Forget a scheduled start.", [](Args &a) { ma_sound_reset_start_time(snd(a)); return Value::None(); });
	S.method("reset_stop_time", {}, "None", "Forget a scheduled stop.", [](Args &a) { ma_sound_reset_stop_time(snd(a)); return Value::None(); });
	S.method("reset_fade", {}, "None", "Forget a fade.", [](Args &a) { ma_sound_reset_fade(snd(a)); return Value::None(); });
	S.method("reset_stop_time_and_fade", {}, "None", "Forget a scheduled stop and its fade.", [](Args &a) { ma_sound_reset_stop_time_and_fade(snd(a)); return Value::None(); });
	S.method("set_end_callback", {{"handler", "function | None"}}, "None", "Call handler() after the sound reaches its end. It runs on the program's thread, from Audio.poll() (and from Engine.read_pcm_frames).", [](Args &a) {
		ResP me = selfRes(a);
		auto *b = static_cast<SoundBox *>(me.get());
		if (!a.has(0)) {
			check(ma_sound_set_end_callback(&b->obj, nullptr, nullptr), a, "Audio.Sound.set_end_callback");
			b->end.reset();
			return Value::None();
		}
		auto w = std::make_shared<EndWatch>();
		w->fn = a.v(0);
		w->sound = me;
		w->me = w;
		check(ma_sound_set_end_callback(&b->obj, [](void *user, ma_sound *) { queueEnd(static_cast<EndWatch *>(user)); }, w.get()), a, "Audio.Sound.set_end_callback");
		b->end = w;
		return Value::None();
	});

	// ---------------------------------------------------------------------------------------- effect nodes
	struct FilterSpec {
		const char *name, *doc;
	};
	auto rate = [](Box<ma_engine> *e) { return ma_engine_get_sample_rate(&e->obj); };
	auto attachToEndpoint = [](ma_node *n, Box<ma_engine> *e) { ma_node_attach_output_bus(n, 0, ma_engine_get_endpoint(&e->obj), 0); };
	auto graph = [](Box<ma_engine> *e) { return ma_engine_get_node_graph(&e->obj); };
	auto chArg = [](Args &a, size_t i) {
		if (a.i(i) < 1 || a.i(i) > MA_MAX_CHANNELS)
			throw ValueError("Audio: channels must be from 1 to " + std::to_string(MA_MAX_CHANNELS), a.line, a.col);
		return (ma_uint32)a.i(i);
	};
	const char *nodeDoc = " It is attached to the engine's endpoint when made; attach sounds to it with Sound.attach_output_bus(0, node, 0).";
#define EFFECT_NODE(Cls, T, params, doc, init, uninit)                                                       \
	Class &Cls##_c = m.cls(#Cls, std::string(doc) + nodeDoc);                                                \
	Cls##_c.inherits(N);                                                                                     \
	{                                                                                                        \
		Cls##_c.ctor(params, doc, [=](Args &a) -> void * {                                                   \
			auto e = engineArg(a, 0);                                                                        \
			auto b = std::make_shared<NodeBox<T>>();                                                         \
			init;                                                                                            \
			b->live = true;                                                                                  \
			b->fin = [](T *x) { uninit(x, nullptr); };                                                       \
			b->deps.push_back(e);                                                                            \
			attachToEndpoint((ma_node *)&b->obj, e.get());                                                   \
			return new ResP(b);                                                                              \
		});                                                                                                  \
	}
	EFFECT_NODE(SplitterNode, ma_splitter_node, (std::vector<Param>{{"engine", "Engine"}, {"channels", "int"}, {"outputs?", "int"}}), "Copies its input to several output buses (default 2), each with its own destination and volume.", {
		ma_splitter_node_config c = ma_splitter_node_config_init(chArg(a, 1));
		if (a.has(2)) { if (a.i(2) < 1 || a.i(2) > MA_MAX_NODE_BUS_COUNT) throw ValueError("Audio.SplitterNode: outputs must be from 1 to " + std::to_string(MA_MAX_NODE_BUS_COUNT), a.line, a.col); c.outputBusCount = (ma_uint32)a.i(2); }
		check(ma_splitter_node_init(graph(e.get()), &c, nullptr, &b->obj), a, "Audio.SplitterNode"); }, ma_splitter_node_uninit)
	EFFECT_NODE(BiquadNode, ma_biquad_node, (std::vector<Param>{{"engine", "Engine"}, {"channels", "int"}, {"b0", "float"}, {"b1", "float"}, {"b2", "float"}, {"a0", "float"}, {"a1", "float"}, {"a2", "float"}}), "A biquad filter with the six coefficients given.", {
		ma_biquad_node_config c = ma_biquad_node_config_init(chArg(a, 1), (float)a.f(2), (float)a.f(3), (float)a.f(4), (float)a.f(5), (float)a.f(6), (float)a.f(7));
		check(ma_biquad_node_init(graph(e.get()), &c, nullptr, &b->obj), a, "Audio.BiquadNode"); }, ma_biquad_node_uninit)
	EFFECT_NODE(LpfNode, ma_lpf_node, (std::vector<Param>{{"engine", "Engine"}, {"channels", "int"}, {"cutoff", "float"}, {"order?", "int"}}), "A low-pass filter: cutoff in Hz, order 1 to 8 (default 2).", {
		ma_lpf_node_config c = ma_lpf_node_config_init(chArg(a, 1), rate(e.get()), a.f(2), a.has(3) ? (ma_uint32)a.i(3) : 2);
		check(ma_lpf_node_init(graph(e.get()), &c, nullptr, &b->obj), a, "Audio.LpfNode"); }, ma_lpf_node_uninit)
	EFFECT_NODE(HpfNode, ma_hpf_node, (std::vector<Param>{{"engine", "Engine"}, {"channels", "int"}, {"cutoff", "float"}, {"order?", "int"}}), "A high-pass filter: cutoff in Hz, order 1 to 8 (default 2).", {
		ma_hpf_node_config c = ma_hpf_node_config_init(chArg(a, 1), rate(e.get()), a.f(2), a.has(3) ? (ma_uint32)a.i(3) : 2);
		check(ma_hpf_node_init(graph(e.get()), &c, nullptr, &b->obj), a, "Audio.HpfNode"); }, ma_hpf_node_uninit)
	EFFECT_NODE(BpfNode, ma_bpf_node, (std::vector<Param>{{"engine", "Engine"}, {"channels", "int"}, {"cutoff", "float"}, {"order?", "int"}}), "A band-pass filter around a frequency in Hz, order 2 to 8 (default 2, even).", {
		ma_bpf_node_config c = ma_bpf_node_config_init(chArg(a, 1), rate(e.get()), a.f(2), a.has(3) ? (ma_uint32)a.i(3) : 2);
		check(ma_bpf_node_init(graph(e.get()), &c, nullptr, &b->obj), a, "Audio.BpfNode"); }, ma_bpf_node_uninit)
	EFFECT_NODE(NotchNode, ma_notch_node, (std::vector<Param>{{"engine", "Engine"}, {"channels", "int"}, {"q", "float"}, {"frequency", "float"}}), "A notch filter that removes a frequency (Hz); q sets its width.", {
		ma_notch_node_config c = ma_notch_node_config_init(chArg(a, 1), rate(e.get()), a.f(2), a.f(3));
		check(ma_notch_node_init(graph(e.get()), &c, nullptr, &b->obj), a, "Audio.NotchNode"); }, ma_notch_node_uninit)
	EFFECT_NODE(PeakNode, ma_peak_node, (std::vector<Param>{{"engine", "Engine"}, {"channels", "int"}, {"gainDB", "float"}, {"q", "float"}, {"frequency", "float"}}), "A peaking equalizer: boosts or cuts gainDB around a frequency.", {
		ma_peak_node_config c = ma_peak_node_config_init(chArg(a, 1), rate(e.get()), a.f(2), a.f(3), a.f(4));
		check(ma_peak_node_init(graph(e.get()), &c, nullptr, &b->obj), a, "Audio.PeakNode"); }, ma_peak_node_uninit)
	EFFECT_NODE(LoshelfNode, ma_loshelf_node, (std::vector<Param>{{"engine", "Engine"}, {"channels", "int"}, {"gainDB", "float"}, {"slope", "float"}, {"frequency", "float"}}), "A low-shelf equalizer: boosts or cuts below a frequency.", {
		ma_loshelf_node_config c = ma_loshelf_node_config_init(chArg(a, 1), rate(e.get()), a.f(2), a.f(3), a.f(4));
		check(ma_loshelf_node_init(graph(e.get()), &c, nullptr, &b->obj), a, "Audio.LoshelfNode"); }, ma_loshelf_node_uninit)
	EFFECT_NODE(HishelfNode, ma_hishelf_node, (std::vector<Param>{{"engine", "Engine"}, {"channels", "int"}, {"gainDB", "float"}, {"slope", "float"}, {"frequency", "float"}}), "A high-shelf equalizer: boosts or cuts above a frequency.", {
		ma_hishelf_node_config c = ma_hishelf_node_config_init(chArg(a, 1), rate(e.get()), a.f(2), a.f(3), a.f(4));
		check(ma_hishelf_node_init(graph(e.get()), &c, nullptr, &b->obj), a, "Audio.HishelfNode"); }, ma_hishelf_node_uninit)
	EFFECT_NODE(DelayNode, ma_delay_node, (std::vector<Param>{{"engine", "Engine"}, {"channels", "int"}, {"delayFrames", "int"}, {"decay", "float"}}), "An echo: the input comes back after delayFrames, each repeat decay times quieter.", {
		if (a.i(2) < 1) throw ValueError("Audio.DelayNode: delayFrames must be at least 1", a.line, a.col);
		ma_delay_node_config c = ma_delay_node_config_init(chArg(a, 1), rate(e.get()), (ma_uint32)a.i(2), (float)a.f(3));
		check(ma_delay_node_init(graph(e.get()), &c, nullptr, &b->obj), a, "Audio.DelayNode"); }, ma_delay_node_uninit)
#undef EFFECT_NODE
	// filter nodes take new settings without being rebuilt
	auto engineRate = [](Args &a) -> ma_uint32 {
		for (auto &d : selfRes(a)->deps)
			if (auto *e = dynamic_cast<Box<ma_engine> *>(static_cast<Res *>(d.get())))
				return ma_engine_get_sample_rate(&e->obj);
		return 48000;
	};
	auto nodeChannels = [](Args &a) { return ma_node_get_output_channels(nodeOf(a), 0); };
	// the order of a filter is fixed when it is made (miniaudio cannot change it): reinit keeps it
	LpfNode_c.method("reinit", {{"cutoff", "float"}}, "None", "New cutoff (the order stays).", [=](Args &a) {
		ma_lpf_node *n = self<ma_lpf_node>(a);
		ma_lpf_config c = ma_lpf_config_init(ma_format_f32, nodeChannels(a), engineRate(a), a.f(0), n->lpf.lpf1Count + 2 * n->lpf.lpf2Count);
		check(ma_lpf_node_reinit(&c, n), a, "Audio.LpfNode.reinit");
		return Value::None();
	});
	HpfNode_c.method("reinit", {{"cutoff", "float"}}, "None", "New cutoff (the order stays).", [=](Args &a) {
		ma_hpf_node *n = self<ma_hpf_node>(a);
		ma_hpf_config c = ma_hpf_config_init(ma_format_f32, nodeChannels(a), engineRate(a), a.f(0), n->hpf.hpf1Count + 2 * n->hpf.hpf2Count);
		check(ma_hpf_node_reinit(&c, n), a, "Audio.HpfNode.reinit");
		return Value::None();
	});
	BpfNode_c.method("reinit", {{"cutoff", "float"}}, "None", "New frequency (the order stays).", [=](Args &a) {
		ma_bpf_node *n = self<ma_bpf_node>(a);
		ma_bpf_config c = ma_bpf_config_init(ma_format_f32, nodeChannels(a), engineRate(a), a.f(0), 2 * n->bpf.bpf2Count);
		check(ma_bpf_node_reinit(&c, n), a, "Audio.BpfNode.reinit");
		return Value::None();
	});
	NotchNode_c.method("reinit", {{"q", "float"}, {"frequency", "float"}}, "None", "New width and frequency.", [=](Args &a) {
		ma_notch_config c = ma_notch2_config_init(ma_format_f32, nodeChannels(a), engineRate(a), a.f(0), a.f(1));
		check(ma_notch_node_reinit(&c, self<ma_notch_node>(a)), a, "Audio.NotchNode.reinit");
		return Value::None();
	});
	PeakNode_c.method("reinit", {{"gainDB", "float"}, {"q", "float"}, {"frequency", "float"}}, "None", "New gain, width and frequency.", [=](Args &a) {
		ma_peak_config c = ma_peak2_config_init(ma_format_f32, nodeChannels(a), engineRate(a), a.f(0), a.f(1), a.f(2));
		check(ma_peak_node_reinit(&c, self<ma_peak_node>(a)), a, "Audio.PeakNode.reinit");
		return Value::None();
	});
	LoshelfNode_c.method("reinit", {{"gainDB", "float"}, {"slope", "float"}, {"frequency", "float"}}, "None", "New gain, slope and frequency.", [=](Args &a) {
		ma_loshelf_config c = ma_loshelf2_config_init(ma_format_f32, nodeChannels(a), engineRate(a), a.f(0), a.f(1), a.f(2));
		check(ma_loshelf_node_reinit(&c, self<ma_loshelf_node>(a)), a, "Audio.LoshelfNode.reinit");
		return Value::None();
	});
	HishelfNode_c.method("reinit", {{"gainDB", "float"}, {"slope", "float"}, {"frequency", "float"}}, "None", "New gain, slope and frequency.", [=](Args &a) {
		ma_hishelf_config c = ma_hishelf2_config_init(ma_format_f32, nodeChannels(a), engineRate(a), a.f(0), a.f(1), a.f(2));
		check(ma_hishelf_node_reinit(&c, self<ma_hishelf_node>(a)), a, "Audio.HishelfNode.reinit");
		return Value::None();
	});
	BiquadNode_c.method("reinit", {{"b0", "float"}, {"b1", "float"}, {"b2", "float"}, {"a0", "float"}, {"a1", "float"}, {"a2", "float"}}, "None", "New coefficients.", [=](Args &a) {
		ma_biquad_config c = ma_biquad_config_init(ma_format_f32, nodeChannels(a), a.f(0), a.f(1), a.f(2), a.f(3), a.f(4), a.f(5));
		check(ma_biquad_node_reinit(&c, self<ma_biquad_node>(a)), a, "Audio.BiquadNode.reinit");
		return Value::None();
	});
	Class *D = &DelayNode_c;
	D->method("set_wet", {{"value", "float"}}, "None", "Level of the echo.", [](Args &a) { ma_delay_node_set_wet(self<ma_delay_node>(a), (float)a.f(0)); return Value::None(); });
	D->method("get_wet", {}, "float", "Level of the echo.", [](Args &a) { return Value::Float(ma_delay_node_get_wet(self<ma_delay_node>(a))); });
	D->method("set_dry", {{"value", "float"}}, "None", "Level of the original.", [](Args &a) { ma_delay_node_set_dry(self<ma_delay_node>(a), (float)a.f(0)); return Value::None(); });
	D->method("get_dry", {}, "float", "Level of the original.", [](Args &a) { return Value::Float(ma_delay_node_get_dry(self<ma_delay_node>(a))); });
	D->method("set_decay", {{"value", "float"}}, "None", "How much quieter each repeat is (0 to 1).", [](Args &a) { ma_delay_node_set_decay(self<ma_delay_node>(a), (float)a.f(0)); return Value::None(); });
	D->method("get_decay", {}, "float", "How much quieter each repeat is.", [](Args &a) { return Value::Float(ma_delay_node_get_decay(self<ma_delay_node>(a))); });
}
} // namespace yaudio
