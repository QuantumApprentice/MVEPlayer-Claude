#include <iostream>
#include <fstream>
#include <vector>
#include <memory>
#include <cstring>
#include <cstdint>

// MVE File format constants
const char MVE_SIGNATURE[] = "Interplay MVE File\x1A\x00";
const uint16_t MVE_MAGIC_WORD1 = 0x001A;
const uint16_t MVE_MAGIC_WORD2 = 0x0100;
const uint16_t MVE_MAGIC_WORD3 = 0x1133;

// Chunk types
enum class ChunkType : uint16_t {
    INIT_AUDIO = 0x0000,
    AUDIO_ONLY = 0x0001,
    INIT_VIDEO = 0x0002,
    VIDEO_FRAME = 0x0003,
    SHUTDOWN = 0x0004,
    END = 0x0005
};

// Opcode types
enum class OpcodeType : uint8_t {
    END_OF_STREAM = 0x00,
    END_OF_CHUNK = 0x01,
    CREATE_TIMER = 0x02,
    INIT_AUDIO_BUFFERS = 0x03,
    START_STOP_AUDIO = 0x04,
    INIT_VIDEO_BUFFERS = 0x05,
    UNKNOWN_06 = 0x06,
    SEND_BUFFER_TO_DISPLAY = 0x07,
    AUDIO_FRAME_DATA = 0x08,
    AUDIO_FRAME_SILENCE = 0x09,
    INIT_VIDEO_MODE = 0x0A,
    CREATE_GRADIENT = 0x0B,
    SET_PALETTE = 0x0C,
    SET_PALETTE_COMPRESSED = 0x0D,
    UNKNOWN_0E = 0x0E,
    SET_DECODING_MAP = 0x0F,
    UNKNOWN_10 = 0x10,
    VIDEO_DATA = 0x11,
    UNKNOWN_12 = 0x12,
    UNKNOWN_13 = 0x13,
    UNKNOWN_14 = 0x14,
    UNKNOWN_15 = 0x15
};

// Audio decompression table
static const int16_t AUDIO_DELTA_TABLE[256] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
    16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31,
    32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 47, 51, 56, 61,
    66, 72, 79, 86, 94, 102, 112, 122, 133, 145, 158, 173, 189, 206, 225, 245,
    267, 292, 318, 348, 379, 414, 452, 493, 538, 587, 640, 699, 763, 832, 908, 991,
    1081, 1180, 1288, 1405, 1534, 1673, 1826, 1993, 2175, 2373, 2590, 2826, 3084, 3365, 3672, 4008,
    4373, 4772, 5208, 5683, 6202, 6767, 7385, 8059, 8794, 9597, 10472, 11428, 12471, 13609, 14851, 16206,
    17685, 19298, 21060, 22981, 25078, 27367, 29864, 32589, -29973, -26728, -23186, -19322, -15105, -10503, -5481, -1,
    1, 1, 5481, 10503, 15105, 19322, 23186, 26728, 29973, -32589, -29864, -27367, -25078, -22981, -21060, -19298,
    -17685, -16206, -14851, -13609, -12471, -11428, -10472, -9597, -8794, -8059, -7385, -6767, -6202, -5683, -5208, -4772,
    -4373, -4008, -3672, -3365, -3084, -2826, -2590, -2373, -2175, -1993, -1826, -1673, -1534, -1405, -1288, -1180,
    -1081, -991, -908, -832, -763, -699, -640, -587, -538, -493, -452, -414, -379, -348, -318, -292,
    -267, -245, -225, -206, -189, -173, -158, -145, -133, -122, -112, -102, -94, -86, -79, -72,
    -66, -61, -56, -51, -47, -43, -42, -41, -40, -39, -38, -37, -36, -35, -34, -33,
    -32, -31, -30, -29, -28, -27, -26, -25, -24, -23, -22, -21, -20, -19, -18, -17,
    -16, -15, -14, -13, -12, -11, -10, -9, -8, -7, -6, -5, -4, -3, -2, -1
};

struct MVEHeader {
    char signature[20];
    uint16_t magic1;
    uint16_t magic2;
    uint16_t magic3;
};

struct ChunkHeader {
    uint16_t length;
    ChunkType type;
};

struct OpcodeHeader {
    uint16_t length;
    uint8_t type;
    uint8_t version;
};

struct AudioFormat {
    bool stereo = false;
    bool is16bit = false;
    bool compressed = false;
    uint16_t sample_rate = 0;
    uint32_t buffer_length = 0;
    int16_t left_channel_last = 0;
    int16_t right_channel_last = 0;
};

struct VideoFormat {
    uint16_t width = 0;
    uint16_t height = 0;
    uint16_t count = 1;
    std::vector<uint8_t> palette;
    std::vector<uint8_t> current_frame;
    std::vector<uint8_t> next_frame;
    std::vector<uint8_t> decoding_map;
};

class MVEPlayer {
private:
    std::ifstream file;
    MVEHeader header;
    AudioFormat audio_format;
    VideoFormat video_format;
    uint32_t timer_rate = 0;
    uint16_t timer_subdivision = 0;

    // Video decoding state
    const uint8_t* map_stream = nullptr;
    size_t map_stream_pos = 0;

public:
    MVEPlayer(const std::string& filename) {
        file.open(filename, std::ios::binary);
        if (!file.is_open()) {
            throw std::runtime_error("Failed to open file: " + filename);
        }
    }

    ~MVEPlayer() {
        if (file.is_open()) {
            file.close();
        }
    }

    bool ReadHeader() {
        file.read(reinterpret_cast<char*>(&header), sizeof(MVEHeader));
        
        if (file.gcount() != sizeof(MVEHeader)) {
            std::cerr << "Failed to read header" << std::endl;
            return false;
        }

        // Verify signature
        if (memcmp(header.signature, MVE_SIGNATURE, 20) != 0) {
            std::cerr << "Invalid MVE signature" << std::endl;
            return false;
        }

        // Verify magic numbers
        if (header.magic1 != MVE_MAGIC_WORD1 || 
            header.magic2 != MVE_MAGIC_WORD2 || 
            header.magic3 != MVE_MAGIC_WORD3) {
            std::cerr << "Invalid MVE magic numbers" << std::endl;
            return false;
        }

        std::cout << "MVE Header validated successfully" << std::endl;
        return true;
    }

    bool ReadChunk(ChunkHeader& chunk_header, std::vector<uint8_t>& chunk_data) {
        file.read(reinterpret_cast<char*>(&chunk_header), sizeof(ChunkHeader));

        if (file.gcount() != sizeof(ChunkHeader)) {
            return false; // End of file
        }

        chunk_data.resize(chunk_header.length);
        file.read(reinterpret_cast<char*>(chunk_data.data()), chunk_header.length);

        if (file.gcount() != chunk_header.length) {
            std::cerr << "Failed to read chunk data" << std::endl;
            return false;
        }

        return true;
    }

    void ProcessChunk(const ChunkHeader& chunk_header, const std::vector<uint8_t>& chunk_data) {
        std::cout << "Processing chunk type: " << static_cast<int>(chunk_header.type) 
                  << " length: " << chunk_header.length << std::endl;
        
        size_t pos = 0;
        while (pos < chunk_data.size()) {
            if (pos + sizeof(OpcodeHeader) > chunk_data.size()) break;
            
            const OpcodeHeader* opcode = reinterpret_cast<const OpcodeHeader*>(chunk_data.data() + pos);
            pos += sizeof(OpcodeHeader);
            
            if (pos + opcode->length > chunk_data.size()) break;
            
            const uint8_t* opcode_data = chunk_data.data() + pos;
            ProcessOpcode(*opcode, opcode_data);
            
            pos += opcode->length;
        }
    }
    
    void ProcessOpcode(const OpcodeHeader& opcode, const uint8_t* data) {
        switch (static_cast<OpcodeType>(opcode.type)) {
            case OpcodeType::END_OF_STREAM:
                std::cout << "End of stream" << std::endl;
                break;
                
            case OpcodeType::END_OF_CHUNK:
                std::cout << "End of chunk" << std::endl;
                break;
                
            case OpcodeType::CREATE_TIMER:
                if (opcode.length >= 6) {
                    timer_rate = *reinterpret_cast<const uint32_t*>(data);
                    timer_subdivision = *reinterpret_cast<const uint16_t*>(data + 4);
                    std::cout << "Timer: rate=" << timer_rate 
                              << " subdivision=" << timer_subdivision << std::endl;
                }
                break;
                
            case OpcodeType::INIT_AUDIO_BUFFERS:
                InitAudioBuffers(opcode, data);
                break;
                
            case OpcodeType::INIT_VIDEO_BUFFERS:
                InitVideoBuffers(opcode, data);
                break;
                
            case OpcodeType::SET_PALETTE:
                SetPalette(opcode, data);
                break;
                
            case OpcodeType::SET_DECODING_MAP:
                SetDecodingMap(opcode, data);
                break;
                
            case OpcodeType::VIDEO_DATA:
                ProcessVideoData(opcode, data);
                break;
                
            case OpcodeType::AUDIO_FRAME_DATA:
                ProcessAudioData(opcode, data);
                break;
                
            default:
                std::cout << "Unhandled opcode: 0x" << std::hex << static_cast<int>(opcode.type) << std::dec << std::endl;
                break;
        }
    }

    void InitAudioBuffers(const OpcodeHeader& opcode, const uint8_t* data) {
        if (opcode.version == 0 && opcode.length >= 8) {
            uint16_t unknown = *reinterpret_cast<const uint16_t*>(data);
            uint16_t flags = *reinterpret_cast<const uint16_t*>(data + 2);
            audio_format.sample_rate = *reinterpret_cast<const uint16_t*>(data + 4);
            audio_format.buffer_length = *reinterpret_cast<const uint16_t*>(data + 6);

            audio_format.stereo = (flags & 0x01) != 0;
            audio_format.is16bit = (flags & 0x02) != 0;
            audio_format.compressed = false;
        } else if (opcode.version == 1 && opcode.length >= 10) {
            uint16_t unknown = *reinterpret_cast<const uint16_t*>(data);
            uint16_t flags = *reinterpret_cast<const uint16_t*>(data + 2);
            audio_format.sample_rate = *reinterpret_cast<const uint16_t*>(data + 4);
            audio_format.buffer_length = *reinterpret_cast<const uint32_t*>(data + 6);

            audio_format.stereo = (flags & 0x01) != 0;
            audio_format.is16bit = (flags & 0x02) != 0;
            audio_format.compressed = (flags & 0x04) != 0;
        }

        std::cout << "Audio: " << (audio_format.stereo ? "stereo" : "mono")
                  << " " << (audio_format.is16bit ? "16-bit" : "8-bit")
                  << " " << (audio_format.compressed ? "compressed" : "uncompressed")
                  << " rate=" << audio_format.sample_rate
                  << " buffer=" << audio_format.buffer_length << std::endl;
    }

    void InitVideoBuffers(const OpcodeHeader& opcode, const uint8_t* data) {
        if (opcode.length >= 4) {
            video_format.width = *reinterpret_cast<const uint16_t*>(data);
            video_format.height = *reinterpret_cast<const uint16_t*>(data + 2);

            if (opcode.version >= 1 && opcode.length >= 6) {
                video_format.count = *reinterpret_cast<const uint16_t*>(data + 4);
            }

            // Initialize frame buffers
            size_t frame_size = video_format.width * video_format.height;
            video_format.current_frame.resize(frame_size);
            video_format.next_frame.resize(frame_size);

            // Initialize palette (256 colors, 3 bytes each)
            video_format.palette.resize(256 * 3);

            std::cout << "Video: " << video_format.width << "x" << video_format.height
                      << " count=" << video_format.count << std::endl;
        }
    }

    void SetPalette(const OpcodeHeader& opcode, const uint8_t* data) {
        if (opcode.length >= 4) {
            uint16_t start = *reinterpret_cast<const uint16_t*>(data);
            uint16_t count = *reinterpret_cast<const uint16_t*>(data + 2);

            if (opcode.length >= 4 + count * 3) {
                memcpy(video_format.palette.data() + start * 3, data + 4, count * 3);
                std::cout << "Palette set: start=" << start << " count=" << count << std::endl;
            }
        }
    }

    void SetDecodingMap(const OpcodeHeader& opcode, const uint8_t* data) {
        video_format.decoding_map.resize(opcode.length);
        memcpy(video_format.decoding_map.data(), data, opcode.length);
        map_stream = video_format.decoding_map.data();
        map_stream_pos = 0;
        std::cout << "Decoding map set, length=" << opcode.length << std::endl;
    }

    void ProcessVideoData(const OpcodeHeader& opcode, const uint8_t* data) {
        if (video_format.width == 0 || video_format.height == 0) {
            std::cout << "Video not initialized" << std::endl;
            return;
        }

        std::cout << "Processing video data, length=" << opcode.length << std::endl;

        // This is a simplified version - full implementation would decode all 16 encoding types
        // For now, we'll just demonstrate the structure

        int blocks_wide = (video_format.width + 7) / 8;
        int blocks_high = (video_format.height + 7) / 8;

        size_t data_pos = 0;

        for (int block_y = 0; block_y < blocks_high; block_y++) {
            for (int block_x = 0; block_x < blocks_wide; block_x++) {
                uint8_t encoding = GetNextMapByte();

                // Decode block based on encoding type
                DecodeVideoBlock(block_x, block_y, encoding, data, data_pos);
            }
        }

        // Swap buffers
        video_format.current_frame.swap(video_format.next_frame);
    }

    uint8_t GetNextMapByte() {
        if (map_stream && map_stream_pos < video_format.decoding_map.size()) {
            return map_stream[map_stream_pos++];
        }
        return 0;
    }

    void DecodeVideoBlock(int block_x, int block_y, uint8_t encoding, 
                         const uint8_t* data, size_t& data_pos) {
        // Simplified block decoding - implement all 16 types as needed
        switch (encoding) {
            case 0x0: // Copy from current frame
                CopyBlock(block_x, block_y, video_format.current_frame, video_format.next_frame);
                break;

            case 0x1: // Unchanged
                // Do nothing
                break;

            case 0xE: // Solid color
                if (data_pos < video_format.decoding_map.size()) {
                    uint8_t color = data[data_pos++];
                    FillBlock(block_x, block_y, color);
                }
                break;

            default:
                std::cout << "Unhandled video encoding: 0x" << std::hex << static_cast<int>(encoding) << std::dec << std::endl;
                break;
        }
    }

    void CopyBlock(int block_x, int block_y, const std::vector<uint8_t>& src, std::vector<uint8_t>& dst) {
        for (int y = 0; y < 8; y++) {
            for (int x = 0; x < 8; x++) {
                int px = block_x * 8 + x;
                int py = block_y * 8 + y;

                if (px < video_format.width && py < video_format.height) {
                    int offset = py * video_format.width + px;
                    dst[offset] = src[offset];
                }
            }
        }
    }

    void FillBlock(int block_x, int block_y, uint8_t color) {
        for (int y = 0; y < 8; y++) {
            for (int x = 0; x < 8; x++) {
                int px = block_x * 8 + x;
                int py = block_y * 8 + y;

                if (px < video_format.width && py < video_format.height) {
                    int offset = py * video_format.width + px;
                    video_format.next_frame[offset] = color;
                }
            }
        }
    }

    void ProcessAudioData(const OpcodeHeader& opcode, const uint8_t* data) {
        // Basic audio processing structure
        std::cout << "Processing audio data, length=" << opcode.length << std::endl;

        // This would implement the audio decompression algorithm
        // using the AUDIO_DELTA_TABLE for compressed audio
    }

    void Play() {
        if (!ReadHeader()) {
            std::cerr << "Failed to read MVE header" << std::endl;
            return;
        }

        ChunkHeader chunk_header;
        std::vector<uint8_t> chunk_data;
        
        while (ReadChunk(chunk_header, chunk_data)) {
            ProcessChunk(chunk_header, chunk_data);
            
            if (chunk_header.type == ChunkType::END || 
                chunk_header.type == ChunkType::SHUTDOWN) {
                break;
            }
        }

        std::cout << "Playback complete" << std::endl;
    }

    // Getters for external rendering
    const std::vector<uint8_t>& GetCurrentFrame() const { return video_format.current_frame; }
    const std::vector<uint8_t>& GetPalette() const { return video_format.palette; }
    uint16_t GetWidth() const { return video_format.width; }
    uint16_t GetHeight() const { return video_format.height; }
    uint16_t GetSampleRate() const { return audio_format.sample_rate; }
    bool IsStereo() const { return audio_format.stereo; }
};

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "Usage: " << argv[0] << " <mve_file>" << std::endl;
        return 1;
    }

    try {
        MVEPlayer player(argv[1]);
        player.Play();
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}