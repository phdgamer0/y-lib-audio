/* The dr_wav declarations of miniaudio 0.11.26 (miniaudio.h lines 62137-62565). miniaudio keeps them in its
   implementation section, so C++ files that only include the header cannot see them. Regenerate on upgrade:
   sed -n '/^#ifndef ma_dr_wav_h/,/^\/\* dr_wav_h end/p' miniaudio.h. Include after miniaudio.h. */
#ifndef ma_dr_wav_h
#define ma_dr_wav_h
#ifdef __cplusplus
extern "C" {
#endif
#define MA_DR_WAV_STRINGIFY(x)      #x
#define MA_DR_WAV_XSTRINGIFY(x)     MA_DR_WAV_STRINGIFY(x)
#define MA_DR_WAV_VERSION_MAJOR     0
#define MA_DR_WAV_VERSION_MINOR     14
#define MA_DR_WAV_VERSION_REVISION  6
#define MA_DR_WAV_VERSION_STRING    MA_DR_WAV_XSTRINGIFY(MA_DR_WAV_VERSION_MAJOR) "." MA_DR_WAV_XSTRINGIFY(MA_DR_WAV_VERSION_MINOR) "." MA_DR_WAV_XSTRINGIFY(MA_DR_WAV_VERSION_REVISION)
#include <stddef.h>
#define MA_DR_WAVE_FORMAT_PCM          0x1
#define MA_DR_WAVE_FORMAT_ADPCM        0x2
#define MA_DR_WAVE_FORMAT_IEEE_FLOAT   0x3
#define MA_DR_WAVE_FORMAT_ALAW         0x6
#define MA_DR_WAVE_FORMAT_MULAW        0x7
#define MA_DR_WAVE_FORMAT_DTS          0x8
#define MA_DR_WAVE_FORMAT_DVI_ADPCM    0x11
#define MA_DR_WAVE_FORMAT_EXTENSIBLE   0xFFFE
#define MA_DR_WAV_SEQUENTIAL            0x00000001
#define MA_DR_WAV_WITH_METADATA         0x00000002
MA_API void ma_dr_wav_version(ma_uint32* pMajor, ma_uint32* pMinor, ma_uint32* pRevision);
MA_API const char* ma_dr_wav_version_string(void);
typedef enum
{
    MA_DR_WAV_SEEK_SET,
    MA_DR_WAV_SEEK_CUR,
    MA_DR_WAV_SEEK_END
} ma_dr_wav_seek_origin;
typedef enum
{
    ma_dr_wav_container_riff,
    ma_dr_wav_container_rifx,
    ma_dr_wav_container_w64,
    ma_dr_wav_container_rf64,
    ma_dr_wav_container_aiff
} ma_dr_wav_container;
typedef struct
{
    union
    {
        ma_uint8 fourcc[4];
        ma_uint8 guid[16];
    } id;
    ma_uint64 sizeInBytes;
    unsigned int paddingSize;
} ma_dr_wav_chunk_header;
typedef struct
{
    ma_uint16 formatTag;
    ma_uint16 channels;
    ma_uint32 sampleRate;
    ma_uint32 avgBytesPerSec;
    ma_uint16 blockAlign;
    ma_uint16 bitsPerSample;
    ma_uint16 extendedSize;
    ma_uint16 validBitsPerSample;
    ma_uint32 channelMask;
    ma_uint8 subFormat[16];
} ma_dr_wav_fmt;
MA_API ma_uint16 ma_dr_wav_fmt_get_format(const ma_dr_wav_fmt* pFMT);
typedef size_t (* ma_dr_wav_read_proc)(void* pUserData, void* pBufferOut, size_t bytesToRead);
typedef size_t (* ma_dr_wav_write_proc)(void* pUserData, const void* pData, size_t bytesToWrite);
typedef ma_bool32 (* ma_dr_wav_seek_proc)(void* pUserData, int offset, ma_dr_wav_seek_origin origin);
typedef ma_bool32 (* ma_dr_wav_tell_proc)(void* pUserData, ma_int64* pCursor);
typedef ma_uint64 (* ma_dr_wav_chunk_proc)(void* pChunkUserData, ma_dr_wav_read_proc onRead, ma_dr_wav_seek_proc onSeek, void* pReadSeekUserData, const ma_dr_wav_chunk_header* pChunkHeader, ma_dr_wav_container container, const ma_dr_wav_fmt* pFMT);
typedef struct
{
    const ma_uint8* data;
    size_t dataSize;
    size_t currentReadPos;
} ma_dr_wav__memory_stream;
typedef struct
{
    void** ppData;
    size_t* pDataSize;
    size_t dataSize;
    size_t dataCapacity;
    size_t currentWritePos;
} ma_dr_wav__memory_stream_write;
typedef struct
{
    ma_dr_wav_container container;
    ma_uint32 format;
    ma_uint32 channels;
    ma_uint32 sampleRate;
    ma_uint32 bitsPerSample;
} ma_dr_wav_data_format;
typedef enum
{
    ma_dr_wav_metadata_type_none                        = 0,
    ma_dr_wav_metadata_type_unknown                     = 1 << 0,
    ma_dr_wav_metadata_type_smpl                        = 1 << 1,
    ma_dr_wav_metadata_type_inst                        = 1 << 2,
    ma_dr_wav_metadata_type_cue                         = 1 << 3,
    ma_dr_wav_metadata_type_acid                        = 1 << 4,
    ma_dr_wav_metadata_type_bext                        = 1 << 5,
    ma_dr_wav_metadata_type_list_label                  = 1 << 6,
    ma_dr_wav_metadata_type_list_note                   = 1 << 7,
    ma_dr_wav_metadata_type_list_labelled_cue_region    = 1 << 8,
    ma_dr_wav_metadata_type_list_info_software          = 1 << 9,
    ma_dr_wav_metadata_type_list_info_copyright         = 1 << 10,
    ma_dr_wav_metadata_type_list_info_title             = 1 << 11,
    ma_dr_wav_metadata_type_list_info_artist            = 1 << 12,
    ma_dr_wav_metadata_type_list_info_comment           = 1 << 13,
    ma_dr_wav_metadata_type_list_info_date              = 1 << 14,
    ma_dr_wav_metadata_type_list_info_genre             = 1 << 15,
    ma_dr_wav_metadata_type_list_info_album             = 1 << 16,
    ma_dr_wav_metadata_type_list_info_tracknumber       = 1 << 17,
    ma_dr_wav_metadata_type_list_info_location          = 1 << 18,
    ma_dr_wav_metadata_type_list_info_organization      = 1 << 19,
    ma_dr_wav_metadata_type_list_info_keywords          = 1 << 20,
    ma_dr_wav_metadata_type_list_info_medium            = 1 << 21,
    ma_dr_wav_metadata_type_list_info_description       = 1 << 22,
    ma_dr_wav_metadata_type_list_all_info_strings       = ma_dr_wav_metadata_type_list_info_software
                                                    | ma_dr_wav_metadata_type_list_info_copyright
                                                    | ma_dr_wav_metadata_type_list_info_title
                                                    | ma_dr_wav_metadata_type_list_info_artist
                                                    | ma_dr_wav_metadata_type_list_info_comment
                                                    | ma_dr_wav_metadata_type_list_info_date
                                                    | ma_dr_wav_metadata_type_list_info_genre
                                                    | ma_dr_wav_metadata_type_list_info_album
                                                    | ma_dr_wav_metadata_type_list_info_tracknumber
                                                    | ma_dr_wav_metadata_type_list_info_location
                                                    | ma_dr_wav_metadata_type_list_info_organization
                                                    | ma_dr_wav_metadata_type_list_info_keywords
                                                    | ma_dr_wav_metadata_type_list_info_medium
                                                    | ma_dr_wav_metadata_type_list_info_description,
    ma_dr_wav_metadata_type_list_all_adtl               = ma_dr_wav_metadata_type_list_label
                                                    | ma_dr_wav_metadata_type_list_note
                                                    | ma_dr_wav_metadata_type_list_labelled_cue_region,
    ma_dr_wav_metadata_type_all                         = -2,
    ma_dr_wav_metadata_type_all_including_unknown       = -1
} ma_dr_wav_metadata_type;
typedef enum
{
    ma_dr_wav_smpl_loop_type_forward  = 0,
    ma_dr_wav_smpl_loop_type_pingpong = 1,
    ma_dr_wav_smpl_loop_type_backward = 2
} ma_dr_wav_smpl_loop_type;
typedef struct
{
    ma_uint32 cuePointId;
    ma_uint32 type;
    ma_uint32 firstSampleOffset;
    ma_uint32 lastSampleOffset;
    ma_uint32 sampleFraction;
    ma_uint32 playCount;
} ma_dr_wav_smpl_loop;
typedef struct
{
    ma_uint32 manufacturerId;
    ma_uint32 productId;
    ma_uint32 samplePeriodNanoseconds;
    ma_uint32 midiUnityNote;
    ma_uint32 midiPitchFraction;
    ma_uint32 smpteFormat;
    ma_uint32 smpteOffset;
    ma_uint32 sampleLoopCount;
    ma_uint32 samplerSpecificDataSizeInBytes;
    ma_dr_wav_smpl_loop* pLoops;
    ma_uint8* pSamplerSpecificData;
} ma_dr_wav_smpl;
typedef struct
{
    ma_int8 midiUnityNote;
    ma_int8 fineTuneCents;
    ma_int8 gainDecibels;
    ma_int8 lowNote;
    ma_int8 highNote;
    ma_int8 lowVelocity;
    ma_int8 highVelocity;
} ma_dr_wav_inst;
typedef struct
{
    ma_uint32 id;
    ma_uint32 playOrderPosition;
    ma_uint8 dataChunkId[4];
    ma_uint32 chunkStart;
    ma_uint32 blockStart;
    ma_uint32 sampleOffset;
} ma_dr_wav_cue_point;
typedef struct
{
    ma_uint32 cuePointCount;
    ma_dr_wav_cue_point *pCuePoints;
} ma_dr_wav_cue;
typedef enum
{
    ma_dr_wav_acid_flag_one_shot      = 1,
    ma_dr_wav_acid_flag_root_note_set = 2,
    ma_dr_wav_acid_flag_stretch       = 4,
    ma_dr_wav_acid_flag_disk_based    = 8,
    ma_dr_wav_acid_flag_acidizer      = 16
} ma_dr_wav_acid_flag;
typedef struct
{
    ma_uint32 flags;
    ma_uint16 midiUnityNote;
    ma_uint16 reserved1;
    float reserved2;
    ma_uint32 numBeats;
    ma_uint16 meterDenominator;
    ma_uint16 meterNumerator;
    float tempo;
} ma_dr_wav_acid;
typedef struct
{
    ma_uint32 cuePointId;
    ma_uint32 stringLength;
    char* pString;
} ma_dr_wav_list_label_or_note;
typedef struct
{
    char* pDescription;
    char* pOriginatorName;
    char* pOriginatorReference;
    char  pOriginationDate[10];
    char  pOriginationTime[8];
    ma_uint64 timeReference;
    ma_uint16 version;
    char* pCodingHistory;
    ma_uint32 codingHistorySize;
    ma_uint8* pUMID;
    ma_uint16 loudnessValue;
    ma_uint16 loudnessRange;
    ma_uint16 maxTruePeakLevel;
    ma_uint16 maxMomentaryLoudness;
    ma_uint16 maxShortTermLoudness;
} ma_dr_wav_bext;
typedef struct
{
    ma_uint32 stringLength;
    char* pString;
} ma_dr_wav_list_info_text;
typedef struct
{
    ma_uint32 cuePointId;
    ma_uint32 sampleLength;
    ma_uint8 purposeId[4];
    ma_uint16 country;
    ma_uint16 language;
    ma_uint16 dialect;
    ma_uint16 codePage;
    ma_uint32 stringLength;
    char* pString;
} ma_dr_wav_list_labelled_cue_region;
typedef enum
{
    ma_dr_wav_metadata_location_invalid,
    ma_dr_wav_metadata_location_top_level,
    ma_dr_wav_metadata_location_inside_info_list,
    ma_dr_wav_metadata_location_inside_adtl_list
} ma_dr_wav_metadata_location;
typedef struct
{
    ma_uint8 id[4];
    ma_dr_wav_metadata_location chunkLocation;
    ma_uint32 dataSizeInBytes;
    ma_uint8* pData;
} ma_dr_wav_unknown_metadata;
typedef struct
{
    ma_dr_wav_metadata_type type;
    union
    {
        ma_dr_wav_cue cue;
        ma_dr_wav_smpl smpl;
        ma_dr_wav_acid acid;
        ma_dr_wav_inst inst;
        ma_dr_wav_bext bext;
        ma_dr_wav_list_label_or_note labelOrNote;
        ma_dr_wav_list_labelled_cue_region labelledCueRegion;
        ma_dr_wav_list_info_text infoText;
        ma_dr_wav_unknown_metadata unknown;
    } data;
} ma_dr_wav_metadata;
typedef struct
{
    ma_dr_wav_read_proc onRead;
    ma_dr_wav_write_proc onWrite;
    ma_dr_wav_seek_proc onSeek;
    ma_dr_wav_tell_proc onTell;
    void* pUserData;
    ma_allocation_callbacks allocationCallbacks;
    ma_dr_wav_container container;
    ma_dr_wav_fmt fmt;
    ma_uint32 sampleRate;
    ma_uint16 channels;
    ma_uint16 bitsPerSample;
    ma_uint16 translatedFormatTag;
    ma_uint64 totalPCMFrameCount;
    ma_uint64 dataChunkDataSize;
    ma_uint64 dataChunkDataPos;
    ma_uint64 bytesRemaining;
    ma_uint64 readCursorInPCMFrames;
    ma_uint64 dataChunkDataSizeTargetWrite;
    ma_bool32 isSequentialWrite;
    ma_dr_wav_metadata* pMetadata;
    ma_uint32 metadataCount;
    ma_dr_wav__memory_stream memoryStream;
    ma_dr_wav__memory_stream_write memoryStreamWrite;
    struct
    {
        ma_uint32 bytesRemainingInBlock;
        ma_uint16 predictor[2];
        ma_int32  delta[2];
        ma_int32  cachedFrames[4];
        ma_uint32 cachedFrameCount;
        ma_int32  prevFrames[2][2];
    } msadpcm;
    struct
    {
        ma_uint32 bytesRemainingInBlock;
        ma_int32  predictor[2];
        ma_int32  stepIndex[2];
        ma_int32  cachedFrames[16];
        ma_uint32 cachedFrameCount;
    } ima;
    struct
    {
        ma_bool8 isLE;
        ma_bool8 isUnsigned;
    } aiff;
} ma_dr_wav;
MA_API ma_bool32 ma_dr_wav_init(ma_dr_wav* pWav, ma_dr_wav_read_proc onRead, ma_dr_wav_seek_proc onSeek, ma_dr_wav_tell_proc onTell, void* pUserData, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_ex(ma_dr_wav* pWav, ma_dr_wav_read_proc onRead, ma_dr_wav_seek_proc onSeek, ma_dr_wav_tell_proc onTell, ma_dr_wav_chunk_proc onChunk, void* pReadSeekTellUserData, void* pChunkUserData, ma_uint32 flags, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_with_metadata(ma_dr_wav* pWav, ma_dr_wav_read_proc onRead, ma_dr_wav_seek_proc onSeek, ma_dr_wav_tell_proc onTell, void* pUserData, ma_uint32 flags, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_write(ma_dr_wav* pWav, const ma_dr_wav_data_format* pFormat, ma_dr_wav_write_proc onWrite, ma_dr_wav_seek_proc onSeek, void* pUserData, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_write_sequential(ma_dr_wav* pWav, const ma_dr_wav_data_format* pFormat, ma_uint64 totalSampleCount, ma_dr_wav_write_proc onWrite, void* pUserData, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_write_sequential_pcm_frames(ma_dr_wav* pWav, const ma_dr_wav_data_format* pFormat, ma_uint64 totalPCMFrameCount, ma_dr_wav_write_proc onWrite, void* pUserData, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_write_with_metadata(ma_dr_wav* pWav, const ma_dr_wav_data_format* pFormat, ma_dr_wav_write_proc onWrite, ma_dr_wav_seek_proc onSeek, void* pUserData, const ma_allocation_callbacks* pAllocationCallbacks, ma_dr_wav_metadata* pMetadata, ma_uint32 metadataCount);
MA_API ma_uint64 ma_dr_wav_target_write_size_bytes(const ma_dr_wav_data_format* pFormat, ma_uint64 totalFrameCount, ma_dr_wav_metadata* pMetadata, ma_uint32 metadataCount);
MA_API ma_dr_wav_metadata* ma_dr_wav_take_ownership_of_metadata(ma_dr_wav* pWav);
MA_API ma_result ma_dr_wav_uninit(ma_dr_wav* pWav);
MA_API size_t ma_dr_wav_read_raw(ma_dr_wav* pWav, size_t bytesToRead, void* pBufferOut);
MA_API ma_uint64 ma_dr_wav_read_pcm_frames(ma_dr_wav* pWav, ma_uint64 framesToRead, void* pBufferOut);
MA_API ma_uint64 ma_dr_wav_read_pcm_frames_le(ma_dr_wav* pWav, ma_uint64 framesToRead, void* pBufferOut);
MA_API ma_uint64 ma_dr_wav_read_pcm_frames_be(ma_dr_wav* pWav, ma_uint64 framesToRead, void* pBufferOut);
MA_API ma_bool32 ma_dr_wav_seek_to_pcm_frame(ma_dr_wav* pWav, ma_uint64 targetFrameIndex);
MA_API ma_result ma_dr_wav_get_cursor_in_pcm_frames(ma_dr_wav* pWav, ma_uint64* pCursor);
MA_API ma_result ma_dr_wav_get_length_in_pcm_frames(ma_dr_wav* pWav, ma_uint64* pLength);
MA_API size_t ma_dr_wav_write_raw(ma_dr_wav* pWav, size_t bytesToWrite, const void* pData);
MA_API ma_uint64 ma_dr_wav_write_pcm_frames(ma_dr_wav* pWav, ma_uint64 framesToWrite, const void* pData);
MA_API ma_uint64 ma_dr_wav_write_pcm_frames_le(ma_dr_wav* pWav, ma_uint64 framesToWrite, const void* pData);
MA_API ma_uint64 ma_dr_wav_write_pcm_frames_be(ma_dr_wav* pWav, ma_uint64 framesToWrite, const void* pData);
#ifndef MA_DR_WAV_NO_CONVERSION_API
MA_API ma_uint64 ma_dr_wav_read_pcm_frames_s16(ma_dr_wav* pWav, ma_uint64 framesToRead, ma_int16* pBufferOut);
MA_API ma_uint64 ma_dr_wav_read_pcm_frames_s16le(ma_dr_wav* pWav, ma_uint64 framesToRead, ma_int16* pBufferOut);
MA_API ma_uint64 ma_dr_wav_read_pcm_frames_s16be(ma_dr_wav* pWav, ma_uint64 framesToRead, ma_int16* pBufferOut);
MA_API void ma_dr_wav_u8_to_s16(ma_int16* pOut, const ma_uint8* pIn, size_t sampleCount);
MA_API void ma_dr_wav_s24_to_s16(ma_int16* pOut, const ma_uint8* pIn, size_t sampleCount);
MA_API void ma_dr_wav_s32_to_s16(ma_int16* pOut, const ma_int32* pIn, size_t sampleCount);
MA_API void ma_dr_wav_f32_to_s16(ma_int16* pOut, const float* pIn, size_t sampleCount);
MA_API void ma_dr_wav_f64_to_s16(ma_int16* pOut, const double* pIn, size_t sampleCount);
MA_API void ma_dr_wav_alaw_to_s16(ma_int16* pOut, const ma_uint8* pIn, size_t sampleCount);
MA_API void ma_dr_wav_mulaw_to_s16(ma_int16* pOut, const ma_uint8* pIn, size_t sampleCount);
MA_API ma_uint64 ma_dr_wav_read_pcm_frames_f32(ma_dr_wav* pWav, ma_uint64 framesToRead, float* pBufferOut);
MA_API ma_uint64 ma_dr_wav_read_pcm_frames_f32le(ma_dr_wav* pWav, ma_uint64 framesToRead, float* pBufferOut);
MA_API ma_uint64 ma_dr_wav_read_pcm_frames_f32be(ma_dr_wav* pWav, ma_uint64 framesToRead, float* pBufferOut);
MA_API void ma_dr_wav_u8_to_f32(float* pOut, const ma_uint8* pIn, size_t sampleCount);
MA_API void ma_dr_wav_s16_to_f32(float* pOut, const ma_int16* pIn, size_t sampleCount);
MA_API void ma_dr_wav_s24_to_f32(float* pOut, const ma_uint8* pIn, size_t sampleCount);
MA_API void ma_dr_wav_s32_to_f32(float* pOut, const ma_int32* pIn, size_t sampleCount);
MA_API void ma_dr_wav_f64_to_f32(float* pOut, const double* pIn, size_t sampleCount);
MA_API void ma_dr_wav_alaw_to_f32(float* pOut, const ma_uint8* pIn, size_t sampleCount);
MA_API void ma_dr_wav_mulaw_to_f32(float* pOut, const ma_uint8* pIn, size_t sampleCount);
MA_API ma_uint64 ma_dr_wav_read_pcm_frames_s32(ma_dr_wav* pWav, ma_uint64 framesToRead, ma_int32* pBufferOut);
MA_API ma_uint64 ma_dr_wav_read_pcm_frames_s32le(ma_dr_wav* pWav, ma_uint64 framesToRead, ma_int32* pBufferOut);
MA_API ma_uint64 ma_dr_wav_read_pcm_frames_s32be(ma_dr_wav* pWav, ma_uint64 framesToRead, ma_int32* pBufferOut);
MA_API void ma_dr_wav_u8_to_s32(ma_int32* pOut, const ma_uint8* pIn, size_t sampleCount);
MA_API void ma_dr_wav_s16_to_s32(ma_int32* pOut, const ma_int16* pIn, size_t sampleCount);
MA_API void ma_dr_wav_s24_to_s32(ma_int32* pOut, const ma_uint8* pIn, size_t sampleCount);
MA_API void ma_dr_wav_f32_to_s32(ma_int32* pOut, const float* pIn, size_t sampleCount);
MA_API void ma_dr_wav_f64_to_s32(ma_int32* pOut, const double* pIn, size_t sampleCount);
MA_API void ma_dr_wav_alaw_to_s32(ma_int32* pOut, const ma_uint8* pIn, size_t sampleCount);
MA_API void ma_dr_wav_mulaw_to_s32(ma_int32* pOut, const ma_uint8* pIn, size_t sampleCount);
#endif
#ifndef MA_DR_WAV_NO_STDIO
MA_API ma_bool32 ma_dr_wav_init_file(ma_dr_wav* pWav, const char* filename, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_file_ex(ma_dr_wav* pWav, const char* filename, ma_dr_wav_chunk_proc onChunk, void* pChunkUserData, ma_uint32 flags, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_file_w(ma_dr_wav* pWav, const wchar_t* filename, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_file_ex_w(ma_dr_wav* pWav, const wchar_t* filename, ma_dr_wav_chunk_proc onChunk, void* pChunkUserData, ma_uint32 flags, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_file_with_metadata(ma_dr_wav* pWav, const char* filename, ma_uint32 flags, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_file_with_metadata_w(ma_dr_wav* pWav, const wchar_t* filename, ma_uint32 flags, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_file_write(ma_dr_wav* pWav, const char* filename, const ma_dr_wav_data_format* pFormat, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_file_write_sequential(ma_dr_wav* pWav, const char* filename, const ma_dr_wav_data_format* pFormat, ma_uint64 totalSampleCount, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_file_write_sequential_pcm_frames(ma_dr_wav* pWav, const char* filename, const ma_dr_wav_data_format* pFormat, ma_uint64 totalPCMFrameCount, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_file_write_w(ma_dr_wav* pWav, const wchar_t* filename, const ma_dr_wav_data_format* pFormat, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_file_write_sequential_w(ma_dr_wav* pWav, const wchar_t* filename, const ma_dr_wav_data_format* pFormat, ma_uint64 totalSampleCount, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_file_write_sequential_pcm_frames_w(ma_dr_wav* pWav, const wchar_t* filename, const ma_dr_wav_data_format* pFormat, ma_uint64 totalPCMFrameCount, const ma_allocation_callbacks* pAllocationCallbacks);
#endif
MA_API ma_bool32 ma_dr_wav_init_memory(ma_dr_wav* pWav, const void* data, size_t dataSize, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_memory_ex(ma_dr_wav* pWav, const void* data, size_t dataSize, ma_dr_wav_chunk_proc onChunk, void* pChunkUserData, ma_uint32 flags, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_memory_with_metadata(ma_dr_wav* pWav, const void* data, size_t dataSize, ma_uint32 flags, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_memory_write(ma_dr_wav* pWav, void** ppData, size_t* pDataSize, const ma_dr_wav_data_format* pFormat, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_memory_write_sequential(ma_dr_wav* pWav, void** ppData, size_t* pDataSize, const ma_dr_wav_data_format* pFormat, ma_uint64 totalSampleCount, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_bool32 ma_dr_wav_init_memory_write_sequential_pcm_frames(ma_dr_wav* pWav, void** ppData, size_t* pDataSize, const ma_dr_wav_data_format* pFormat, ma_uint64 totalPCMFrameCount, const ma_allocation_callbacks* pAllocationCallbacks);
#ifndef MA_DR_WAV_NO_CONVERSION_API
MA_API ma_int16* ma_dr_wav_open_and_read_pcm_frames_s16(ma_dr_wav_read_proc onRead, ma_dr_wav_seek_proc onSeek, ma_dr_wav_tell_proc onTell, void* pUserData, unsigned int* channelsOut, unsigned int* sampleRateOut, ma_uint64* totalFrameCountOut, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API float* ma_dr_wav_open_and_read_pcm_frames_f32(ma_dr_wav_read_proc onRead, ma_dr_wav_seek_proc onSeek, ma_dr_wav_tell_proc onTell, void* pUserData, unsigned int* channelsOut, unsigned int* sampleRateOut, ma_uint64* totalFrameCountOut, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_int32* ma_dr_wav_open_and_read_pcm_frames_s32(ma_dr_wav_read_proc onRead, ma_dr_wav_seek_proc onSeek, ma_dr_wav_tell_proc onTell, void* pUserData, unsigned int* channelsOut, unsigned int* sampleRateOut, ma_uint64* totalFrameCountOut, const ma_allocation_callbacks* pAllocationCallbacks);
#ifndef MA_DR_WAV_NO_STDIO
MA_API ma_int16* ma_dr_wav_open_file_and_read_pcm_frames_s16(const char* filename, unsigned int* channelsOut, unsigned int* sampleRateOut, ma_uint64* totalFrameCountOut, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API float* ma_dr_wav_open_file_and_read_pcm_frames_f32(const char* filename, unsigned int* channelsOut, unsigned int* sampleRateOut, ma_uint64* totalFrameCountOut, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_int32* ma_dr_wav_open_file_and_read_pcm_frames_s32(const char* filename, unsigned int* channelsOut, unsigned int* sampleRateOut, ma_uint64* totalFrameCountOut, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_int16* ma_dr_wav_open_file_and_read_pcm_frames_s16_w(const wchar_t* filename, unsigned int* channelsOut, unsigned int* sampleRateOut, ma_uint64* totalFrameCountOut, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API float* ma_dr_wav_open_file_and_read_pcm_frames_f32_w(const wchar_t* filename, unsigned int* channelsOut, unsigned int* sampleRateOut, ma_uint64* totalFrameCountOut, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_int32* ma_dr_wav_open_file_and_read_pcm_frames_s32_w(const wchar_t* filename, unsigned int* channelsOut, unsigned int* sampleRateOut, ma_uint64* totalFrameCountOut, const ma_allocation_callbacks* pAllocationCallbacks);
#endif
MA_API ma_int16* ma_dr_wav_open_memory_and_read_pcm_frames_s16(const void* data, size_t dataSize, unsigned int* channelsOut, unsigned int* sampleRateOut, ma_uint64* totalFrameCountOut, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API float* ma_dr_wav_open_memory_and_read_pcm_frames_f32(const void* data, size_t dataSize, unsigned int* channelsOut, unsigned int* sampleRateOut, ma_uint64* totalFrameCountOut, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_int32* ma_dr_wav_open_memory_and_read_pcm_frames_s32(const void* data, size_t dataSize, unsigned int* channelsOut, unsigned int* sampleRateOut, ma_uint64* totalFrameCountOut, const ma_allocation_callbacks* pAllocationCallbacks);
#endif
MA_API void ma_dr_wav_free(void* p, const ma_allocation_callbacks* pAllocationCallbacks);
MA_API ma_uint16 ma_dr_wav_bytes_to_u16(const ma_uint8* data);
MA_API ma_int16 ma_dr_wav_bytes_to_s16(const ma_uint8* data);
MA_API ma_uint32 ma_dr_wav_bytes_to_u32(const ma_uint8* data);
MA_API ma_int32 ma_dr_wav_bytes_to_s32(const ma_uint8* data);
MA_API ma_uint64 ma_dr_wav_bytes_to_u64(const ma_uint8* data);
MA_API ma_int64 ma_dr_wav_bytes_to_s64(const ma_uint8* data);
MA_API float ma_dr_wav_bytes_to_f32(const ma_uint8* data);
MA_API ma_bool32 ma_dr_wav_guid_equal(const ma_uint8 a[16], const ma_uint8 b[16]);
MA_API ma_bool32 ma_dr_wav_fourcc_equal(const ma_uint8* a, const char* b);
#ifdef __cplusplus
}
#endif
#endif
