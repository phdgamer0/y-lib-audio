// shared by the files of the Audio library
#pragma once
#include "ymmlib.hpp"
#include "../third_party/miniaudio.h"
#include <atomic>
#include <memory>
#include <mutex>

namespace yaudio {
using namespace ymmlib;

// Every miniaudio object lives in a Res. A Res keeps alive what it depends on (`deps`): a sound keeps its engine and
// its data source, a node keeps its engine. So the engine is torn down only after its last sound, and no y-- program
// has to call an uninit function: the object goes when its last reference does.
struct Res {
	std::vector<std::shared_ptr<void>> deps;
	virtual ~Res() {}
	virtual ma_node *node() { return nullptr; }
	virtual ma_data_source *source() { return nullptr; }
};
template <class T> struct Box : Res {
	T obj{};
	bool live = false;
	std::function<void(T *)> fin; // the uninit call, set once init succeeded
	~Box() override {
		if (live && fin)
			fin(&obj);
	}
};
using ResP = std::shared_ptr<Res>;
template <class T> using BoxP = std::shared_ptr<Box<T>>;

inline void releaseRes(void *p) { delete static_cast<ResP *>(p); }
inline ResP resOf(const Value &v, Class &c, int l, int col) { return *static_cast<ResP *>(c.handleOf(v, l, col)); }
inline ResP selfRes(Args &a) { return *static_cast<ResP *>(a.cls->handleOf(a.all[0], a.line, a.col)); }
template <class T> Box<T> *selfBox(Args &a) {
	auto *b = dynamic_cast<Box<T> *>(selfRes(a).get());
	if (!b)
		throw TypeError("Audio: this object is not of the kind the call needs", a.line, a.col);
	return b;
}
template <class T> T *self(Args &a) { return &selfBox<T>(a)->obj; }
inline Value made(Class &c, ResP r) { return c.make(new ResP(std::move(r))); }

// an error code of miniaudio -> a y-- error
void check(ma_result r, Args &a, const std::string &fn);
// samples: a y-- list of floats, interleaved frame by frame
std::vector<float> samplesOf(const Value &v, Args &a, const std::string &fn);
Value samplesValue(const float *p, size_t n);
Value vec3(ma_vec3f v);
Value dictOf(const std::vector<std::pair<std::string, Value>> &kv);
std::string lowerCase(std::string s);
// option dicts
struct Opts {
	std::unordered_map<std::string, Value> kv;
	std::string fn;
	int l, c;
	Opts(Args &a, size_t i, const std::string &f);
	Opts(const Value &dict, const std::string &f, int line, int col); // a dict inside a list argument
	bool has(const char *k) const { return kv.count(k) > 0; }
	long long i(const char *k, long long def);
	double f(const char *k, double def);
	bool b(const char *k, bool def);
	std::string s(const char *k, const std::string &def);
	Value v(const char *k);
	void done(const char *allowed);
};
// names <-> miniaudio enums
ma_format formatOf(long long v, Args &a, const std::string &fn);
// fixed sets of values are y-- enums (Module::enumeration): a table lists the member names (lower case, shown in
// upper case) with the miniaudio value, which is also the value of the y-- member
template <class E> using EnumTable = std::vector<std::pair<const char *, E>>;
inline std::string upperCase(std::string s) {
	for (char &ch : s)
		ch = (char)toupper((unsigned char)ch);
	return s;
}
template <class E> E enumOf(long long v, const EnumTable<E> &names, int line, int col, const std::string &fn, const char *what) {
	std::string all;
	for (const auto &n : names) {
		if (v == (long long)n.second)
			return n.second;
		all += std::string(all.empty() ? "" : ", ") + upperCase(n.first);
	}
	throw ValueError(fn + ": unknown " + what + " " + std::to_string(v) + ", use one of " + all, line, col);
}
template <class E> E enumOf(long long v, const EnumTable<E> &names, Args &a, const std::string &fn, const char *what) { return enumOf(v, names, a.line, a.col, fn, what); }
template <class E> void defEnum(Module &m, const std::string &name, const std::string &doc, const EnumTable<E> &names, std::vector<std::pair<std::string, long long>> extra = {}) {
	std::vector<std::pair<std::string, long long>> mem;
	for (const auto &n : names)
		mem.push_back({upperCase(n.first), (long long)n.second});
	for (const auto &e : extra)
		mem.push_back(e);
	m.enumeration(name, doc, mem);
}
template <class E> Value enumValue(E e) { return Value::Int((long long)e); }
extern const EnumTable<ma_format> FORMATS;
extern const EnumTable<ma_pan_mode> PAN_MODES;
extern const EnumTable<ma_attenuation_model> ATTENUATION;
extern const EnumTable<ma_positioning> POSITIONING;
extern const EnumTable<ma_node_state> NODE_STATES;

// end-of-sound callbacks: set on the audio thread, run by poll() on the program's thread
struct EndWatch {
	Value fn;
	std::weak_ptr<Res> sound;
	std::weak_ptr<EndWatch> me; // the queue holds weak references: a sound may go before its callback runs
};
void queueEnd(EndWatch *w);
int pollEnds();
extern std::unique_ptr<Caller> callFn;

extern Class *engineClass, *nodeClass, *groupClass, *soundClass, *sourceClass;
void registerEngine(Module &m);
void registerSources(Module &m);
void registerDevice(Module &m);
void registerDsp(Module &m);
void registerWav(Module &m);
void registerEnums(Module &m);
} // namespace yaudio
