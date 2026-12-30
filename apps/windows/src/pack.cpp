#include "graphics.hpp"
#include "chain_manifest.hpp"
#include "welcome.hpp"
#include "proactive.hpp"
#include <bcrypt.h>
#include <shlwapi.h>

namespace pv {
namespace {

using File = std::unique_ptr<void, decltype(&CloseHandle)>;
using Bytes = std::vector<BYTE>;

File openLocal(const fs::path& path, bool directory) {
    const DWORD flags = FILE_FLAG_OPEN_REPARSE_POINT |
                        (directory ? FILE_FLAG_BACKUP_SEMANTICS : FILE_FLAG_SEQUENTIAL_SCAN);
    HANDLE handle = CreateFileW(path.c_str(), directory ? FILE_READ_ATTRIBUTES : GENERIC_READ,
                                FILE_SHARE_READ, nullptr, OPEN_EXISTING, flags, nullptr);
    require(handle != INVALID_HANDLE_VALUE, "cannot open local pack entry");
    File file(handle, CloseHandle);
    BY_HANDLE_FILE_INFORMATION info{};
    require(GetFileType(handle) == FILE_TYPE_DISK && GetFileInformationByHandle(handle, &info) &&
            !(info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE)) &&
            ((info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) == directory,
            "unexpected file type or reparse point");
    return file;
}

Bytes readBytes(const fs::path& path, DWORD limit) {
    const auto file = openLocal(path, false);
    LARGE_INTEGER size{};
    require(GetFileSizeEx(file.get(), &size) && size.QuadPart > 0 && size.QuadPart <= limit,
            "empty or oversized file");
    const auto length = static_cast<DWORD>(size.QuadPart);
    Bytes data(length);
    DWORD n = 0;
    BYTE extra{};
    require(ReadFile(file.get(), data.data(), length, &n, nullptr) && n == length &&
            ReadFile(file.get(), &extra, 1, &n, nullptr) && !n, "incomplete or changing file");
    return data;
}

void verifyDigest(Bytes& data, const BYTE* expected) {
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    require(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0,
            "SHA-256 provider");
    BCRYPT_HASH_HANDLE hash = nullptr;
    BYTE digest[32]{};
    const bool ok = BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) == 0 &&
                    BCryptHashData(hash, data.data(), static_cast<ULONG>(data.size()), 0) == 0 &&
                    BCryptFinishHash(hash, digest, sizeof(digest), 0) == 0;
    if (hash) BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    require(ok && !std::memcmp(digest, expected, sizeof(digest)), "SHA-256 mismatch");
}

uint32_t bigEndian(const BYTE* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}

// Validate the format before invoking any decoder. GDI+ may accept the first
// image of an animation or ignore damaged ancillary chunks.
void checkPng(const Bytes& data, const PvPackInfo* atlas) {
    constexpr BYTE signature[]{137, 80, 78, 71, 13, 10, 26, 10};
    constexpr BYTE rgba8[]{8, 6, 0, 0, 0};
    const auto* p = data.data();
    require(data.size() >= 45 && !std::memcmp(p, signature, sizeof(signature)) &&
            bigEndian(p + 8) == 13 && !std::memcmp(p + 12, "IHDR", 4) &&
            !std::memcmp(p + 24, rgba8, sizeof(rgba8)), "expected non-interlaced RGBA8 PNG");
    const auto width = bigEndian(p + 16), height = bigEndian(p + 20);
    const auto side = atlas ? PV_PACK_MAX_DIMENSION : PV_PACK_MAX_PORTRAIT;
    require(width && height && width <= side && height <= side &&
            uint64_t(width) * height <= PV_PACK_MAX_PIXELS &&
            (!atlas || (width == uint64_t(atlas->columns) * atlas->cell &&
                        height == uint64_t(atlas->rows) * atlas->cell)), "PNG dimensions");
    static const auto crcTable = [] {
        std::array<uint32_t, 256> table{};
        for (unsigned i = 0; i < table.size(); ++i) {
            uint32_t v = i;
            for (int k = 0; k < 8; ++k) v = (v >> 1) ^ ((v & 1) ? 0xedb88320U : 0U);
            table[i] = v;
        }
        return table;
    }();
    bool payload = false;
    for (size_t at = 8; data.size() - at >= 12;) {
        const auto count = bigEndian(p + at);
        const auto* type = p + at + 4;
        require(count <= data.size() - at - 12 && (at == 8 || std::memcmp(type, "IHDR", 4)) &&
                std::memcmp(type, "acTL", 4) && std::memcmp(type, "fcTL", 4) &&
                std::memcmp(type, "fdAT", 4), "invalid or animated PNG");
        uint32_t crc = UINT32_MAX;
        for (unsigned i = 0; i < count + 4; ++i)
            crc = crcTable[(crc ^ type[i]) & 255] ^ (crc >> 8);
        require(~crc == bigEndian(type + 4 + count), "damaged PNG chunk");
        at += count + 12;
        if (!std::memcmp(type, "IDAT", 4) && count) payload = true;
        if (!std::memcmp(type, "IEND", 4)) {
            require(payload && !count && at == data.size(), "incomplete or trailing PNG data");
            return;
        }
    }
    throw std::runtime_error("truncated PNG");
}

struct ReleaseStream {
    void operator()(IStream* stream) const { stream->Release(); }
};

template<class Consume>
void decode(const fs::path& path, const BYTE* digest, const PvPackInfo* atlas, Consume consume) {
    auto data = readBytes(path, PV_PACK_MAX_PNG);
    checkPng(data, atlas);
    verifyDigest(data, digest);
    std::unique_ptr<IStream, ReleaseStream> stream(
        SHCreateMemStream(data.data(), static_cast<UINT>(data.size())));
    require(stream != nullptr, "PNG stream");
    // Declaration order keeps the verified bytes and stream alive throughout
    // lazy decoding. LockBits forces all pixels, including the portrait.
    g::Bitmap image(stream.get(), FALSE);
    const auto w = bigEndian(data.data() + 16), h = bigEndian(data.data() + 20);
    require(image.GetLastStatus() == g::Ok && image.GetWidth() == w && image.GetHeight() == h &&
            (image.GetPixelFormat() & PixelFormatAlpha), "PNG decode");
    g::Rect rect(0, 0, static_cast<int>(w), static_cast<int>(h));
    g::BitmapData bits{};
    require(image.LockBits(&rect, g::ImageLockModeRead, PixelFormat32bppPARGB, &bits) == g::Ok,
            "cannot decode PNG pixels");
    try {
        require(bits.Scan0 && bits.Width == w && bits.Height == h && !(bits.Stride % 4) &&
                std::abs(std::int64_t(bits.Stride)) >= std::int64_t(w) * 4, "invalid PNG stride");
        consume(rect, static_cast<const Pixel*>(bits.Scan0), std::ptrdiff_t(bits.Stride) / 4);
    } catch (...) {
        image.UnlockBits(&bits);
        throw;
    }
    require(image.UnlockBits(&bits) == g::Ok, "PNG unlock");
}

template<class Load>
void loadFile(const char* name, Load load) {
    try {
        load();
    } catch (const std::runtime_error& error) {
        throw std::runtime_error(std::string(name) + ": " + error.what());
    }
}

} // namespace

void Core::configure(const fs::path& file) {
    const auto manifest = readBytes(file, PV_PACK_MAX_JSON);
    char error[PV_PACK_ERROR_CAPACITY]{};
    require(!pack_, "pack already loaded");
    if (create_(manifest.data(), static_cast<uint32_t>(manifest.size()), &pack_, &info_,
                error, sizeof(error)) != PV_PACK_OK)
        throw std::runtime_error(error);
    require(pack_ && (info_.schema == PV_PACK_SCHEMA || info_.schema == 6) && info_.menu_count <= PV_PACK_MAX_MENU,
            "invalid pack result");
    baseCells_ = chain_art::baseCells({reinterpret_cast<const char*>(manifest.data()), manifest.size()});
    const bool lift = capability(PV_EVT_BUBBLE_LIFT) == PV_CAP_DIRECT;
    const bool pop = capability(PV_EVT_BUBBLE_POP) == PV_CAP_DIRECT;
    require(lift == pop, "incomplete bubble bindings");
    if (lift) blowGeometry_ = chain_art::projectBubbles(
        {reinterpret_cast<const char*>(manifest.data()), manifest.size()});
    if (supports(PV_EVT_CHAIN_PAIR) || supports(PV_EVT_CHAIN_REPEAT))
        chainGeometry_ = chain_art::project({reinterpret_cast<const char*>(manifest.data()), manifest.size()});
}

void Portrait::load(Core& core, const fs::path& folder, const char* expectedId, Atlas* tiles) {
    std::error_code ec;
    auto root = fs::absolute(folder, ec).lexically_normal();
    require(!ec && !root.empty(), "invalid local pack path");
    if (!root.has_filename() && root != root.root_path()) root = root.parent_path();
    const auto drive = root.root_name().native();
    require(drive.size() == 2 && drive.back() == L':' &&
            GetDriveTypeW(root.root_path().c_str()) != DRIVE_REMOTE, "local pack directory required");
    const auto directory = openLocal(root, true);
    loadFile("manifest.json", [&] {
        core.configure(root / L"manifest.json");
        if (expectedId) {
            const auto& packs = bundledPacks;
            const auto match = std::find_if(packs.begin(), packs.end(), [expectedId](const BundledPack& item) {
                return !std::strcmp(item.id, expectedId);
            });
            require(match != packs.end() && core.bundled() && utf8(core.text(PV_TEXT_ID)) == expectedId &&
                    core.text(PV_TEXT_VERSION) == match->version, "unexpected bundled pack");
        }
    });
    const auto& info = core.info();
    if (tiles) loadFile("atlas.png", [&] {
        decode(root / L"atlas.png", info.atlas_sha256, &info,
               [&](const g::Rect&, const Pixel* pixels, std::ptrdiff_t stride) {
                   tiles->decode(pixels, stride, info, [&](unsigned i) { return core.used(i); });
                   core.chainGeometry().validate(*tiles);
                   core.blowGeometry().validate(*tiles);
                   for (const auto event : ledgeEvents) {
                       unsigned pair[2]{};
                       const int result = core.ledgePair(event, pair);
                       if (!core.supports(event)) {
                           require(result == PV_PACK_REJECTED && !pair[0] && !pair[1], "unbound ledge pair");
                           continue;
                       }
                       require(result == PV_PACK_OK && pair[0] < info.physical_count &&
                               pair[1] < info.physical_count, "ledge pair bounds");
                       checkLedgePair(*tiles, pair[0], pair[1]);
                   }
               });
    });
    loadFile("portrait.png", [&] {
        decode(root / L"portrait.png", info.portrait_sha256, nullptr,
               [&](const g::Rect& rect, const Pixel* pixels, std::ptrdiff_t stride) {
                   portrait = std::make_unique<g::Bitmap>(rect.Width, rect.Height, PixelFormat32bppPARGB);
                   g::BitmapData bits{};
                   require(portrait->LockBits(&rect, g::ImageLockModeWrite, PixelFormat32bppPARGB,
                                              &bits) == g::Ok, "cannot allocate portrait");
                   bool visible = false;
                   for (int row = 0; row < rect.Height; ++row) {
                       const auto* line = pixels + row * stride;
                       visible = visible || std::any_of(line, line + rect.Width,
                                                         [](Pixel p) { return p.a >= 8; });
                       std::memcpy(static_cast<BYTE*>(bits.Scan0) + row * bits.Stride, line,
                                   sizeof(Pixel) * rect.Width);
                   }
                   require(portrait->UnlockBits(&bits) == g::Ok && visible, "invisible portrait");
               });
    });

    displayName = core.text(PV_TEXT_DISPLAY_NAME);
    defaultName = core.text(PV_TEXT_DEFAULT_NAME);
}

Assets::Assets(Core& core, const fs::path& folder, const char* expectedId) {
    load(core, folder, expectedId, &atlas);
    g::Bitmap badge(48, 48, PixelFormat32bppPARGB);
    {
        g::Graphics graphics(&badge);
        quality(graphics);
        graphics.Clear(g::Color(0, 0, 0, 0));
        drawPortrait(graphics, *portrait, 0, 0, 48);
    }
    badge.GetHICON(&icon);
}

void Assets::loadSpeech(const Core& core) {
    const auto greeting = core.speech(PV_SPEECH_WELCOME);
    welcome = greeting.text;
    welcomeBubble = greeting.bubble;
    help = core.speech(PV_SPEECH_HELP).text;
    blowsBubbles = core.blowGeometry().available;
    canPat = core.supports(PV_EVT_TOUCH_PAT);
    visitsWindows = core.mode() == PV_OPEN_SINGLE && !core.transient() &&
                    (core.supports(PV_EVT_ROAM_FLY_READY) || core.supports(PV_EVT_ROAM_HOP_READY));
    crossesWindows = core.mode() == PV_OPEN_SINGLE && !core.transient() &&
                     core.supports(PV_EVT_CROSS_READY) && core.supports(PV_EVT_CROSS_AIR) &&
                     core.supports(PV_EVT_CROSS_LAND);
    catchesLedges = core.mode() == PV_OPEN_SINGLE && !core.transient() &&
                    (core.supports(PV_EVT_LAND_CATCH_LEDGE) || core.supports(PV_EVT_LAND_PLACE_LEDGE));
    previewExamples = core.mode() == PV_OPEN_PREVIEW && (core.proactive().flags & PV_PRO_HAS_EXAMPLES) &&
        std::any_of(std::begin(exampleOrder), std::end(exampleOrder),
                    [&core](unsigned theme) { return core.example(theme).line_id != 0; });
    compact = core.speech(PV_SPEECH_COMPACT_HELP).text;
    for (unsigned i = 0; i < choices.size(); ++i)
        choices[i] = core.speech(PV_SPEECH_CHAT_LABEL, i).text;
}
} // namespace pv
