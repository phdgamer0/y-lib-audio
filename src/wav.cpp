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
static const EnumTable<ma_dr_wav_container> CONTAINERS{{"riff", ma_dr_wav_container_riff}, {"rifx", ma_dr_wav_container_rifx}, {"w64", ma_dr_wav_container_w64}, {"rf64", ma_dr_wav_container_rf64}, {"aiff", ma_dr_wav_container_aiff}};
static const EnumTable<int> WAV_FORMATS{{"pcm", MA_DR_WAVE_FORMAT_PCM}, {"adpcm", MA_DR_WAVE_FORMAT_ADPCM}, {"ieee_float", MA_DR_WAVE_FORMAT_IEEE_FLOAT}, {"alaw", MA_DR_WAVE_FORMAT_ALAW}, {"mulaw", MA_DR_WAVE_FORMAT_MULAW}, {"dvi_adpcm", MA_DR_WAVE_FORMAT_DVI_ADPCM}};
static const EnumTable<ma_dr_wav_metadata_type> INFO{
	{"software", ma_dr_wav_metadata_type_list_info_software}, {"copyright", ma_dr_wav_metadata_type_list_info_copyright}, {"title", ma_dr_wav_metadata_type_list_info_title},
	{"artist", ma_dr_wav_metadata_type_list_info_artist}, {"comment", ma_dr_wav_metadata_type_list_info_comment}, {"date", ma_dr_wav_metadata_type_list_info_date},
	{"genre", ma_dr_wav_metadata_type_list_info_genre}, {"album", ma_dr_wav_metadata_type_list_info_album}, {"tracknumber", ma_dr_wav_metadata_type_list_info_tracknumber},
	{"location", ma_dr_wav_metadata_type_list_info_location}, {"organization", ma_dr_wav_metadata_type_list_info_organization}, {"keywords", ma_dr_wav_metadata_type_list_info_keywords},
	{"medium", ma_dr_wav_metadata_type_list_info_medium}, {"description", ma_dr_wav_metadata_type_list_info_description}};
static const EnumTable<ma_dr_wav_smpl_loop_type> LOOPS{{"forward", ma_dr_wav_smpl_loop_type_forward}, {"pingpong", ma_dr_wav_smpl_loop_type_pingpong}, {"backward", ma_dr_wav_smpl_loop_type_backward}};
static const EnumTable<ma_dr_wav_metadata_location> LOCATIONS{{"top_level", ma_dr_wav_metadata_location_top_level}, {"info_list", ma_dr_wav_metadata_location_inside_info_list}, {"adtl_list", ma_dr_wav_metadata_location_inside_adtl_list}};

// the "type" of a metadata dict
enum MetaKind { MT_CUE = 1, MT_SMPL, MT_INST, MT_ACID, MT_BEXT, MT_LABEL, MT_NOTE, MT_REGION, MT_INFO, MT_UNKNOWN };
static const EnumTable<MetaKind> KINDS{{"cue", MT_CUE}, {"smpl", MT_SMPL}, {"inst", MT_INST}, {"acid", MT_ACID}, {"bext", MT_BEXT}, {"label", MT_LABEL}, {"note", MT_NOTE}, {"region", MT_REGION}, {"info", MT_INFO}, {"unknown", MT_UNKNOWN}};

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
			pts.push_back(dictOf({{"id", I(p.id)}, {"play_order_position", I(p.playOrderPosition)}, {"data_chunk_id", Value::String(fourcc(p.dataChunkId))}, {"chunk_start", I(p.chunkStart)}, {"block_start", I(p.blockStart)}, {"sample_offset", I(p.sampleOffset)}}));
		}
		return dictOf({{"type", I(MT_CUE)}, {"points", Value::List(pts)}});
	}
	case ma_dr_wav_metadata_type_smpl: {
		std::vector<Value> loops;
		for (ma_uint32 i = 0; i < d.smpl.sampleLoopCount; i++) {
			const auto &l = d.smpl.pLoops[i];
			loops.push_back(dictOf({{"cue_point_id", I(l.cuePointId)}, {"type", I(l.type)}, {"first_sample_offset", I(l.firstSampleOffset)}, {"last_sample_offset", I(l.lastSampleOffset)}, {"sample_fraction", I(l.sampleFraction)}, {"play_count", I(l.playCount)}}));
		}
		return dictOf({{"type", I(MT_SMPL)}, {"manufacturer_id", I(d.smpl.manufacturerId)}, {"product_id", I(d.smpl.productId)}, {"sample_period_nanoseconds", I(d.smpl.samplePeriodNanoseconds)}, {"midi_unity_note", I(d.smpl.midiUnityNote)}, {"midi_pitch_fraction", I(d.smpl.midiPitchFraction)},
		               {"smpte_format", I(d.smpl.smpteFormat)}, {"smpte_offset", I(d.smpl.smpteOffset)}, {"loops", Value::List(loops)}, {"sampler_data", B(d.smpl.pSamplerSpecificData, d.smpl.samplerSpecificDataSizeInBytes)}});
	}
	case ma_dr_wav_metadata_type_inst:
		return dictOf({{"type", I(MT_INST)}, {"midi_unity_note", I(d.inst.midiUnityNote)}, {"fine_tune_cents", I(d.inst.fineTuneCents)}, {"gain_decibels", I(d.inst.gainDecibels)}, {"low_note", I(d.inst.lowNote)}, {"high_note", I(d.inst.highNote)}, {"low_velocity", I(d.inst.lowVelocity)}, {"high_velocity", I(d.inst.highVelocity)}});
	case ma_dr_wav_metadata_type_acid:
		return dictOf({{"type", I(MT_ACID)}, {"flags", I(d.acid.flags)}, {"midi_unity_note", I(d.acid.midiUnityNote)}, {"num_beats", I(d.acid.numBeats)}, {"meter_denominator", I(d.acid.meterDenominator)}, {"meter_numerator", I(d.acid.meterNumerator)}, {"tempo", Value::Float(d.acid.tempo)}});
	case ma_dr_wav_metadata_type_bext:
		return dictOf({{"type", I(MT_BEXT)}, {"description", S(d.bext.pDescription, MA_DR_WAV_BEXT_DESCRIPTION_BYTES)}, {"originator_name", S(d.bext.pOriginatorName, MA_DR_WAV_BEXT_ORIGINATOR_NAME_BYTES)}, {"originator_reference", S(d.bext.pOriginatorReference, MA_DR_WAV_BEXT_ORIGINATOR_REF_BYTES)},
		               {"origination_date", S(d.bext.pOriginationDate, 10)}, {"origination_time", S(d.bext.pOriginationTime, 8)}, {"time_reference", I((long long)d.bext.timeReference)}, {"version", I(d.bext.version)},
		               {"coding_history", S(d.bext.pCodingHistory, d.bext.codingHistorySize)}, {"umid", B(d.bext.pUMID, MA_DR_WAV_BEXT_UMID_BYTES)}, {"loudness_value", I(d.bext.loudnessValue)}, {"loudness_range", I(d.bext.loudnessRange)},
		               {"max_true_peak_level", I(d.bext.maxTruePeakLevel)}, {"max_momentary_loudness", I(d.bext.maxMomentaryLoudness)}, {"max_short_term_loudness", I(d.bext.maxShortTermLoudness)}});
	case ma_dr_wav_metadata_type_list_label:
	case ma_dr_wav_metadata_type_list_note:
		return dictOf({{"type", I(m.type == ma_dr_wav_metadata_type_list_label ? MT_LABEL : MT_NOTE)}, {"cue_point_id", I(d.labelOrNote.cuePointId)}, {"text", S(d.labelOrNote.pString, d.labelOrNote.stringLength)}});
	case ma_dr_wav_metadata_type_list_labelled_cue_region: {
		const auto &r = d.labelledCueRegion;
		return dictOf({{"type", I(MT_REGION)}, {"cue_point_id", I(r.cuePointId)}, {"sample_length", I(r.sampleLength)}, {"purpose_id", Value::String(fourcc(r.purposeId))}, {"country", I(r.country)}, {"language", I(r.language)}, {"dialect", I(r.dialect)}, {"code_page", I(r.codePage)}, {"text", S(r.pString, r.stringLength)}});
	}
	case ma_dr_wav_metadata_type_unknown:
		return dictOf({{"type", I(MT_UNKNOWN)}, {"id", Value::String(fourcc(d.unknown.id))}, {"location", I(d.unknown.chunkLocation)}, {"data", B(d.unknown.pData, d.unknown.dataSizeInBytes)}});
	default: {
		for (const auto &k : INFO)
			if (k.second == m.type)
				return dictOf({{"type", I(MT_INFO)}, {"key", I(m.type)}, {"text", S(d.infoText.pString, d.infoText.stringLength)}});
		return dictOf({{"type", I(0)}});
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
template <class E> E pick(long long v, const EnumTable<E> &names, Opts &o, const char *what) { return enumOf(v, names, o.l, o.c, o.fn, what); }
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
	long long type = o.i("type", 0);
	ma_dr_wav_metadata m;
	memset(&m, 0, sizeof m);
	auto &d = m.data;
	if (type == MT_CUE) {
		st.cues.emplace_back();
		for (const auto &pv : listOpt(o, "points")) {
			Opts p(pv, fn + " cue point", line, col);
			ma_dr_wav_cue_point c;
			memset(&c, 0, sizeof c);
			c.id = u32(p, "id");
			c.playOrderPosition = u32(p, "play_order_position");
			id4(p, "data_chunk_id", "data", c.dataChunkId);
			c.chunkStart = u32(p, "chunk_start");
			c.blockStart = u32(p, "block_start");
			c.sampleOffset = u32(p, "sample_offset");
			p.done("id, play_order_position, data_chunk_id, chunk_start, block_start, sample_offset");
			st.cues.back().push_back(c);
		}
		m.type = ma_dr_wav_metadata_type_cue;
		d.cue.cuePointCount = (ma_uint32)st.cues.back().size();
		d.cue.pCuePoints = st.cues.back().data();
		o.done("type, points");
	} else if (type == MT_SMPL) {
		m.type = ma_dr_wav_metadata_type_smpl;
		d.smpl.manufacturerId = u32(o, "manufacturer_id");
		d.smpl.productId = u32(o, "product_id");
		d.smpl.samplePeriodNanoseconds = u32(o, "sample_period_nanoseconds");
		d.smpl.midiUnityNote = u32(o, "midi_unity_note");
		d.smpl.midiPitchFraction = u32(o, "midi_pitch_fraction");
		d.smpl.smpteFormat = u32(o, "smpte_format");
		d.smpl.smpteOffset = u32(o, "smpte_offset");
		st.loops.emplace_back();
		for (const auto &lv : listOpt(o, "loops")) {
			Opts p(lv, fn + " loop", line, col);
			ma_dr_wav_smpl_loop l;
			memset(&l, 0, sizeof l);
			l.cuePointId = u32(p, "cue_point_id");
			l.type = pick(p.i("type", ma_dr_wav_smpl_loop_type_forward), LOOPS, p, "loop type");
			l.firstSampleOffset = u32(p, "first_sample_offset");
			l.lastSampleOffset = u32(p, "last_sample_offset");
			l.sampleFraction = u32(p, "sample_fraction");
			l.playCount = u32(p, "play_count");
			p.done("cue_point_id, type, first_sample_offset, last_sample_offset, sample_fraction, play_count");
			st.loops.back().push_back(l);
		}
		d.smpl.sampleLoopCount = (ma_uint32)st.loops.back().size();
		d.smpl.pLoops = st.loops.back().data();
		std::string sd = blob(o, "sampler_data");
		d.smpl.samplerSpecificDataSizeInBytes = (ma_uint32)sd.size();
		d.smpl.pSamplerSpecificData = sd.empty() ? nullptr : st.bytes(sd);
		o.done("type, manufacturer_id, product_id, sample_period_nanoseconds, midi_unity_note, midi_pitch_fraction, smpte_format, smpte_offset, loops, sampler_data");
	} else if (type == MT_INST) {
		m.type = ma_dr_wav_metadata_type_inst;
		d.inst.midiUnityNote = s8(o, "midi_unity_note");
		d.inst.fineTuneCents = s8(o, "fine_tune_cents");
		d.inst.gainDecibels = s8(o, "gain_decibels");
		d.inst.lowNote = s8(o, "low_note");
		d.inst.highNote = s8(o, "high_note");
		d.inst.lowVelocity = s8(o, "low_velocity");
		d.inst.highVelocity = s8(o, "high_velocity");
		o.done("type, midi_unity_note, fine_tune_cents, gain_decibels, low_note, high_note, low_velocity, high_velocity");
	} else if (type == MT_ACID) {
		m.type = ma_dr_wav_metadata_type_acid;
		{
			Value fl = o.v("flags"); // one int or a list of AcidFlag members
			d.acid.flags = (ma_uint32)flagsOf(fl, fn + " \"flags\"", line, col);
		}
		d.acid.midiUnityNote = (ma_uint16)u32(o, "midi_unity_note", 0xFFFF);
		d.acid.numBeats = u32(o, "num_beats");
		d.acid.meterDenominator = (ma_uint16)u32(o, "meter_denominator", 0xFFFF);
		d.acid.meterNumerator = (ma_uint16)u32(o, "meter_numerator", 0xFFFF);
		d.acid.tempo = (float)o.f("tempo", 0);
		o.done("type, flags, midi_unity_note, num_beats, meter_denominator, meter_numerator, tempo");
	} else if (type == MT_BEXT) {
		m.type = ma_dr_wav_metadata_type_bext;
		d.bext.pDescription = st.str(fixedText(o, "description", MA_DR_WAV_BEXT_DESCRIPTION_BYTES));
		d.bext.pOriginatorName = st.str(fixedText(o, "originator_name", MA_DR_WAV_BEXT_ORIGINATOR_NAME_BYTES));
		d.bext.pOriginatorReference = st.str(fixedText(o, "originator_reference", MA_DR_WAV_BEXT_ORIGINATOR_REF_BYTES));
		std::string date = fixedText(o, "origination_date", 10), time = fixedText(o, "origination_time", 8);
		memcpy(d.bext.pOriginationDate, date.data(), date.size());
		memcpy(d.bext.pOriginationTime, time.data(), time.size());
		long long tr = o.i("time_reference", 0);
		if (tr < 0)
			throw ValueError(fn + ": \"time_reference\" must not be negative", line, col);
		d.bext.timeReference = (ma_uint64)tr;
		d.bext.version = (ma_uint16)u32(o, "version", 0xFFFF);
		std::string ch = o.s("coding_history", "");
		d.bext.codingHistorySize = (ma_uint32)ch.size();
		d.bext.pCodingHistory = ch.empty() ? nullptr : st.str(ch);
		std::string umid = blob(o, "umid");
		if (umid.size() > MA_DR_WAV_BEXT_UMID_BYTES)
			throw ValueError(fn + ": \"umid\" has at most 64 bytes", line, col);
		d.bext.pUMID = st.bytes(umid, MA_DR_WAV_BEXT_UMID_BYTES);
		d.bext.loudnessValue = (ma_uint16)u32(o, "loudness_value", 0xFFFF);
		d.bext.loudnessRange = (ma_uint16)u32(o, "loudness_range", 0xFFFF);
		d.bext.maxTruePeakLevel = (ma_uint16)u32(o, "max_true_peak_level", 0xFFFF);
		d.bext.maxMomentaryLoudness = (ma_uint16)u32(o, "max_momentary_loudness", 0xFFFF);
		d.bext.maxShortTermLoudness = (ma_uint16)u32(o, "max_short_term_loudness", 0xFFFF);
		o.done("type, description, originator_name, originator_reference, origination_date, origination_time, time_reference, version, coding_history, umid, loudness_value, loudness_range, max_true_peak_level, max_momentary_loudness, max_short_term_loudness");
	} else if (type == MT_LABEL || type == MT_NOTE) {
		m.type = type == MT_LABEL ? ma_dr_wav_metadata_type_list_label : ma_dr_wav_metadata_type_list_note;
		d.labelOrNote.cuePointId = u32(o, "cue_point_id");
		std::string t = o.s("text", "");
		d.labelOrNote.stringLength = (ma_uint32)t.size();
		d.labelOrNote.pString = st.str(t);
		o.done("type, cue_point_id, text");
	} else if (type == MT_REGION) {
		m.type = ma_dr_wav_metadata_type_list_labelled_cue_region;
		auto &r = d.labelledCueRegion;
		r.cuePointId = u32(o, "cue_point_id");
		r.sampleLength = u32(o, "sample_length");
		id4(o, "purpose_id", "rgn ", r.purposeId);
		r.country = (ma_uint16)u32(o, "country", 0xFFFF);
		r.language = (ma_uint16)u32(o, "language", 0xFFFF);
		r.dialect = (ma_uint16)u32(o, "dialect", 0xFFFF);
		r.codePage = (ma_uint16)u32(o, "code_page", 0xFFFF);
		std::string t = o.s("text", "");
		r.stringLength = (ma_uint32)t.size();
		r.pString = st.str(t);
		o.done("type, cue_point_id, sample_length, purpose_id, country, language, dialect, code_page, text");
	} else if (type == MT_INFO) {
		m.type = pick(o.i("key", -1), INFO, o, "info key");
		std::string t = o.s("text", "");
		d.infoText.stringLength = (ma_uint32)t.size();
		d.infoText.pString = st.str(t);
		o.done("type, key, text");
	} else if (type == MT_UNKNOWN) {
		m.type = ma_dr_wav_metadata_type_unknown;
		id4(o, "id", "", d.unknown.id);
		d.unknown.chunkLocation = pick(o.i("location", ma_dr_wav_metadata_location_top_level), LOCATIONS, o, "location");
		std::string data = blob(o, "data");
		d.unknown.dataSizeInBytes = (ma_uint32)data.size();
		d.unknown.pData = st.bytes(data);
		o.done("type, id, location, data");
	} else
		throw ValueError(fn + ": \"type\" must be a MetadataType member", line, col);
	st.items.push_back(m);
}

// --------------------------------------------------------------------------------------------------- reader
struct WavBox : Box<ma_dr_wav> {
	std::string bytes; // a WAV read from memory reads from here
};
static Value formatTagValue(ma_uint16 tag) {
	for (const auto &f : WAV_FORMATS)
		if (f.second == (int)tag)
			return Value::Int(tag);
	return Value::Int(-1); // WavFormat.OTHER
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
	if (!o.has("channels") || !o.has("sample_rate"))
		throw ValueError(o.fn + ": give \"channels\" and \"sample_rate\"", a.line, a.col);
	long long ch = o.i("channels", 0), sr = o.i("sample_rate", 0);
	if (ch < 1 || ch > 65535)
		throw ValueError(o.fn + ": \"channels\" must be from 1 to 65535", a.line, a.col);
	if (sr < 1 || sr > 0xFFFFFFFFLL)
		throw ValueError(o.fn + ": \"sample_rate\" must be positive", a.line, a.col);
	w.f.format = (ma_uint32)pick(o.i("format", MA_DR_WAVE_FORMAT_PCM), WAV_FORMATS, o, "format");
	if (w.f.format != MA_DR_WAVE_FORMAT_PCM && w.f.format != MA_DR_WAVE_FORMAT_IEEE_FLOAT && w.f.format != MA_DR_WAVE_FORMAT_ALAW && w.f.format != MA_DR_WAVE_FORMAT_MULAW)
		throw ValueError(o.fn + ": dr_wav writes WavFormat.PCM, IEEE_FLOAT, ALAW or MULAW", a.line, a.col);
	long long def = w.f.format == MA_DR_WAVE_FORMAT_PCM ? 16 : w.f.format == MA_DR_WAVE_FORMAT_IEEE_FLOAT ? 32 : 8;
	long long bits = o.i("bits_per_sample", def);
	bool ok = w.f.format == MA_DR_WAVE_FORMAT_PCM ? (bits == 8 || bits == 16 || bits == 24 || bits == 32) : w.f.format == MA_DR_WAVE_FORMAT_IEEE_FLOAT ? (bits == 32 || bits == 64) : bits == 8;
	if (!ok)
		throw ValueError(o.fn + ": \"bits_per_sample\" must be 8, 16, 24 or 32 for PCM, 32 or 64 for IEEE_FLOAT, 8 for ALAW and MULAW", a.line, a.col);
	w.f.container = pick(o.i("container", ma_dr_wav_container_riff), CONTAINERS, o, "container");
	if (w.f.container == ma_dr_wav_container_aiff || w.f.container == ma_dr_wav_container_rifx)
		throw ValueError(o.fn + ": dr_wav reads RIFX and AIFF but writes only Container.RIFF, W64 and RF64", a.line, a.col);
	w.f.channels = (ma_uint32)ch;
	w.f.sampleRate = (ma_uint32)sr;
	w.f.bitsPerSample = (ma_uint32)bits;
	Value m = o.v("metadata");
	if (m.type == ValueType::LIST)
		w.meta = static_cast<ListObject *>(m.ref.get())->elements;
	else if (m.type != ValueType::NONE)
		throw TypeError(o.fn + ": \"metadata\" must be a list of dicts", a.line, a.col);
	if (!w.meta.empty() && w.f.container == ma_dr_wav_container_w64)
		throw ValueError(o.fn + ": dr_wav writes metadata only into Container.RIFF and Container.RF64", a.line, a.col);
	o.done("channels, sample_rate, format, bits_per_sample, container, metadata");
	return w;
}
static const char *WRITER_OPTIONS = "options: \"channels\" and \"sample_rate\" (required), \"format\": a WavFormat member, PCM (default), IEEE_FLOAT, ALAW or MULAW; \"bits_per_sample\": 8, 16 (default for PCM), 24, 32 (default for IEEE_FLOAT) or 64; \"container\": a Container member, RIFF (default), W64 or RF64; \"metadata\": a list of dicts as Wav.get_metadata() returns them (riff and rf64 only).";

void registerWav(Module &m) {
	defEnum(m, "WavFormat", "How the samples of a WAV file are stored (its format tag). OTHER is a tag without a name here.", WAV_FORMATS, {{"OTHER", -1}});
	defEnum(m, "Container", "The kind of WAV file: RIFF, big-endian RIFX, Sony Wave64, 64-bit RF64 or AIFF.", CONTAINERS);
	defEnum(m, "MetadataType", "The kind of a metadata chunk (\"type\" of the dicts of get_metadata and of the metadata a writer takes). NONE is a chunk this library does not describe.", KINDS, {{"NONE", 0}});
	defEnum(m, "InfoKey", "Which text an \"info\" metadata chunk holds (\"key\").", INFO);
	defEnum(m, "LoopType", "How a sampler loop plays (\"type\" of an \"smpl\" loop).", LOOPS);
	defEnum(m, "ChunkLocation", "Where an unknown chunk sits in the file (\"location\").", LOCATIONS);
	m.enumeration("AcidFlag", "Flags of the ACID chunk (\"flags\" of an \"acid\" metadata dict): a list of members, or their ints ORed with ||.",
	              {{"ONE_SHOT", ma_dr_wav_acid_flag_one_shot}, {"ROOT_NOTE_SET", ma_dr_wav_acid_flag_root_note_set}, {"STRETCH", ma_dr_wav_acid_flag_stretch},
	               {"DISK_BASED", ma_dr_wav_acid_flag_disk_based}, {"ACIDIZER", ma_dr_wav_acid_flag_acidizer}});
	Class &W = m.cls("Wav", "A WAV file read with every detail dr_wav offers: RIFF, RIFX, Wave64, RF64 and AIFF containers; PCM, IEEE float, A-law, mu-law, MS ADPCM and IMA ADPCM; raw bytes; and every metadata chunk. The file closes when the object goes.");
	W.resource(releaseRes);
	W.ctor({{"source", "str | list[int]"}, {"options?", "dict"}, {"%metadata", "bool"}, {"%sequential", "bool"}}, "source: a path, or the bytes of a WAV file. options: \"metadata\": false skips reading metadata (default true); \"sequential\": true reads straight through without seeking (no metadata then).", [](Args &a) -> void * {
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
	W.method("get_format", {}, "WavFormat", "How samples are stored, a WavFormat member (OTHER for a format dr_wav has no name for; an extensible file is translated to its real format).", [](Args &a) { return (formatTagValue(self<ma_dr_wav>(a)->translatedFormatTag)); });
	W.method("get_container", {}, "Container", "A Container member.", [](Args &a) { return enumValue(self<ma_dr_wav>(a)->container); });
	W.method("get_fmt", {}, "dict[str, int | list[int]]", "The fmt chunk as stored: format_tag, channels, sample_rate, avg_bytes_per_sec, block_align, bits_per_sample, extended_size, valid_bits_per_sample, channel_mask, sub_format (16 bytes).", [](Args &a) {
		const ma_dr_wav_fmt &f = self<ma_dr_wav>(a)->fmt;
		return dictOf({{"format_tag", I(f.formatTag)}, {"channels", I(f.channels)}, {"sample_rate", I(f.sampleRate)}, {"avg_bytes_per_sec", I(f.avgBytesPerSec)}, {"block_align", I(f.blockAlign)}, {"bits_per_sample", I(f.bitsPerSample)},
		               {"extended_size", I(f.extendedSize)}, {"valid_bits_per_sample", I(f.validBitsPerSample)}, {"channel_mask", I(f.channelMask)}, {"sub_format", B(f.subFormat, 16)}});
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
	W.method("get_metadata", {}, "list[dict[str, json]]", "Every metadata chunk read, in file order. Each dict has \"type\": \"cue\" (points), \"smpl\" (sampler and loops), \"inst\", \"acid\", \"bext\" (broadcast extension), \"label\", \"note\", \"region\" (labelled cue region), \"info\" (key and text) or \"unknown\" (id, location, data). The same dicts are accepted by WavWriter.", [](Args &a) {
		ma_dr_wav *w = self<ma_dr_wav>(a);
		std::vector<Value> out;
		for (ma_uint32 i = 0; i < w->metadataCount; i++)
			out.push_back(metaValue(w->pMetadata[i]));
		return Value::List(out);
	});

	Class &WW = m.cls("WavWriter", "Writes a WAV file, or WAV bytes in memory, in any format and container dr_wav writes, with metadata. The file is complete when the writer goes or on finish().");
	WW.resource(releaseRes);
	WW.ctor({{"target", "str | None"}, {"options?", "dict"}, {"%channels", "int"}, {"%sample_rate", "int"}, {"%format", "WavFormat"}, {"%bits_per_sample", "int"}, {"%container", "Container"}, {"%metadata", "list[dict[str, json]]"}}, std::string("target: a path, or None to write into memory (finish() returns the bytes). ") + WRITER_OPTIONS, [](Args &a) -> void * {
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

	WW.staticFn("target_write_size_bytes", {{"options", "dict[str, json]"}, {"frames", "int"}}, "int", std::string("The size in bytes of a WAV file with this many frames. ") + WRITER_OPTIONS, [](Args &a) {
		Opts o(a, 0, "Audio.WavWriter.target_write_size_bytes");
		WriterSpec spec = writerSpec(o, a);
		if (a.i(1) < 0)
			throw ValueError("Audio.WavWriter.target_write_size_bytes: frames must not be negative", a.line, a.col);
		MetaStore st;
		for (const auto &v : spec.meta)
			addMeta(st, v, a.line, a.col);
		return I((long long)ma_dr_wav_target_write_size_bytes(&spec.f, (ma_uint64)a.i(1), st.items.empty() ? nullptr : st.items.data(), (ma_uint32)st.items.size()));
	});
	m.fn("wav_version_string", {}, "str", "The version of dr_wav inside miniaudio.", [](Args &) { return Value::String(ma_dr_wav_version_string()); });
}
} // namespace yaudio
