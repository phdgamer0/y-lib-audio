// Audio: playback, capture, mixing, 3D sound, decoding, encoding, generators, filters and WAV files (miniaudio).
#include "src/core.hpp"

extern "C" void YlangLoadModule(std::shared_ptr<Env> env, const std::vector<std::string> &symbols) {
	ymmlib::Module m(env, symbols, "Audio", "Sound for y-- on miniaudio: an engine that mixes and spatializes sounds, low-level devices for playback and capture, decoding of WAV, FLAC, MP3 and Ogg Vorbis, WAV writing, generators, filters, effects, resampling and detailed WAV access. Every object releases what it holds when it goes; samples are lists of floats, interleaved.");
	yaudio::callFn.reset(new ymmlib::Caller(m.caller()));
	yaudio::registerEnums(m);
	yaudio::registerEngine(m);
	yaudio::registerSources(m);
	yaudio::registerDevice(m);
	yaudio::registerDsp(m);
	yaudio::registerWav(m);
	m.finish();
}
