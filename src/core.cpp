#include "core.hpp"

namespace yaudio {
std::unique_ptr<Caller> callFn;
Class *engineClass = nullptr, *nodeClass = nullptr, *groupClass = nullptr, *soundClass = nullptr, *sourceClass = nullptr;

const EnumTable<ma_pan_mode> PAN_MODES{{"balance", ma_pan_mode_balance}, {"pan", ma_pan_mode_pan}};
const EnumTable<ma_attenuation_model> ATTENUATION{{"none", ma_attenuation_model_none}, {"inverse", ma_attenuation_model_inverse}, {"linear", ma_attenuation_model_linear}, {"exponential", ma_attenuation_model_exponential}};
const EnumTable<ma_positioning> POSITIONING{{"absolute", ma_positioning_absolute}, {"relative", ma_positioning_relative}};
const EnumTable<ma_node_state> NODE_STATES{{"started", ma_node_state_started}, {"stopped", ma_node_state_stopped}};

void registerEnums(Module &m) {
	defEnum(m, "Format", "How samples are stored. F32 is what the library hands out; UNKNOWN is returned for a source without a fixed format.", FORMATS, {{"UNKNOWN", ma_format_unknown}});
	defEnum(m, "PanMode", "BALANCE turns the far side down; PAN moves the sound across.", PAN_MODES);
	defEnum(m, "AttenuationModel", "How a sound gets quieter with distance.", ATTENUATION);
	defEnum(m, "Positioning", "Whether a position is in the world (ABSOLUTE) or relative to the listener.", POSITIONING);
	m.enumeration("SoundFlag", "Flags for Sound, SoundGroup and Sound.copy: pass any number of them.",
	              {{"STREAM", MA_SOUND_FLAG_STREAM}, {"DECODE", MA_SOUND_FLAG_DECODE}, {"ASYNC", MA_SOUND_FLAG_ASYNC}, {"WAIT_INIT", MA_SOUND_FLAG_WAIT_INIT}, {"UNKNOWN_LENGTH", MA_SOUND_FLAG_UNKNOWN_LENGTH},
	               {"LOOPING", MA_SOUND_FLAG_LOOPING}, {"NO_DEFAULT_ATTACHMENT", MA_SOUND_FLAG_NO_DEFAULT_ATTACHMENT}, {"NO_PITCH", MA_SOUND_FLAG_NO_PITCH}, {"NO_SPATIALIZATION", MA_SOUND_FLAG_NO_SPATIALIZATION}});
	defEnum(m, "NodeState", "A node outputs sound when STARTED and silence when STOPPED.", NODE_STATES);
}
void check(ma_result r, Args &a, const std::string &fn) {
	if (r == MA_SUCCESS || r == MA_AT_END)
		return;
	std::string why = ma_result_description(r);
	if (r == MA_DOES_NOT_EXIST)
		throw FileNotFoundError(fn + ": " + why, a.line, a.col);
	if (r == MA_INVALID_ARGS || r == MA_INVALID_OPERATION || r == MA_OUT_OF_RANGE || r == MA_FORMAT_NOT_SUPPORTED)
		throw ValueError(fn + ": " + why, a.line, a.col);
	throw IOError(fn + ": " + why, a.line, a.col);
}
std::vector<float> samplesOf(const Value &v, Args &a, const std::string &fn) {
	std::vector<float> out;
	for (const auto &e : static_cast<ListObject *>(v.ref.get())->elements) {
		if (e.type == ValueType::INT)
			out.push_back((float)e.asInt());
		else if (e.type == ValueType::FLOAT)
			out.push_back((float)e.asFloat());
		else
			throw TypeError(fn + ": samples must be numbers", a.line, a.col);
	}
	return out;
}
Value samplesValue(const float *p, size_t n) {
	std::vector<Value> out;
	out.reserve(n);
	for (size_t i = 0; i < n; i++)
		out.push_back(Value::Float(p[i]));
	return Value::List(out);
}
Value vec3(ma_vec3f v) { return Value::List({Value::Float(v.x), Value::Float(v.y), Value::Float(v.z)}); }
Value dictOf(const std::vector<std::pair<std::string, Value>> &kv) {
	std::unordered_map<Value, Value, ValueHash, ValueEqual> items;
	for (const auto &p : kv)
		items[Value::String(p.first)] = p.second;
	return Value::Dict(items);
}
std::string lowerCase(std::string s) {
	for (char &ch : s)
		ch = (char)tolower((unsigned char)ch);
	return s;
}
Opts::Opts(Args &a, size_t i, const std::string &f) : fn(f), l(a.line), c(a.col) {
	if (a.has(i))
		for (const auto &e : static_cast<DictObject *>(a.v(i).ref.get())->items)
			kv[e.first.type == ValueType::STRING ? e.first.asString() : ""] = e.second;
}
Opts::Opts(const Value &d, const std::string &f, int line, int col) : fn(f), l(line), c(col) {
	if (d.type != ValueType::DICT)
		throw TypeError(f + ": expected a dict", line, col);
	for (const auto &e : static_cast<DictObject *>(d.ref.get())->items)
		kv[e.first.type == ValueType::STRING ? e.first.asString() : ""] = e.second;
}
long long Opts::i(const char *k, long long def) {
	auto it = kv.find(k);
	if (it == kv.end())
		return def;
	if (it->second.type != ValueType::INT)
		throw TypeError(fn + ": option \"" + k + "\" must be an int", l, c);
	long long v = it->second.asInt();
	kv.erase(it);
	return v;
}
double Opts::f(const char *k, double def) {
	auto it = kv.find(k);
	if (it == kv.end())
		return def;
	if (it->second.type != ValueType::INT && it->second.type != ValueType::FLOAT)
		throw TypeError(fn + ": option \"" + k + "\" must be a number", l, c);
	double v = it->second.type == ValueType::INT ? (double)it->second.asInt() : it->second.asFloat();
	kv.erase(it);
	return v;
}
bool Opts::b(const char *k, bool def) {
	auto it = kv.find(k);
	if (it == kv.end())
		return def;
	if (it->second.type != ValueType::BOOL)
		throw TypeError(fn + ": option \"" + k + "\" must be a bool", l, c);
	bool v = it->second.asBool();
	kv.erase(it);
	return v;
}
std::string Opts::s(const char *k, const std::string &def) {
	auto it = kv.find(k);
	if (it == kv.end())
		return def;
	if (it->second.type != ValueType::STRING)
		throw TypeError(fn + ": option \"" + k + "\" must be a str", l, c);
	std::string v = it->second.asString();
	kv.erase(it);
	return v;
}
Value Opts::v(const char *k) {
	auto it = kv.find(k);
	if (it == kv.end())
		return Value::None();
	Value v = it->second;
	kv.erase(it);
	return v;
}
void Opts::done(const char *allowed) {
	if (!kv.empty())
		throw ValueError(fn + ": unknown option \"" + kv.begin()->first + "\" (use " + allowed + ")", l, c);
}
const EnumTable<ma_format> FORMATS{{"u8", ma_format_u8}, {"s16", ma_format_s16}, {"s24", ma_format_s24}, {"s32", ma_format_s32}, {"f32", ma_format_f32}};
ma_format formatOf(long long v, Args &a, const std::string &fn) { return enumOf(v, FORMATS, a, fn, "sample format"); }

static std::mutex endMu;
static std::vector<std::weak_ptr<EndWatch>> ended;
void queueEnd(EndWatch *w) { // on the audio thread
	std::lock_guard<std::mutex> lk(endMu);
	ended.push_back(w->me);
}
int pollEnds() {
	std::vector<std::weak_ptr<EndWatch>> now;
	{
		std::lock_guard<std::mutex> lk(endMu);
		now.swap(ended);
	}
	int n = 0;
	for (auto &weak : now) {
		auto w = weak.lock();
		if (!w || w->sound.expired())
			continue;
		(*callFn)(w->fn, {}, 0, 0);
		n++;
	}
	return n;
}
} // namespace yaudio
