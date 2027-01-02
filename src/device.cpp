// Devices: playback, capture, full duplex and loopback on any backend, and the list of devices.
// The device's callback runs on its own audio thread and never touches y--: playback takes samples from a ring
// buffer the program fills with write(), capture puts them in one the program empties with read().
#include "core.hpp"

namespace yaudio {
const EnumTable<ma_backend> BACKENDS{
	{"wasapi", ma_backend_wasapi}, {"dsound", ma_backend_dsound}, {"winmm", ma_backend_winmm}, {"coreaudio", ma_backend_coreaudio}, {"sndio", ma_backend_sndio},
	{"audio4", ma_backend_audio4}, {"oss", ma_backend_oss}, {"pulseaudio", ma_backend_pulseaudio}, {"alsa", ma_backend_alsa}, {"jack", ma_backend_jack},
	{"aaudio", ma_backend_aaudio}, {"opensl", ma_backend_opensl}, {"webaudio", ma_backend_webaudio}, {"null", ma_backend_null}};
const EnumTable<ma_device_type> TYPES{{"playback", ma_device_type_playback}, {"capture", ma_device_type_capture}, {"duplex", ma_device_type_duplex}, {"loopback", ma_device_type_loopback}};
const EnumTable<ma_device_state> STATES{{"uninitialized", ma_device_state_uninitialized}, {"stopped", ma_device_state_stopped}, {"started", ma_device_state_started}, {"starting", ma_device_state_starting}, {"stopping", ma_device_state_stopping}};

struct ContextBox : Box<ma_context> {};
static std::shared_ptr<ContextBox> makeContext(Args &a, const Value &backends, const std::string &fn) {
	std::vector<ma_backend> list;
	if (backends.type == ValueType::INT)
		list.push_back(enumOf(backends.asInt(), BACKENDS, a, fn, "backend"));
	else if (backends.type == ValueType::LIST)
		for (const auto &e : static_cast<ListObject *>(backends.ref.get())->elements)
			list.push_back(enumOf(e.type == ValueType::INT ? e.asInt() : -1, BACKENDS, a, fn, "backend"));
	auto b = std::make_shared<ContextBox>();
	ma_context_config c = ma_context_config_init();
	check(ma_context_init(list.empty() ? nullptr : list.data(), (ma_uint32)list.size(), &c, &b->obj), a, fn);
	b->live = true;
	b->fin = [](ma_context *x) { ma_context_uninit(x); };
	return b;
}
static Value deviceList(ma_device_info *infos, ma_uint32 n) {
	std::vector<Value> out;
	for (ma_uint32 i = 0; i < n; i++)
		out.push_back(dictOf({{"name", Value::String(infos[i].name)}, {"is_default", Value::Bool(infos[i].isDefault)}, {"index", Value::Int(i)}}));
	return Value::List(out);
}

struct DeviceBox : Box<ma_device> {
	std::shared_ptr<ContextBox> ctx;
	ma_pcm_rb out{}, in{}; // playback queue (program -> device), capture queue (device -> program)
	bool hasOut = false, hasIn = false;
	ma_uint32 outCh = 0, inCh = 0;
	std::atomic<unsigned long long> underruns{0}, overruns{0};
	~DeviceBox() override {
		if (live) { // the device first: its thread must stop before the queues go
			ma_device_uninit(&obj);
			live = false;
		}
		if (hasOut)
			ma_pcm_rb_uninit(&out);
		if (hasIn)
			ma_pcm_rb_uninit(&in);
	}
};
// on the audio thread
static void dataCallback(ma_device *dev, void *output, const void *input, ma_uint32 frames) {
	auto *b = static_cast<DeviceBox *>(dev->pUserData);
	if (output && b->hasOut) {
		ma_uint32 done = 0;
		while (done < frames) {
			ma_uint32 n = frames - done;
			void *p = nullptr;
			if (ma_pcm_rb_acquire_read(&b->out, &n, &p) != MA_SUCCESS || n == 0)
				break;
			memcpy((float *)output + done * b->outCh, p, n * b->outCh * sizeof(float));
			ma_pcm_rb_commit_read(&b->out, n);
			done += n;
		}
		if (done < frames) // nothing queued: silence (the buffer is cleared by miniaudio)
			b->underruns += frames - done;
	}
	if (input && b->hasIn) {
		ma_uint32 done = 0;
		while (done < frames) {
			ma_uint32 n = frames - done;
			void *p = nullptr;
			if (ma_pcm_rb_acquire_write(&b->in, &n, &p) != MA_SUCCESS || n == 0)
				break;
			memcpy(p, (const float *)input + done * b->inCh, n * b->inCh * sizeof(float));
			ma_pcm_rb_commit_write(&b->in, n);
			done += n;
		}
		if (done < frames)
			b->overruns += frames - done;
	}
}

void registerDevice(Module &m) {
	defEnum(m, "Backend", "An audio backend (a way to reach the sound hardware). NULL plays and records nothing.", BACKENDS);
	defEnum(m, "DeviceType", "What a device does: plays, captures, both, or captures what the system plays.", TYPES);
	defEnum(m, "DeviceState", "The state of a Device.", STATES);
	Class &C = m.cls("Context", "The audio system: which backend is used, and the devices it has.");
	C.resource(releaseRes);
	C.staticFn("get_backend_name", {{"backend", "Backend"}}, "str", "The display name of a backend, such as \"PulseAudio\".", [](Args &a) { return Value::String(ma_get_backend_name(enumOf(a.i(0), BACKENDS, a, "Audio.get_backend_name", "backend"))); });
	C.ctor({{"backends?", "Backend | list[Backend]"}}, "A context on the first backend that works, or on those named, in order (Backend.PULSEAUDIO, Backend.ALSA, Backend.NULL for no hardware, ...).", [](Args &a) -> void * {
		return new ResP(makeContext(a, a.has(0) ? a.v(0) : Value::None(), "Audio.Context"));
	});
	C.method("get_backend", {}, "Backend", "The backend in use.", [](Args &a) { return enumValue(self<ma_context>(a)->backend); });
	C.method("get_devices", {}, "dict[str, list[dict[str, int | str | bool]]]", "{\"playback\": [...], \"capture\": [...]}, each device a dict {\"name\", \"is_default\", \"index\"}.", [](Args &a) {
		ma_device_info *pi = nullptr, *ci = nullptr;
		ma_uint32 pn = 0, cn = 0;
		check(ma_context_get_devices(self<ma_context>(a), &pi, &pn, &ci, &cn), a, "Audio.Context.get_devices");
		return dictOf({{"playback", deviceList(pi, pn)}, {"capture", deviceList(ci, cn)}});
	});
	C.method("is_loopback_supported", {}, "bool", "True when the backend can capture what is being played.", [](Args &a) { return Value::Bool(ma_context_is_loopback_supported(self<ma_context>(a))); });
	C.staticFn("get_enabled_backends", {}, "list[Backend]", "The backends compiled into this library for this system.", [](Args &) {
		ma_backend list[ma_backend_null + 1];
		size_t n = 0;
		ma_get_enabled_backends(list, sizeof list / sizeof list[0], &n);
		std::vector<Value> out;
		for (size_t i = 0; i < n; i++)
			out.push_back(enumValue(list[i]));
		return Value::List(out);
	});

	Class &D = m.cls("Device", "A playback, capture, duplex or loopback device. Playback plays what write() queues; capture keeps what it hears for read(). The device stops and closes when it goes.");
	D.resource(releaseRes);
	D.ctor({{"type", "DeviceType"}, {"options?", "dict"}, {"%channels", "int"}, {"%capture_channels", "int"}, {"%sample_rate", "int"}, {"%buffer_frames", "int"}, {"%period_frames", "int"}, {"%backends", "Backend | list[Backend]"}, {"%playback_device", "int"}, {"%capture_device", "int"}}, "type: DeviceType.PLAYBACK, CAPTURE, DUPLEX (both) or LOOPBACK (capture what the system plays). options: \"channels\" (default 2), \"capture_channels\" (default: channels), \"sample_rate\" (default 48000), \"buffer_frames\" (size of each queue, default 1 second), \"period_frames\", \"backends\" (as for Context, Backend members), \"playback_device\", \"capture_device\" (the index from Context.get_devices for those backends).", [](Args &a) -> void * {
		const std::string fn = "Audio.Device";
		ma_device_type type = enumOf(a.i(0), TYPES, a, fn, "device type");
		Opts o(a, 1, fn);
		ma_uint32 ch = (ma_uint32)o.i("channels", 2), inCh = (ma_uint32)o.i("capture_channels", ch), sr = (ma_uint32)o.i("sample_rate", 48000);
		ma_uint32 bufferFrames = (ma_uint32)o.i("buffer_frames", sr), period = (ma_uint32)o.i("period_frames", 0);
		Value backends = o.v("backends");
		long long pIdx = o.i("playback_device", -1), cIdx = o.i("capture_device", -1);
		o.done("channels, capture_channels, sample_rate, buffer_frames, period_frames, backends, playback_device, capture_device");
		if (ch < 1 || ch > MA_MAX_CHANNELS || inCh < 1 || inCh > MA_MAX_CHANNELS)
			throw ValueError(fn + ": channels must be from 1 to " + std::to_string(MA_MAX_CHANNELS), a.line, a.col);
		if (sr < 8000 || sr > 384000 || bufferFrames < 1)
			throw ValueError(fn + ": sample_rate must be from 8000 to 384000 and buffer_frames at least 1", a.line, a.col);
		auto b = std::make_shared<DeviceBox>();
		b->ctx = makeContext(a, backends, fn);
		ma_device_info *pi = nullptr, *ci = nullptr;
		ma_uint32 pn = 0, cn = 0;
		if (pIdx >= 0 || cIdx >= 0) {
			check(ma_context_get_devices(&b->ctx->obj, &pi, &pn, &ci, &cn), a, fn);
			if (pIdx >= (long long)pn || cIdx >= (long long)cn)
				throw IndexError(fn + ": no device with that index (" + std::to_string(pn) + " playback, " + std::to_string(cn) + " capture)", a.line, a.col);
		}
		ma_device_config c = ma_device_config_init(type);
		c.sampleRate = sr;
		c.periodSizeInFrames = period;
		c.playback.format = c.capture.format = ma_format_f32;
		c.playback.channels = ch;
		c.capture.channels = inCh;
		if (pIdx >= 0)
			c.playback.pDeviceID = &pi[pIdx].id;
		if (cIdx >= 0)
			c.capture.pDeviceID = &ci[cIdx].id;
		c.dataCallback = dataCallback;
		c.pUserData = b.get();
		if (type == ma_device_type_playback || type == ma_device_type_duplex) {
			check(ma_pcm_rb_init(ma_format_f32, ch, bufferFrames, nullptr, nullptr, &b->out), a, fn);
			b->hasOut = true;
			b->outCh = ch;
		}
		if (type != ma_device_type_playback) {
			check(ma_pcm_rb_init(ma_format_f32, inCh, bufferFrames, nullptr, nullptr, &b->in), a, fn);
			b->hasIn = true;
			b->inCh = inCh;
		}
		check(ma_device_init(&b->ctx->obj, &c, &b->obj), a, fn);
		b->live = true;
		return new ResP(b);
	});
	auto dev = [](Args &a) { return selfBox<ma_device>(a) ? static_cast<DeviceBox *>(selfRes(a).get()) : nullptr; };
	D.method("start", {}, "None", "Start the device's audio thread.", [dev](Args &a) { check(ma_device_start(&dev(a)->obj), a, "Audio.Device.start"); return Value::None(); });
	D.method("stop", {}, "None", "Stop the device.", [dev](Args &a) { check(ma_device_stop(&dev(a)->obj), a, "Audio.Device.stop"); return Value::None(); });
	D.method("is_started", {}, "bool", "True while running.", [dev](Args &a) { return Value::Bool(ma_device_is_started(&dev(a)->obj)); });
	D.method("get_state", {}, "DeviceState", "A DeviceState member.", [dev](Args &a) { return enumValue(ma_device_get_state(&dev(a)->obj)); });
	D.method("write", {{"samples", "list[float]"}}, "int", "Queue interleaved samples for playback; returns how many frames fitted (the rest did not: wait and write it again).", [dev](Args &a) {
		DeviceBox *b = dev(a);
		if (!b->hasOut)
			throw ValueError("Audio.Device.write: this device does not play", a.line, a.col);
		std::vector<float> s = samplesOf(a.v(0), a, "Audio.Device.write");
		if (s.size() % b->outCh)
			throw ValueError("Audio.Device.write: the number of samples is not a multiple of the channels (" + std::to_string(b->outCh) + ")", a.line, a.col);
		ma_uint32 frames = (ma_uint32)(s.size() / b->outCh), done = 0;
		while (done < frames) {
			ma_uint32 n = frames - done;
			void *p = nullptr;
			if (ma_pcm_rb_acquire_write(&b->out, &n, &p) != MA_SUCCESS || n == 0)
				break;
			memcpy(p, s.data() + done * b->outCh, n * b->outCh * sizeof(float));
			ma_pcm_rb_commit_write(&b->out, n);
			done += n;
		}
		return Value::Int(done);
	});
	D.method("read", {{"max_frames?", "int"}}, "list[float]", "Take captured samples (interleaved), up to max_frames (default: all that are waiting).", [dev](Args &a) {
		DeviceBox *b = dev(a);
		if (!b->hasIn)
			throw ValueError("Audio.Device.read: this device does not capture", a.line, a.col);
		ma_uint32 want = ma_pcm_rb_available_read(&b->in);
		if (a.has(0)) {
			if (a.i(0) < 0)
				throw ValueError("Audio.Device.read: max_frames must not be negative", a.line, a.col);
			want = std::min(want, (ma_uint32)a.i(0));
		}
		std::vector<float> out;
		out.reserve(want * b->inCh);
		while (want > 0) {
			ma_uint32 n = want;
			void *p = nullptr;
			if (ma_pcm_rb_acquire_read(&b->in, &n, &p) != MA_SUCCESS || n == 0)
				break;
			out.insert(out.end(), (float *)p, (float *)p + n * b->inCh);
			ma_pcm_rb_commit_read(&b->in, n);
			want -= n;
		}
		return samplesValue(out.data(), out.size());
	});
	D.method("get_queued_frames", {}, "int", "Frames queued for playback and not yet played.", [dev](Args &a) {
		DeviceBox *b = dev(a);
		return Value::Int(b->hasOut ? ma_pcm_rb_available_read(&b->out) : 0);
	});
	D.method("get_free_frames", {}, "int", "Frames that write() can take now.", [dev](Args &a) {
		DeviceBox *b = dev(a);
		return Value::Int(b->hasOut ? ma_pcm_rb_available_write(&b->out) : 0);
	});
	D.method("get_captured_frames", {}, "int", "Frames captured and not yet read.", [dev](Args &a) {
		DeviceBox *b = dev(a);
		return Value::Int(b->hasIn ? ma_pcm_rb_available_read(&b->in) : 0);
	});
	D.method("get_underruns", {}, "int", "Frames the device had to play as silence because nothing was queued.", [dev](Args &a) { return Value::Int((long long)dev(a)->underruns.load()); });
	D.method("get_overruns", {}, "int", "Captured frames lost because read() was not called in time.", [dev](Args &a) { return Value::Int((long long)dev(a)->overruns.load()); });
	D.method("clear", {}, "None", "Drop everything queued and captured.", [dev](Args &a) {
		DeviceBox *b = dev(a);
		if (b->hasOut) ma_pcm_rb_reset(&b->out);
		if (b->hasIn) ma_pcm_rb_reset(&b->in);
		return Value::None();
	});
	D.method("set_master_volume", {{"volume", "float"}}, "None", "Volume applied by the device (0 to 1).", [dev](Args &a) {
		if (a.f(0) < 0) throw ValueError("Audio.Device.set_master_volume: volume must not be negative", a.line, a.col);
		check(ma_device_set_master_volume(&dev(a)->obj, (float)a.f(0)), a, "Audio.Device.set_master_volume");
		return Value::None();
	});
	D.method("get_master_volume", {}, "float", "Volume applied by the device.", [dev](Args &a) {
		float v = 0;
		check(ma_device_get_master_volume(&dev(a)->obj, &v), a, "Audio.Device.get_master_volume");
		return Value::Float(v);
	});
	D.method("set_master_volume_db", {{"db", "float"}}, "None", "Device volume in decibels (0 or less).", [dev](Args &a) { check(ma_device_set_master_volume_db(&dev(a)->obj, (float)a.f(0)), a, "Audio.Device.set_master_volume_db"); return Value::None(); });
	D.method("get_master_volume_db", {}, "float", "Device volume in decibels.", [dev](Args &a) {
		float v = 0;
		check(ma_device_get_master_volume_db(&dev(a)->obj, &v), a, "Audio.Device.get_master_volume_db");
		return Value::Float(v);
	});
	D.method("get_name", {{"side?", "DeviceType"}}, "str", "The name of the device: side DeviceType.PLAYBACK (default for a playback device) or DeviceType.CAPTURE.", [dev](Args &a) {
		DeviceBox *b = dev(a);
		ma_device_type t = a.has(0) ? enumOf(a.i(0), TYPES, a, "Audio.Device.get_name", "side") : (b->hasOut ? ma_device_type_playback : ma_device_type_capture);
		char name[MA_MAX_DEVICE_NAME_LENGTH + 1] = "";
		check(ma_device_get_name(&b->obj, t, name, sizeof name, nullptr), a, "Audio.Device.get_name");
		return Value::String(name);
	});
	D.method("get_sample_rate", {}, "int", "The sample rate of the samples written and read.", [dev](Args &a) { return Value::Int(dev(a)->obj.sampleRate); });
	D.method("get_channels", {}, "int", "Channels of the playback side (or of capture for a capture device).", [dev](Args &a) {
		DeviceBox *b = dev(a);
		return Value::Int(b->hasOut ? b->outCh : b->inCh);
	});
	D.method("get_backend", {}, "Backend", "The backend the device runs on.", [dev](Args &a) { return enumValue(dev(a)->ctx->obj.backend); });
}
} // namespace yaudio
