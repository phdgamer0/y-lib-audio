// WAV files in detail (dr_wav inside miniaudio): every container and format dr_wav reads, metadata chunks (cue
// points, sampler loops, instrument, ACID, broadcast extension, labels, notes, regions, info texts, unknown chunks),
// raw access, and a writer that also writes metadata. Both classes close their file when they go.
#include "core.hpp"
#include "../third_party/ma_dr_wav.h"
#include <cstdio>
#include <cstring>
#include <deque>

// sizes of the bext fields (defined in miniaudio's implementation part)
constexpr size_t MA_DR_WAV_BEXT_DESCRIPTION_BYTES = 256, MA_DR_WAV_BEXT_ORIGINATOR_NAME_BYTES = 32, MA_DR_WAV_BEXT_ORIGINATOR_REF_BYTES = 32, MA_DR_WAV_BEXT_UMID_BYTES = 64;

namespace yaudio {
static const std::vector<std::pair<const char *, ma_dr_wav_container>> CONTAINERS{{"riff", ma_dr_wav_container_riff}, {"rifx", ma_dr_wav_container_rifx}, {"w64", ma_dr_wav_container_w64}, {"rf64", ma_dr_wav_container_rf64}, {"aiff", ma_dr_wav_container_aiff}};
static const std::vector<std::pair<const char *, int>> FORMATS{{"pcm", MA_DR_WAVE_FORMAT_PCM}, {"adpcm", MA_DR_WAVE_FORMAT_ADPCM}, {"ieee_float", MA_DR_WAVE_FORMAT_IEEE_FLOAT}, {"alaw", MA_DR_WAVE_FORMAT_ALAW}, {"mulaw", MA_DR_WAVE_FORMAT_MULAW}, {"dvi_adpcm", MA_DR_WAVE_FORMAT_DVI_ADPCM}};
static const std::vector<std::pair<const char *, ma_dr_wav_metadata_type>> INFO{
	{"software", ma_dr_wav_metadata_type_list_info_software}, {"copyright", ma_dr_wav_metadata_type_list_info_copyright}, {"title", ma_dr_wav_metadata_type_list_info_title},
	{"artist", ma_dr_wav_metadata_type_list_info_artist}, {"comment", ma_dr_wav_metadata_type_list_info_comment}, {"date", ma_dr_wav_metadata_type_list_info_date},
	{"genre", ma_dr_wav_metadata_type_list_info_genre}, {"album", ma_dr_wav_metadata_type_list_info_album}, {"tracknumber", ma_dr_wav_metadata_type_list_info_tracknumber},
	{"location", ma_dr_wav_metadata_type_list_info_location}, {"organization", ma_dr_wav_metadata_type_list_info_organization}, {"keywords", ma_dr_wav_metadata_type_list_info_keywords},
	{"medium", ma_dr_wav_metadata_type_list_info_medium}, {"description", ma_dr_wav_metadata_type_list_info_description}};
static const std::vector<std::pair<const char *, ma_dr_wav_smpl_loop_type>> LOOPS{{"forward", ma_dr_wav_smpl_loop_type_forward}, {"pingpong", ma_dr_wav_smpl_loop_type_pingpong}, {"backward", ma_dr_wav_smpl_loop_type_backward}};
static const std::vector<std::pair<const char *, ma_dr_wav_metadata_location>> LOCATIONS{{"top_level", ma_dr_wav_metadata_location_top_level}, {"info_list", ma_dr_wav_metadata_location_inside_info_list}, {"adtl_list", ma_dr_wav_metadata_location_inside_adtl_list}};

static Value I(long long v) { return Value::Int(v); }
static Value S(const char *p, size_t max) { return Value::String(p ? std::string(p, strnlen(p, max)) : std::string()); }
static Value B(const ma_uint8 *p, size_t n) { return bytesValue(p ? std::string((const char *)p, n) : std::string()); }
static std::string fourcc(const ma_uint8 *id) { return std::string((const char *)id, 4); }

// ------------------------------------------------------------------------------------------- reading metadata
static Value metaValue(const ma_dr_wav_metadata &m) {
	const auto &d = m.data;
	switch (m.type) {
	case ma_dr_wav_metadata_type_cue: {
		std::vector<Value> pts;
		for (ma_uint32 i = 0; i < d.cue.cuePointCount; i++) {
			const auto &p = d.cue.pCuePoints[i];
			pts.push_back(dictOf({{"id", I(p.id)}, {"playOrderPosition", I(p.playOrderPosition)}, {"dataChunkId", Value::String(fourcc(p.dataChunkId))}, {"chunkStart", I(p.chunkStart)}, {"blockStart", I(p.blockStart)}, {"sampleOffset", I(p.sampleOffset)}}));
		}
		return dictOf({{"type", Value::String("cue")}, {"points", Value::List(pts)}});
	}
	case ma_dr_wav_metadata_type_smpl: {
		std::vector<Value> loops;
		for (ma_uint32 i = 0; i < d.smpl.sampleLoopCount; i++) {
			const auto &l = d.smpl.pLoops[i];
			std::string t = enumName((ma_dr_wav_smpl_loop_type)l.type, LOOPS);
			loops.push_back(dictOf({{"cuePointId", I(l.cuePointId)}, {"type", t.empty() ? I(l.type) : Value::String(t)}, {"firstSampleOffset", I(l.firstSampleOffset)}, {"lastSampleOffset", I(l.lastSampleOffset)}, {"sampleFraction", I(l.sampleFraction)}, {"playCount", I(l.playCount)}}));
		}
		return dictOf({{"type", Value::String("smpl")}, {"manufacturerId", I(d.smpl.manufacturerId)}, {"productId", I(d.smpl.productId)}, {"samplePeriodNanoseconds", I(d.smpl.samplePeriodNanoseconds)}, {"midiUnityNote", I(d.smpl.midiUnityNote)}, {"midiPitchFraction", I(d.smpl.midiPitchFraction)},
		               {"smpteFormat", I(d.smpl.smpteFormat)}, {"smpteOffset", I(d.smpl.smpteOffset)}, {"loops", Value::List(loops)}, {"samplerData", B(d.smpl.pSamplerSpecificData, d.smpl.samplerSpecificDataSizeInBytes)}});
	}
	case ma_dr_wav_metadata_type_inst:
		return dictOf({{"type", Value::String("inst")}, {"midiUnityNote", I(d.inst.midiUnityNote)}, {"fineTuneCents", I(d.inst.fineTuneCents)}, {"gainDecibels", I(d.inst.gainDecibels)}, {"lowNote", I(d.inst.lowNote)}, {"highNote", I(d.inst.highNote)}, {"lowVelocity", I(d.inst.lowVelocity)}, {"highVelocity", I(d.inst.highVelocity)}});
	case ma_dr_wav_metadata_type_acid:
		return dictOf({{"type", Value::String("acid")}, {"flags", I(d.acid.flags)}, {"midiUnityNote", I(d.acid.midiUnityNote)}, {"numBeats", I(d.acid.numBeats)}, {"meterDenominator", I(d.acid.meterDenominator)}, {"meterNumerator", I(d.acid.meterNumerator)}, {"tempo", Value::Float(d.acid.tempo)}});
	case ma_dr_wav_metadata_type_bext:
		return dictOf({{"type", Value::String("bext")}, {"description", S(d.bext.pDescription, MA_DR_WAV_BEXT_DESCRIPTION_BYTES)}, {"originatorName", S(d.bext.pOriginatorName, MA_DR_WAV_BEXT_ORIGINATOR_NAME_BYTES)}, {"originatorReference", S(d.bext.pOriginatorReference, MA_DR_WAV_BEXT_ORIGINATOR_REF_BYTES)},
		               {"originationDate", S(d.bext.pOriginationDate, 10)}, {"originationTime", S(d.bext.pOriginationTime, 8)}, {"timeReference", I((long long)d.bext.timeReference)}, {"version", I(d.bext.version)},
		               {"codingHistory", S(d.bext.pCodingHistory, d.bext.codingHistorySize)}, {"umid", B(d.bext.pUMID, MA_DR_WAV_BEXT_UMID_BYTES)}, {"loudnessValue", I(d.bext.loudnessValue)}, {"loudnessRange", I(d.bext.loudnessRange)},
		               {"maxTruePeakLevel", I(d.bext.maxTruePeakLevel)}, {"maxMomentaryLoudness", I(d.bext.maxMomentaryLoudness)}, {"maxShortTermLoudness", I(d.bext.maxShortTermLoudness)}});
	case ma_dr_wav_metadata_type_list_label:
	case ma_dr_wav_metadata_type_list_note:
		return dictOf({{"type", Value::String(m.type == ma_dr_wav_metadata_type_list_label ? "label" : "note")}, {"cuePointId", I(d.labelOrNote.cuePointId)}, {"text", S(d.labelOrNote.pString, d.labelOrNote.stringLength)}});
	case ma_dr_wav_metadata_type_list_labelled_cue_region: {
		const auto &r = d.labelledCueRegion;
		return dictOf({{"type", Value::String("region")}, {"cuePointId", I(r.cuePointId)}, {"sampleLength", I(r.sampleLength)}, {"purposeId", Value::String(fourcc(r.purposeId))}, {"country", I(r.country)}, {"language", I(r.language)}, {"dialect", I(r.dialect)}, {"codePage", I(r.codePage)}, {"text", S(r.pString, r.stringLength)}});
	}
	case ma_dr_wav_metadata_type_unknown:
		return dictOf({{"type", Value::String("unknown")}, {"id", Value::String(fourcc(d.unknown.id))}, {"location", Value::String(enumName(d.unknown.chunkLocation, LOCATIONS))}, {"data", B(d.unknown.pData, d.unknown.dataSizeInBytes)}});
	default: {
		std::string k = enumName(m.type, INFO);
		if (!k.empty())
			return dictOf({{"type", Value::String("info")}, {"key", Value::String(k)}, {"text", S(d.infoText.pString, d.infoText.stringLength)}});
		return dictOf({{"type", Value::String("none")}});
	}
	}
}

// ------------------------------------------------------------------------------------------- writing metadata
// The metadata array and everything it points to, kept by the writer: dr_wav writes the chunks when the file ends.
struct MetaStore {
	std::vector<ma_dr_wav_metadata> items;
	std::deque<std::string> text;
	std::deque<std::vector<ma_dr_wav_smpl_loop>> loops;
	std::deque<std::vector<ma_dr_wav_cue_point>> cues;
	char *str(const std::string &s) {
		text.push_back(s);
		return text.back().data();
	}
	ma_uint8 *bytes(const std::string &s, size_t atLeast = 0) {
		std::string b = s;
		if (b.size() < atLeast)
			b.resize(atLeast, '\0');
		text.push_back(b);
		return (ma_uint8 *)text.back().data();
	}
};
template <class E> E pick(const std::string &s, const std::vector<std::pair<const char *, E>> &names, Opts &o, const char *what) {
	std::string all;
	for (const auto &n : names) {
		if (s == n.first)
			return n.second;
		all += std::string(all.empty() ? "" : ", ") + "\"" + n.first + "\"";
	}
	throw ValueError(o.fn + ": unknown " + what + " '" + s + "', use " + all, o.l, o.c);
}
static ma_uint32 u32(Opts &o, const char *k, long long max = 0xFFFFFFFFLL) {
	long long v = o.i(k, 0);
	if (v < 0 || v > max)
		throw ValueError(o.fn + ": \"" + k + "\" must be from 0 to " + std::to_string(max), o.l, o.c);
	return (ma_uint32)v;
}
static ma_int8 s8(Opts &o, const char *k) {
	long long v = o.i(k, 0);
	if (v < -128 || v > 127)
		throw ValueError(o.fn + ": \"" + k + "\" must be from -128 to 127", o.l, o.c);
	return (ma_int8)v;
}
static void id4(Opts &o, const char *k, const char *def, ma_uint8 *out) {
	std::string s = o.s(k, def);
	if (s.size() != 4)
		throw ValueError(o.fn + ": \"" + k + "\" must be 4 characters", o.l, o.c);
	memcpy(out, s.data(), 4);
}
static std::string blob(Opts &o, const char *k) {
	Value v = o.v(k);
	if (v.type == ValueType::NONE)
		return "";
	if (v.type != ValueType::LIST)
		throw TypeError(o.fn + ": \"" + k + "\" must be a list of bytes", o.l, o.c);
	return bytesOf(v, o.fn + " \"" + k + "\"", o.l, o.c);
}
static std::vector<Value> listOpt(Opts &o, const char *k) {
	Value v = o.v(k);
	if (v.type == ValueType::NONE)
		return {};
	if (v.type != ValueType::LIST)
		throw TypeError(o.fn + ": \"" + k + "\" must be a list", o.l, o.c);
	return static_cast<ListObject *>(v.ref.get())->elements;
}
static std::string fixedText(Opts &o, const char *k, size_t max) {
	std::string s = o.s(k, "");
	if (s.size() > max)
		throw ValueError(o.fn + ": \"" + k + "\" is longer than " + std::to_string(max) + " bytes", o.l, o.c);
	return s;
}

static void addMeta(MetaStore &st, const Value &v, int line, int col) {
	std::string fn = "Audio.WavWriter metadata";
	Opts o(v, fn, line, col);
	std::string type = o.s("type", "");
	ma_dr_wav_metadata m;
	memset(&m, 0, sizeof m);
	auto &d = m.data;
	if (type == "cue") {
		st.cues.emplace_back();
		for (const auto &pv : listOpt(o, "points")) {
			Opts p(pv, fn + " cue point", line, col);
			ma_dr_wav_cue_point c;
			memset(&c, 0, sizeof c);
			c.id = u32(p, "id");
			c.playOrderPosition = u32(p, "playOrderPosition");
			id4(p, "dataChunkId", "data", c.dataChunkId);
			c.chunkStart = u32(p, "chunkStart");
			c.blockStart = u32(p, "blockStart");
			c.sampleOffset = u32(p, "sampleOffset");
			p.done("id, playOrderPosition, dataChunkId, chunkStart, blockStart, sampleOffset");
			st.cues.back().push_back(c);
		}
		m.type = ma_dr_wav_metadata_type_cue;
		d.cue.cuePointCount = (ma_uint32)st.cues.back().size();
		d.cue.pCuePoints = st.cues.back().data();
		o.done("type, points");
	} else if (type == "smpl") {
		m.type = ma_dr_wav_metadata_type_smpl;
		d.smpl.manufacturerId = u32(o, "manufacturerId");
		d.smpl.productId = u32(o, "productId");
		d.smpl.samplePeriodNanoseconds = u32(o, "samplePeriodNanoseconds");
		d.smpl.midiUnityNote = u32(o, "midiUnityNote");
		d.smpl.midiPitchFraction = u32(o, "midiPitchFraction");
		d.smpl.smpteFormat = u32(o, "smpteFormat");
		d.smpl.smpteOffset = u32(o, "smpteOffset");
		st.loops.emplace_back();
		for (const auto &lv : listOpt(o, "loops")) {
			Opts p(lv, fn + " loop", line, col);
			ma_dr_wav_smpl_loop l;
			memset(&l, 0, sizeof l);
			l.cuePointId = u32(p, "cuePointId");
			l.type = pick(p.s("type", "forward"), LOOPS, p, "loop type");
			l.firstSampleOffset = u32(p, "firstSampleOffset");
			l.lastSampleOffset = u32(p, "lastSampleOffset");
			l.sampleFraction = u32(p, "sampleFraction");
			l.playCount = u32(p, "playCount");
			p.done("cuePointId, type, firstSampleOffset, lastSampleOffset, sampleFraction, playCount");
			st.loops.back().push_back(l);
		}
		d.smpl.sampleLoopCount = (ma_uint32)st.loops.back().size();
		d.smpl.pLoops = st.loops.back().data();
		std::string sd = blob(o, "samplerData");
		d.smpl.samplerSpecificDataSizeInBytes = (ma_uint32)sd.size();
		d.smpl.pSamplerSpecificData = sd.empty() ? nullptr : st.bytes(sd);
		o.done("type, manufacturerId, productId, samplePeriodNanoseconds, midiUnityNote, midiPitchFraction, smpteFormat, smpteOffset, loops, samplerData");
	} else if (type == "inst") {
		m.type = ma_dr_wav_metadata_type_inst;
		d.inst.midiUnityNote = s8(o, "midiUnityNote");
		d.inst.fineTuneCents = s8(o, "fineTuneCents");
		d.inst.gainDecibels = s8(o, "gainDecibels");
		d.inst.lowNote = s8(o, "lowNote");
		d.inst.highNote = s8(o, "highNote");
		d.inst.lowVelocity = s8(o, "lowVelocity");
		d.inst.highVelocity = s8(o, "highVelocity");
		o.done("type, midiUnityNote, fineTuneCents, gainDecibels, lowNote, highNote, lowVelocity, highVelocity");
	} else if (type == "acid") {
		m.type = ma_dr_wav_metadata_type_acid;
		{
			Value fl = o.v("flags"); // one int or a list of AcidFlag members
			d.acid.flags = (ma_uint32)flagsOf(fl, fn + " \"flags\"", line, col);
		}
		d.acid.midiUnityNote = (ma_uint16)u32(o, "midiUnityNote", 0xFFFF);
		d.acid.numBeats = u32(o, "numBeats");
		d.acid.meterDenominator = (ma_uint16)u32(o, "meterDenominator", 0xFFFF);
		d.acid.meterNumerator = (ma_uint16)u32(o, "meterNumerator", 0xFFFF);
		d.acid.tempo = (float)o.f("tempo", 0);
		o.done("type, flags, midiUnityNote, numBeats, meterDenominator, meterNumerator, tempo");
	} else if (type == "bext") {
		m.type = ma_dr_wav_metadata_type_bext;
		d.bext.pDescription = st.str(fixedText(o, "description", MA_DR_WAV_BEXT_DESCRIPTION_BYTES));
		d.bext.pOriginatorName = st.str(fixedText(o, "originatorName", MA_DR_WAV_BEXT_ORIGINATOR_NAME_BYTES));
		d.bext.pOriginatorReference = st.str(fixedText(o, "originatorReference", MA_DR_WAV_BEXT_ORIGINATOR_REF_BYTES));
		std::string date = fixedText(o, "originationDate", 10), time = fixedText(o, "originationTime", 8);
		memcpy(d.bext.pOriginationDate, date.data(), date.size());
		memcpy(d.bext.pOriginationTime, time.data(), time.size());
		long long tr = o.i("timeReference", 0);
		if (tr < 0)
			throw ValueError(fn + ": \"timeReference\" must not be negative", line, col);
		d.bext.timeReference = (ma_uint64)tr;
		d.bext.version = (ma_uint16)u32(o, "version", 0xFFFF);
		std::string ch = o.s("codingHistory", "");
		d.bext.codingHistorySize = (ma_uint32)ch.size();
		d.bext.pCodingHistory = ch.empty() ? nullptr : st.str(ch);
		std::string umid = blob(o, "umid");
		if (umid.size() > MA_DR_WAV_BEXT_UMID_BYTES)
			throw ValueError(fn + ": \"umid\" has at most 64 bytes", line, col);
		d.bext.pUMID = st.bytes(umid, MA_DR_WAV_BEXT_UMID_BYTES);
		d.bext.loudnessValue = (ma_uint16)u32(o, "loudnessValue", 0xFFFF);
		d.bext.loudnessRange = (ma_uint16)u32(o, "loudnessRange", 0xFFFF);
		d.bext.maxTruePeakLevel = (ma_uint16)u32(o, "maxTruePeakLevel", 0xFFFF);
		d.bext.maxMomentaryLoudness = (ma_uint16)u32(o, "maxMomentaryLoudness", 0xFFFF);
		d.bext.maxShortTermLoudness = (ma_uint16)u32(o, "maxShortTermLoudness", 0xFFFF);
		o.done("type, description, originatorName, originatorReference, originationDate, originationTime, timeReference, version, codingHistory, umid, loudnessValue, loudnessRange, maxTruePeakLevel, maxMomentaryLoudness, maxShortTermLoudness");
	} else if (type == "label" || type == "note") {
		m.type = type == "label" ? ma_dr_wav_metadata_type_list_label : ma_dr_wav_metadata_type_list_note;
		d.labelOrNote.cuePointId = u32(o, "cuePointId");
		std::string t = o.s("text", "");
		d.labelOrNote.stringLength = (ma_uint32)t.size();
		d.labelOrNote.pString = st.str(t);
		o.done("type, cuePointId, text");
	} else if (type == "region") {
		m.type = ma_dr_wav_metadata_type_list_labelled_cue_region;
		auto &r = d.labelledCueRegion;
		r.cuePointId = u32(o, "cuePointId");
		r.sampleLength = u32(o, "sampleLength");
		id4(o, "purposeId", "rgn ", r.purposeId);
		r.country = (ma_uint16)u32(o, "country", 0xFFFF);
		r.language = (ma_uint16)u32(o, "language", 0xFFFF);
		r.dialect = (ma_uint16)u32(o, "dialect", 0xFFFF);
		r.codePage = (ma_uint16)u32(o, "codePage", 0xFFFF);
		std::string t = o.s("text", "");
		r.stringLength = (ma_uint32)t.size();
		r.pString = st.str(t);
		o.done("type, cuePointId, sampleLength, purposeId, country, language, dialect, codePage, text");
	} else if (type == "info") {
		m.type = pick(o.s("key", ""), INFO, o, "info key");
		std::string t = o.s("text", "");
		d.infoText.stringLength = (ma_uint32)t.size();
		d.infoText.pString = st.str(t);
		o.done("type, key, text");
	} else if (type == "unknown") {
		m.type = ma_dr_wav_metadata_type_unknown;
		id4(o, "id", "", d.unknown.id);
		d.unknown.chunkLocation = pick(o.s("location", "top_level"), LOCATIONS, o, "location");
		std::string data = blob(o, "data");
		d.unknown.dataSizeInBytes = (ma_uint32)data.size();
		d.unknown.pData = st.bytes(data);
		o.done("type, id, location, data");
	} else
		throw ValueError(fn + ": \"type\" must be \"cue\", \"smpl\", \"inst\", \"acid\", \"bext\", \"label\", \"note\", \"region\", \"info\" or \"unknown\"", line, col);
	st.items.push_back(m);
}

// --------------------------------------------------------------------------------------------------- reader
struct WavBox : Box<ma_dr_wav> {
	std::string bytes; // a WAV read from memory reads from here
};
static std::string formatTagName(ma_uint16 tag) {
	std::string n = enumName((int)tag, FORMATS);
	return n.empty() ? "other" : n;
}

// --------------------------------------------------------------------------------------------------- writer
// The writer goes through our own write/seek so the same code writes a file or bytes in memory, with metadata.
struct WavWriterBox : Box<ma_dr_wav> {
	FILE *file = nullptr;
	std::string mem;
	size_t pos = 0;
	MetaStore meta;
	std::string done; // the bytes of a finished memory writer
	bool finished = false;
	void finish() {
		if (live) {
			ma_dr_wav_uninit(&obj);
			live = false;
		}
		if (file) {
			fclose(file);
			file = nullptr;
		}
		finished = true;
	}
	~WavWriterBox() override { finish(); }
};
static size_t wavWrite(void *u, const void *p, size_t n) {
	auto *b = static_cast<WavWriterBox *>(u);
	if (b->file)
		return fwrite(p, 1, n, b->file);
	if (b->pos + n > b->mem.size())
		b->mem.resize(b->pos + n);
	memcpy(&b->mem[b->pos], p, n);
	b->pos += n;
	return n;
}
static ma_bool32 wavSeek(void *u, int off, ma_dr_wav_seek_origin o) {
	auto *b = static_cast<WavWriterBox *>(u);
	if (b->file)
		return fseek(b->file, off, o == MA_DR_WAV_SEEK_SET ? SEEK_SET : o == MA_DR_WAV_SEEK_CUR ? SEEK_CUR : SEEK_END) == 0;
	long long base = o == MA_DR_WAV_SEEK_SET ? 0 : o == MA_DR_WAV_SEEK_CUR ? (long long)b->pos : (long long)b->mem.size();
	if (base + off < 0)
		return MA_FALSE;
	b->pos = (size_t)(base + off);
	return MA_TRUE;
}

struct WriterSpec {
	ma_dr_wav_data_format f{};
	std::vector<Value> meta;
};
static WriterSpec writerSpec(Opts &o, Args &a) {
	WriterSpec w;
	if (!o.has("channels") || !o.has("sampleRate"))
		throw ValueError(o.fn + ": give \"channels\" and \"sampleRate\"", a.line, a.col);
	long long ch = o.i("channels", 0), sr = o.i("sampleRate", 0);
	if (ch < 1 || ch > 65535)
		throw ValueError(o.fn + ": \"channels\" must be from 1 to 65535", a.line, a.col);
	if (sr < 1 || sr > 0xFFFFFFFFLL)
		throw ValueError(o.fn + ": \"sampleRate\" must be positive", a.line, a.col);
	std::string fmt = o.s("format", "pcm");
	w.f.format = (ma_uint32)pick(fmt, FORMATS, o, "format");
	if (w.f.format != MA_DR_WAVE_FORMAT_PCM && w.f.format != MA_DR_WAVE_FORMAT_IEEE_FLOAT && w.f.format != MA_DR_WAVE_FORMAT_ALAW && w.f.format != MA_DR_WAVE_FORMAT_MULAW)
		throw ValueError(o.fn + ": dr_wav writes \"pcm\", \"ieee_float\", \"alaw\" or \"mulaw\"", a.line, a.col);
	long long def = w.f.format == MA_DR_WAVE_FORMAT_PCM ? 16 : w.f.format == MA_DR_WAVE_FORMAT_IEEE_FLOAT ? 32 : 8;
	long long bits = o.i("bitsPerSample", def);
	bool ok = w.f.format == MA_DR_WAVE_FORMAT_PCM ? (bits == 8 || bits == 16 || bits == 24 || bits == 32) : w.f.format == MA_DR_WAVE_FORMAT_IEEE_FLOAT ? (bits == 32 || bits == 64) : bits == 8;
	if (!ok)
		throw ValueError(o.fn + ": \"bitsPerSample\" must be 8, 16, 24 or 32 for \"pcm\", 32 or 64 for \"ieee_float\", 8 for \"alaw\" and \"mulaw\"", a.line, a.col);
	w.f.container = pick(o.s("container", "riff"), CONTAINERS, o, "container");
	if (w.f.container == ma_dr_wav_container_aiff || w.f.container == ma_dr_wav_container_rifx)
		throw ValueError(o.fn + ": dr_wav reads RIFX and AIFF but writes only \"riff\", \"w64\" and \"rf64\"", a.line, a.col);
	w.f.channels = (ma_uint32)ch;
	w.f.sampleRate = (ma_uint32)sr;
	w.f.bitsPerSample = (ma_uint32)bits;
	Value m = o.v("metadata");
	if (m.type == ValueType::LIST)
		w.meta = static_cast<ListObject *>(m.ref.get())->elements;
	else if (m.type != ValueType::NONE)
		throw TypeError(o.fn + ": \"metadata\" must be a list of dicts", a.line, a.col);
	if (!w.meta.empty() && w.f.container == ma_dr_wav_container_w64)
		throw ValueError(o.fn + ": dr_wav writes metadata only into \"riff\" and \"rf64\"", a.line, a.col);
	o.done("channels, sampleRate, format, bitsPerSample, container, metadata");
	return w;
}
static const char *WRITER_OPTIONS = "options: \"channels\" and \"sampleRate\" (required), \"format\": \"pcm\" (default), \"ieee_float\", \"alaw\" or \"mulaw\"; \"bitsPerSample\": 8, 16 (default for pcm), 24, 32 (default for ieee_float) or 64; \"container\": \"riff\" (default), \"w64\" or \"rf64\"; \"metadata\": a list of dicts as Wav.get_metadata() returns them (riff and rf64 only).";

void registerWav(Module &m) {
	m.enumeration("AcidFlag", "Flags of the ACID chunk (\"flags\" of an \"acid\" metadata dict): a list of members, or their ints ORed with ||.",
	              {{"ONE_SHOT", ma_dr_wav_acid_flag_one_shot}, {"ROOT_NOTE_SET", ma_dr_wav_acid_flag_root_note_set}, {"STRETCH", ma_dr_wav_acid_flag_stretch},
	               {"DISK_BASED", ma_dr_wav_acid_flag_disk_based}, {"ACIDIZER", ma_dr_wav_acid_flag_acidizer}});
	Class &W = m.cls("Wav", "A WAV file read with every detail dr_wav offers: RIFF, RIFX, Wave64, RF64 and AIFF containers; PCM, IEEE float, A-law, mu-law, MS ADPCM and IMA ADPCM; raw bytes; and every metadata chunk. The file closes when the object goes.");
	W.resource(releaseRes);
	W.ctor({{"source", "str | list[int]"}, {"options?", "dict"}}, "source: a path, or the bytes of a WAV file. options: \"metadata\": false skips reading metadata (default true); \"sequential\": true reads straight through without seeking (no metadata then).", [](Args &a) -> void * {
		Opts o(a, 1, "Audio.Wav");
		bool meta = o.b("metadata", true), seq = o.b("sequential", false);
		o.done("metadata, sequential");
		ma_uint32 flags = (seq ? MA_DR_WAV_SEQUENTIAL : 0) | (meta && !seq ? MA_DR_WAV_WITH_METADATA : 0);
		auto b = std::make_shared<WavBox>();
		ma_bool32 ok;
		if (a.v(0).type == ValueType::STRING)
			ok = ma_dr_wav_init_file_ex(&b->obj, a.s(0).c_str(), nullptr, nullptr, flags, nullptr);
		else {
			b->bytes = bytesOf(a.v(0), "Audio.Wav", a.line, a.col);
			ok = ma_dr_wav_init_memory_ex(&b->obj, b->bytes.data(), b->bytes.size(), nullptr, nullptr, flags, nullptr);
		}
		if (!ok) {
			if (a.v(0).type == ValueType::STRING) {
				FILE *f = fopen(a.s(0).c_str(), "rb");
				if (!f)
					throw FileNotFoundError("Audio.Wav: cannot open '" + a.s(0) + "'", a.line, a.col);
				fclose(f);
			}
			throw ValueError("Audio.Wav: not a WAV file dr_wav can read", a.line, a.col);
		}
		b->live = true;
		b->fin = [](ma_dr_wav *w) { ma_dr_wav_uninit(w); };
		return new ResP(b);
	});
	W.method("get_channels", {}, "int", "Channels.", [](Args &a) { return I(self<ma_dr_wav>(a)->channels); });
	W.method("get_sample_rate", {}, "int", "Frames per second.", [](Args &a) { return I(self<ma_dr_wav>(a)->sampleRate); });
	W.method("get_bits_per_sample", {}, "int", "Bits per sample as stored.", [](Args &a) { return I(self<ma_dr_wav>(a)->bitsPerSample); });
	W.method("get_format", {}, "str", "How samples are stored: \"pcm\", \"ieee_float\", \"alaw\", \"mulaw\", \"adpcm\", \"dvi_adpcm\" or \"other\" (an extensible file is translated to its real format).", [](Args &a) { return Value::String(formatTagName(self<ma_dr_wav>(a)->translatedFormatTag)); });
	W.method("get_container", {}, "str", "\"riff\", \"rifx\", \"w64\", \"rf64\" or \"aiff\".", [](Args &a) { return Value::String(enumName(self<ma_dr_wav>(a)->container, CONTAINERS)); });
	W.method("get_fmt", {}, "dict", "The fmt chunk as stored: formatTag, channels, sampleRate, avgBytesPerSec, blockAlign, bitsPerSample, extendedSize, validBitsPerSample, channelMask, subFormat (16 bytes).", [](Args &a) {
		const ma_dr_wav_fmt &f = self<ma_dr_wav>(a)->fmt;
		return dictOf({{"formatTag", I(f.formatTag)}, {"channels", I(f.channels)}, {"sampleRate", I(f.sampleRate)}, {"avgBytesPerSec", I(f.avgBytesPerSec)}, {"blockAlign", I(f.blockAlign)}, {"bitsPerSample", I(f.bitsPerSample)},
		               {"extendedSize", I(f.extendedSize)}, {"validBitsPerSample", I(f.validBitsPerSample)}, {"channelMask", I(f.channelMask)}, {"subFormat", B(f.subFormat, 16)}});
	});
	W.method("get_length_in_pcm_frames", {}, "int", "Frames in the file.", [](Args &a) {
		ma_uint64 n = 0;
		check(ma_dr_wav_get_length_in_pcm_frames(self<ma_dr_wav>(a), &n), a, "Audio.Wav.get_length_in_pcm_frames");
		return I((long long)n);
	});
	W.method("get_cursor_in_pcm_frames", {}, "int", "The next frame to read.", [](Args &a) {
		ma_uint64 n = 0;
		check(ma_dr_wav_get_cursor_in_pcm_frames(self<ma_dr_wav>(a), &n), a, "Audio.Wav.get_cursor_in_pcm_frames");
		return I((long long)n);
	});
	W.method("seek_to_pcm_frame", {{"frame", "int"}}, "None", "Move to a frame (not after reading sequentially).", [](Args &a) {
		if (a.i(0) < 0)
			throw ValueError("Audio.Wav.seek_to_pcm_frame: the frame must not be negative", a.line, a.col);
		if (!ma_dr_wav_seek_to_pcm_frame(self<ma_dr_wav>(a), (ma_uint64)a.i(0)))
			throw IOError("Audio.Wav.seek_to_pcm_frame: cannot seek there", a.line, a.col);
		return Value::None();
	});
	auto frames = [](Args &a, const char *fn) {
		if (a.i(0) < 0)
			throw ValueError(std::string(fn) + ": the frame count must not be negative", a.line, a.col);
		ma_dr_wav *w = self<ma_dr_wav>(a);
		ma_uint64 left = 0, cur = 0;
		ma_dr_wav_get_length_in_pcm_frames(w, &left);
		ma_dr_wav_get_cursor_in_pcm_frames(w, &cur);
		ma_uint64 n = (ma_uint64)a.i(0);
		if (left >= cur && n > left - cur && left)
			n = left - cur; // no huge buffer for a request past the end
		return n;
	};
	W.method("read_pcm_frames_f32", {{"frames", "int"}}, "list[float]", "The next frames as interleaved floats from -1 to 1, whatever the stored format (fewer at the end).", [frames](Args &a) {
		ma_uint64 n = frames(a, "Audio.Wav.read_pcm_frames_f32");
		ma_dr_wav *w = self<ma_dr_wav>(a);
		std::vector<float> buf((size_t)(n * w->channels));
		ma_uint64 got = ma_dr_wav_read_pcm_frames_f32(w, n, buf.data());
		return samplesValue(buf.data(), (size_t)(got * w->channels));
	});
	W.method("read_pcm_frames_s16", {{"frames", "int"}}, "list[int]", "The next frames as interleaved 16-bit integers.", [frames](Args &a) {
		ma_uint64 n = frames(a, "Audio.Wav.read_pcm_frames_s16");
		ma_dr_wav *w = self<ma_dr_wav>(a);
		std::vector<ma_int16> buf((size_t)(n * w->channels));
		ma_uint64 got = ma_dr_wav_read_pcm_frames_s16(w, n, buf.data());
		std::vector<Value> out;
		for (size_t i = 0; i < got * w->channels; i++)
			out.push_back(I(buf[i]));
		return Value::List(out);
	});
	W.method("read_pcm_frames_s32", {{"frames", "int"}}, "list[int]", "The next frames as interleaved 32-bit integers.", [frames](Args &a) {
		ma_uint64 n = frames(a, "Audio.Wav.read_pcm_frames_s32");
		ma_dr_wav *w = self<ma_dr_wav>(a);
		std::vector<ma_int32> buf((size_t)(n * w->channels));
		ma_uint64 got = ma_dr_wav_read_pcm_frames_s32(w, n, buf.data());
		std::vector<Value> out;
		for (size_t i = 0; i < got * w->channels; i++)
			out.push_back(I(buf[i]));
		return Value::List(out);
	});
	W.method("read_raw", {{"bytes", "int"}}, "list[int]", "The next bytes of the data chunk exactly as stored (any format, also ADPCM blocks).", [](Args &a) {
		if (a.i(0) < 0)
			throw ValueError("Audio.Wav.read_raw: the byte count must not be negative", a.line, a.col);
		ma_dr_wav *w = self<ma_dr_wav>(a);
		size_t n = (size_t)std::min<ma_uint64>((ma_uint64)a.i(0), w->bytesRemaining);
		std::string buf(n, '\0');
		buf.resize(ma_dr_wav_read_raw(w, n, buf.data()));
		return bytesValue(buf);
	});
	W.method("get_metadata", {}, "list[dict]", "Every metadata chunk read, in file order. Each dict has \"type\": \"cue\" (points), \"smpl\" (sampler and loops), \"inst\", \"acid\", \"bext\" (broadcast extension), \"label\", \"note\", \"region\" (labelled cue region), \"info\" (key and text) or \"unknown\" (id, location, data). The same dicts are accepted by WavWriter.", [](Args &a) {
		ma_dr_wav *w = self<ma_dr_wav>(a);
		std::vector<Value> out;
		for (ma_uint32 i = 0; i < w->metadataCount; i++)
			out.push_back(metaValue(w->pMetadata[i]));
		return Value::List(out);
	});

	Class &WW = m.cls("WavWriter", "Writes a WAV file, or WAV bytes in memory, in any format and container dr_wav writes, with metadata. The file is complete when the writer goes or on finish().");
	WW.resource(releaseRes);
	WW.ctor({{"target", "str | None"}, {"options", "dict"}}, std::string("target: a path, or None to write into memory (finish() returns the bytes). ") + WRITER_OPTIONS, [](Args &a) -> void * {
		Opts o(a, 1, "Audio.WavWriter");
		WriterSpec spec = writerSpec(o, a);
		auto b = std::make_shared<WavWriterBox>();
		for (const auto &v : spec.meta)
			addMeta(b->meta, v, a.line, a.col);
		if (a.v(0).type == ValueType::STRING) {
			b->file = fopen(a.s(0).c_str(), "wb");
			if (!b->file)
				throw IOError("Audio.WavWriter: cannot create '" + a.s(0) + "'", a.line, a.col);
		} else if (a.v(0).type != ValueType::NONE)
			throw TypeError("Audio.WavWriter: target must be a str or None", a.line, a.col);
		if (!ma_dr_wav_init_write_with_metadata(&b->obj, &spec.f, wavWrite, wavSeek, b.get(), nullptr, b->meta.items.empty() ? nullptr : b->meta.items.data(), (ma_uint32)b->meta.items.size()))
			throw IOError("Audio.WavWriter: dr_wav could not start the file", a.line, a.col);
		b->live = true;
		return new ResP(b);
	});
	auto writer = [](Args &a, const char *fn) {
		auto *b = static_cast<WavWriterBox *>(selfBox<ma_dr_wav>(a));
		if (b->finished)
			throw ValueError(std::string(fn) + ": the writer is finished", a.line, a.col);
		return b;
	};
	WW.method("write_pcm_frames", {{"samples", "list[float]"}}, "int", "Append interleaved float samples (from -1 to 1), converted to the file's format; returns the frames written. For \"alaw\" and \"mulaw\" use write_raw.", [writer](Args &a) {
		WavWriterBox *b = writer(a, "Audio.WavWriter.write_pcm_frames");
		const ma_dr_wav &w = b->obj;
		std::vector<float> s = samplesOf(a.v(0), a, "Audio.WavWriter.write_pcm_frames");
		if (s.size() % w.channels)
			throw ValueError("Audio.WavWriter.write_pcm_frames: the number of samples is not a multiple of the channels (" + std::to_string(w.channels) + ")", a.line, a.col);
		std::vector<ma_uint8> out;
		if (w.translatedFormatTag == MA_DR_WAVE_FORMAT_IEEE_FLOAT && w.bitsPerSample == 64) {
			out.resize(s.size() * 8);
			for (size_t i = 0; i < s.size(); i++)
				((double *)out.data())[i] = s[i];
		} else if (w.translatedFormatTag == MA_DR_WAVE_FORMAT_IEEE_FLOAT || w.translatedFormatTag == MA_DR_WAVE_FORMAT_PCM) {
			ma_format f = w.translatedFormatTag == MA_DR_WAVE_FORMAT_IEEE_FLOAT ? ma_format_f32 : w.bitsPerSample == 8 ? ma_format_u8 : w.bitsPerSample == 16 ? ma_format_s16 : w.bitsPerSample == 24 ? ma_format_s24 : ma_format_s32;
			out.resize(s.size() * ma_get_bytes_per_sample(f));
			ma_pcm_convert(out.data(), f, s.data(), ma_format_f32, s.size(), ma_dither_mode_none);
		} else
			throw ValueError("Audio.WavWriter.write_pcm_frames: this format takes encoded bytes, use write_raw", a.line, a.col);
		return I((long long)ma_dr_wav_write_pcm_frames(&b->obj, s.size() / w.channels, out.data()));
	});
	WW.method("write_raw", {{"bytes", "list[int]"}}, "int", "Append bytes to the data chunk exactly as given (samples little-endian); returns the bytes written.", [writer](Args &a) {
		WavWriterBox *b = writer(a, "Audio.WavWriter.write_raw");
		std::string d = bytesOf(a.v(0), "Audio.WavWriter.write_raw", a.line, a.col);
		return I((long long)ma_dr_wav_write_raw(&b->obj, d.size(), d.data()));
	});
	WW.method("finish", {}, "list[int]", "Complete the file now (sizes and metadata are written); returns the bytes for a writer in memory, an empty list for a file. Later writes fail.", [writer](Args &a) {
		WavWriterBox *b = writer(a, "Audio.WavWriter.finish");
		bool memory = !b->file;
		b->finish();
		return memory ? bytesValue(b->mem) : Value::List();
	});

	m.fn("wav_target_write_size_bytes", {{"options", "dict"}, {"frames", "int"}}, "int", std::string("The size in bytes of a WAV file with this many frames. ") + WRITER_OPTIONS, [](Args &a) {
		Opts o(a, 0, "Audio.wav_target_write_size_bytes");
		WriterSpec spec = writerSpec(o, a);
		if (a.i(1) < 0)
			throw ValueError("Audio.wav_target_write_size_bytes: frames must not be negative", a.line, a.col);
		MetaStore st;
		for (const auto &v : spec.meta)
			addMeta(st, v, a.line, a.col);
		return I((long long)ma_dr_wav_target_write_size_bytes(&spec.f, (ma_uint64)a.i(1), st.items.empty() ? nullptr : st.items.data(), (ma_uint32)st.items.size()));
	});
	m.fn("wav_version_string", {}, "str", "The version of dr_wav inside miniaudio.", [](Args &) { return Value::String(ma_dr_wav_version_string()); });
}
} // namespace yaudio
