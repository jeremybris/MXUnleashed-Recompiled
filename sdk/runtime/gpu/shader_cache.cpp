// local change (MX Unleashed port): see shader_cache.h
#include "gpu/shader_cache.h"

#include <d3dcompiler.h>
#include <io.h>
#include <share.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <unordered_map>
#include <unordered_set>

#include "app/app.h"
#include "core/log.h"
#include "gpu/backend_common.h"
#include "gpu/shaders.h"

using Microsoft::WRL::ComPtr;

namespace gpu::shader_cache {

namespace {

constexpr uint32_t kMagic = 0x43485358;  // "XSHC"
constexpr uint32_t kVersion = 1;
constexpr uint32_t kMostBytes = 64u << 20;  // the file grows no further
constexpr uint32_t kMostRecord = 4u << 20;

struct FileHead {
    uint32_t magic = kMagic;
    uint32_t version = kVersion;
    uint32_t built = 0;  // the exe's link time and size: another build may make other code from the same key
    uint32_t image = 0;
    uint32_t key = sizeof(PsoKey);
    uint32_t zero = 0;
};

struct RecordHead {
    uint32_t kind;
    uint32_t size;
    uint64_t hash;
    uint64_t check;  // of kind, size, hash and the bytes
};

uint64_t Check(const RecordHead& r, const void* data) { return Hash(data, r.size, Hash(&r, offsetof(RecordHead, check))); }

FileHead ThisBuild() {
    const auto* base = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    FileHead h;
    h.built = nt->FileHeader.TimeDateStamp;
    h.image = nt->OptionalHeader.SizeOfImage;
    return h;
}

class Store {
public:
    Store() { Open(); }

    ComPtr<ID3DBlob> Find(uint64_t hash) {
        std::lock_guard lock(m_);
        auto it = codes_.find(hash);
        ComPtr<ID3DBlob> out;
        if (it == codes_.end() || FAILED(D3DCreateBlob(it->second.size(), &out))) return nullptr;
        std::memcpy(out->GetBufferPointer(), it->second.data(), it->second.size());
        return out;
    }

    std::vector<PsoKey> Keys(Kind kind) {
        std::lock_guard lock(m_);
        std::vector<PsoKey> out;
        for (const auto& [k, key] : keys_)
            if (k == kind && codes_.count(key.vs) && codes_.count(key.ps)) out.push_back(key);
        return out;
    }

    void Add(Kind kind, uint64_t hash, const void* data, size_t size) {
        if (!size || size > kMostRecord) return;
        std::lock_guard lock(m_);
        const auto* p = static_cast<const uint8_t*>(data);
        if (!Keep(kind, hash, p, uint32_t(size)) || !file_ || bytes_ + size > kMostBytes) return;
        RecordHead r{uint32_t(kind), uint32_t(size), hash, 0};
        r.check = Check(r, data);
        std::vector<uint8_t> whole(sizeof(r) + size);
        std::memcpy(whole.data(), &r, sizeof(r));
        std::memcpy(whole.data() + sizeof(r), data, size);
        Write(whole.data(), whole.size());
    }

private:
    // false when it is there already
    bool Keep(Kind kind, uint64_t hash, const uint8_t* p, uint32_t size) {
        if (kind == Kind::Code) return codes_.try_emplace(hash, p, p + size).second;
        if (size != sizeof(PsoKey) || !known_.insert(hash ^ uint64_t(kind)).second) return false;
        PsoKey key;
        std::memcpy(&key, p, sizeof(key));
        keys_.emplace_back(kind, key);
        return true;
    }

    void Write(const void* p, size_t n) {
        if (std::fwrite(p, 1, n, file_) == n && !std::fflush(file_)) {
            bytes_ += n;
            return;
        }
        LOGE("shader cache: the disk takes no more, new shaders are not kept");
        std::fclose(file_);
        file_ = nullptr;
    }

    void Open() {
        std::error_code ec;
        std::filesystem::path dir = app::DataDir() / (app::DataDir() == app::ExeDir() ? "shadercache" : "cache");
        std::filesystem::create_directories(dir, ec);
        wchar_t exe[MAX_PATH];
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::filesystem::path path = dir / (std::filesystem::path(exe).stem().wstring() + L"_shaders.bin");
        std::vector<uint8_t> data;
        if (FILE* f = _wfsopen(path.c_str(), L"rb", _SH_DENYNO)) {
            uint64_t size = std::filesystem::file_size(path, ec);
            if (!ec && size <= kMostBytes + kMostRecord) data.resize(size_t(size));
            data.resize(std::fread(data.data(), 1, data.size(), f));
            std::fclose(f);
        }
        size_t good = Load(data);
        // a second copy of the game running at once reads the file and leaves the writing to the first
        file_ = _wfsopen(path.c_str(), good ? L"r+b" : L"wb", _SH_DENYWR);
        if (file_ && good) {
            // what follows a damaged record goes
            if (good < data.size()) _chsize(_fileno(file_), long(good));
            std::fseek(file_, 0, SEEK_END);
            bytes_ = good;
        } else if (file_) {
            FileHead head = ThisBuild();
            Write(&head, sizeof(head));
        }
        LOGR("Shader cache: %zu shaders, %zu pipelines, %.1f MB", codes_.size(), keys_.size(), double(good) / 1048576);
    }

    // the bytes that are sound, 0 for a file to start over
    size_t Load(const std::vector<uint8_t>& data) {
        FileHead want = ThisBuild();
        if (data.size() < sizeof(want) || std::memcmp(data.data(), &want, sizeof(want))) return 0;
        size_t at = sizeof(want);
        while (data.size() - at >= sizeof(RecordHead)) {
            RecordHead r;
            std::memcpy(&r, data.data() + at, sizeof(r));
            const uint8_t* p = data.data() + at + sizeof(r);
            if (r.kind > uint32_t(Kind::Vulkan) || r.size > kMostRecord || data.size() - at - sizeof(r) < r.size ||
                Check(r, p) != r.check)
                break;
            Keep(Kind(r.kind), r.hash, p, r.size);
            at += sizeof(r) + r.size;
        }
        return at;
    }

    std::mutex m_;
    FILE* file_ = nullptr;
    size_t bytes_ = 0;
    std::unordered_map<uint64_t, std::vector<uint8_t>> codes_;
    std::vector<std::pair<Kind, PsoKey>> keys_;
    std::unordered_set<uint64_t> known_;  // keys_ by hash
};

// never freed: build threads may still run when the process exits
Store& Get() {
    static Store* s = new Store;
    return *s;
}

}  // namespace

ComPtr<ID3DBlob> FindCode(uint64_t hash) { return Get().Find(hash); }
void AddCode(uint64_t hash, ID3DBlob* code) { Get().Add(Kind::Code, hash, code->GetBufferPointer(), code->GetBufferSize()); }

std::vector<PsoKey> Pipelines(Kind kind) { return Get().Keys(kind); }
void AddPipeline(Kind kind, const PsoKey& key) { Get().Add(kind, Hash(&key, sizeof(key)), &key, sizeof(key)); }

}  // namespace gpu::shader_cache
