#pragma once
#include "Realtime.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <limits>
#include <thread>

namespace jam {
// Standalone recording only. One audio producer and one disk writer. Files are
// stereo IEEE-float WAV at the device rate, so a mix above 0 dBFS isn't clipped.
// Native Windows x64 (and our test platform) use little-endian IEEE floats.
class MixRecorder {
public:
    enum class State { idle, recording, finishing, saved, overflow, sizeLimit, ioError };
    static constexpr std::size_t framesPerBlock=1024;
    static constexpr std::uint64_t maxFrames=(0xffffffffULL-48)/8; // RIFF size = 48 + data bytes
private:
    static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);
    struct Packet { std::array<float,framesPerBlock*2> pcm{}; std::size_t count=0; };
    Ring<Packet,64> queue;
    Packet pending;
    std::thread writer;
    std::atomic<bool> accepting{false}, dropped{false};
    std::atomic<unsigned> producers{0};
    std::atomic<State> phase{State::idle};
    std::atomic<std::uint64_t> framesWritten{0};
    static void u32(std::ostream& s,std::uint32_t v) {
        const char b[]={static_cast<char>(v),static_cast<char>(v>>8),static_cast<char>(v>>16),static_cast<char>(v>>24)};
        s.write(b,4);
    }
    static void u16(std::ostream& s,std::uint16_t v) {
        const char b[]={static_cast<char>(v),static_cast<char>(v>>8)};s.write(b,2);
    }
    static void header(std::ostream& s,int hz,std::uint64_t frames) {
        const auto bytes=static_cast<std::uint32_t>(frames*8);
        s.write("RIFF",4);u32(s,48+bytes);s.write("WAVEfmt ",8);u32(s,16);
        u16(s,3);u16(s,2);u32(s,static_cast<std::uint32_t>(hz));u32(s,static_cast<std::uint32_t>(hz*8));u16(s,8);u16(s,32);
        s.write("fact",4);u32(s,4);u32(s,static_cast<std::uint32_t>(frames));s.write("data",4);u32(s,bytes);
    }
    static bool checkpoint(std::ofstream& file,int hz,std::uint64_t count) {
        file.flush();
        if(!file)return false;
        file.seekp(0);
        header(file,hz,count);
        file.flush();
        file.seekp(0,std::ios::end);
        return static_cast<bool>(file);
    }
    // A short write can leave failbit set or a partial last packet. Reopen
    // without truncating and expose exactly the complete frames on disk.
    void repair(const std::filesystem::path& path,int hz) noexcept {
        try {
            std::error_code ec;
            const auto bytes=std::filesystem::file_size(path,ec);
            if(ec || bytes<56)return;
            const auto frames=std::min<std::uint64_t>((bytes-56)/8,maxFrames);
            std::fstream file(path,std::ios::binary|std::ios::in|std::ios::out);
            if(!file)return;
            header(file,hz,frames);
            file.close();
            if(file)framesWritten.store(frames,std::memory_order_relaxed);
        } catch(...) {} // The original I/O error is always reported.
    }
    void writeLoop(std::ofstream file,int hz,const std::filesystem::path& path) noexcept {
        State result=State::saved;
        std::uint64_t count=0, lastCheckpoint=0;
        auto writePacket=[&](const Packet& p) {
            if(p.count>maxFrames-count) {result=State::sizeLimit;return false;}
            file.write(reinterpret_cast<const char*>(p.pcm.data()),static_cast<std::streamsize>(p.count*8));
            if(!file) {result=State::ioError;return false;}
            count+=p.count;
            if(count-lastCheckpoint>=static_cast<unsigned>(hz)){
                if(!checkpoint(file,hz,count)){result=State::ioError;return false;}
                lastCheckpoint=count;
            }
            framesWritten.store(count,std::memory_order_relaxed);
            return true;
        };
        for(;;) {
            if(const auto* p=queue.front()) {
                if(!writePacket(*p))break;
                queue.pop();continue;
            }
            if(!accepting.load() && producers.load()==0) {
                // A producer may have published its last full packet before
                // decrementing producers. Recheck the queue after acquiring it.
                if(queue.front())continue;
                if(!dropped.load() && pending.count)writePacket(pending);
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        accepting=false;
        // The writer may have stopped on a disk or size error while a callback
        // was still active. Don't publish completion until it has left.
        while(producers.load()!=0)std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if(result==State::saved && dropped.load())result=State::overflow;
        if(result!=State::ioError && !checkpoint(file,hz,count))result=State::ioError;
        file.close();
        if(file.fail())result=State::ioError;
        if(result==State::ioError)repair(path,hz);
        phase.store(result,std::memory_order_release);
    }
public:
    ~MixRecorder(){stop();if(writer.joinable())writer.join();}
    State state() const noexcept {return phase.load(std::memory_order_acquire);}
    std::uint64_t frames() const noexcept {return framesWritten.load(std::memory_order_relaxed);}
    // Control thread only. Never overwrite an existing recording.
    bool start(const std::filesystem::path& path,int hz) {
        const auto s=state();if(s==State::recording||s==State::finishing)return false;
        if(writer.joinable())writer.join();
        if(hz!=44100&&hz!=48000)return false;
        std::error_code ec;
        if(std::filesystem::exists(path,ec)||ec)return false;
        std::ofstream file(path,std::ios::binary|std::ios::out);
        if(!file)return false;
        header(file,hz,0);file.flush();
        if(!file)return false;
        queue.reset();pending.count=0;dropped=false;framesWritten=0;phase=State::recording;
        accepting=true;
        try {writer=std::thread([this,hz,path,f=std::move(file)]() mutable {writeLoop(std::move(f),hz,path);});}
        catch(...) {accepting=false;while(producers.load()!=0)std::this_thread::yield();phase=State::ioError;return false;}
        return true;
    }
    // Stop is asynchronous; the final partial block and WAV header are written
    // before the UI reports Saved. Does not wait on the audio thread or disk.
    void stop() noexcept {
        State expected=State::recording;
        phase.compare_exchange_strong(expected,State::finishing);
        accepting=false;
    }
    // Called only once per audio callback. Successful entry must pair with end.
    bool beginBlock() noexcept {
        if(!accepting.load())return false;
        ++producers;
        if(accepting.load())return true;
        --producers;return false;
    }
    void endBlock() noexcept {--producers;}
    // Use the same wet gain and sample-clock aligned accompaniment as playback,
    // but record the raw human input regardless of the direct-monitor level.
    void add(float left,float right,float wetLeft,float wetRight) noexcept {
        if(dropped.load(std::memory_order_relaxed))return;
        const auto i=pending.count*2;
        pending.pcm[i]=left+wetLeft;pending.pcm[i+1]=right+wetRight;
        if(++pending.count==framesPerBlock) {
            if(!queue.push(pending)){dropped=true;accepting=false;}
            pending.count=0;
        }
    }
};
}
