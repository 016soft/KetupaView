#define NOMINMAX

#include <ketupaview/archive/archive_backend.h>
#include "performance/navigation_performance.h"

#include <QCoreApplication>

#include <archive.h>
#include <archive_entry.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <psapi.h>
#include <windows.h>
#pragma comment(lib, "Psapi.lib")
#else
#include <sys/types.h>
#include <sys/resource.h>
#endif

namespace {

constexpr std::size_t ReadBlockSize = 64 * 1024;

struct ReaderState final {
    std::string path;
    std::FILE *file = nullptr;
    std::vector<char> buffer;
    std::uint64_t opens = 0;
    std::uint64_t reads = 0;
    std::uint64_t bytesRead = 0;
    std::uint64_t seeks = 0;
    std::uint64_t skips = 0;
    std::uint64_t bytesSkipped = 0;
};

int openFile(struct archive *reader, void *opaque)
{
    auto &state = *static_cast<ReaderState *>(opaque);
    state.file = std::fopen(state.path.c_str(), "rb");
    if (state.file == nullptr) {
        archive_set_error(reader, errno, "%s", "Fixture open failed");
        return ARCHIVE_FATAL;
    }
    ++state.opens;
    return ARCHIVE_OK;
}

// The direct C-API comparison uses callbacks to count physical reads and seeks.
la_ssize_t readBlock(struct archive *reader, void *opaque, const void **buffer)
{
    auto &state = *static_cast<ReaderState *>(opaque);
    const std::size_t count = std::fread(state.buffer.data(), 1, state.buffer.size(), state.file);
    ++state.reads;
    state.bytesRead += count;
    if (count == 0 && std::ferror(state.file)) {
        archive_set_error(reader, errno, "%s", "Fixture read failed");
        return -1;
    }
    *buffer = state.buffer.data();
    return static_cast<la_ssize_t>(count);
}

la_int64_t skipBlock(struct archive *, void *opaque, la_int64_t request)
{
    auto &state = *static_cast<ReaderState *>(opaque);
    ++state.skips;
    if (request <= 0) {
        return 0;
    }
#if defined(_WIN32)
    const __int64 oldPosition = _ftelli64(state.file);
    if (oldPosition < 0 || _fseeki64(state.file, 0, SEEK_END) != 0) {
        return 0;
    }
    const __int64 end = _ftelli64(state.file);
    const __int64 amount = std::min<__int64>(request, std::max<__int64>(0, end - oldPosition));
    if (_fseeki64(state.file, oldPosition + amount, SEEK_SET) != 0) {
        return 0;
    }
#else
    const off_t oldPosition = ftello(state.file);
    if (oldPosition < 0 || fseeko(state.file, 0, SEEK_END) != 0) {
        return 0;
    }
    const off_t end = ftello(state.file);
    const off_t amount = std::min<off_t>(static_cast<off_t>(request),
                                         std::max<off_t>(0, end - oldPosition));
    if (fseeko(state.file, oldPosition + amount, SEEK_SET) != 0) {
        return 0;
    }
#endif
    state.bytesSkipped += static_cast<std::uint64_t>(amount);
    return static_cast<la_int64_t>(amount);
}

la_int64_t seekFile(struct archive *reader, void *opaque, la_int64_t offset, int whence)
{
    auto &state = *static_cast<ReaderState *>(opaque);
    ++state.seeks;
#if defined(_WIN32)
    if (_fseeki64(state.file, offset, whence) != 0) {
#else
    if (fseeko(state.file, static_cast<off_t>(offset), whence) != 0) {
#endif
        archive_set_error(reader, errno, "%s", "Fixture seek failed");
        return ARCHIVE_FATAL;
    }
#if defined(_WIN32)
    return static_cast<la_int64_t>(_ftelli64(state.file));
#else
    return static_cast<la_int64_t>(ftello(state.file));
#endif
}

int closeFile(struct archive *, void *opaque)
{
    auto &state = *static_cast<ReaderState *>(opaque);
    if (state.file != nullptr) {
        std::fclose(state.file);
        state.file = nullptr;
    }
    return ARCHIVE_OK;
}

std::uint64_t peakWorkingSetBytes()
{
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS counters{};
    counters.cb = sizeof(counters);
    return GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))
               ? static_cast<std::uint64_t>(counters.PeakWorkingSetSize)
               : 0;
#else
    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) != 0) {
        return 0;
    }
    return static_cast<std::uint64_t>(usage.ru_maxrss) * 1024;
#endif
}

bool imageSuffix(const char *path)
{
    if (path == nullptr) {
        return false;
    }
    const char *dot = std::strrchr(path, '.');
    if (dot == nullptr) {
        return false;
    }
    std::string suffix(dot);
    std::transform(suffix.begin(), suffix.end(), suffix.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return suffix == ".png" || suffix == ".jpg" || suffix == ".jpeg" || suffix == ".gif" ||
           suffix == ".webp" || suffix == ".bmp" || suffix == ".tif" || suffix == ".tiff";
}

struct Counts final {
    std::uint64_t entries = 0;
    std::uint64_t images = 0;
    std::uint64_t dataSkips = 0;
    bool success = false;
    std::string format;
    std::string error;
    std::vector<std::string> imagePaths;
};

std::uint64_t imagePathsHash(std::vector<std::string> paths)
{
    std::sort(paths.begin(), paths.end());
    std::uint64_t hash = 14695981039346656037ULL;
    for (const std::string &path : paths) {
        for (const unsigned char byte : path) {
            hash ^= byte;
            hash *= 1099511628211ULL;
        }
        hash ^= '\n';
        hash *= 1099511628211ULL;
    }
    return hash;
}

Counts listWithLibarchive(const std::string &path, bool explicitSeekable,
                          std::size_t readBlockSize, ReaderState &state)
{
    Counts counts;
    state.buffer.assign(readBlockSize, '\0');
    std::unique_ptr<struct archive, decltype(&archive_read_free)> reader(archive_read_new(),
                                                                         archive_read_free);
    if (!reader) {
        counts.error = "archive_read_new failed";
        return counts;
    }
    if (archive_read_support_filter_all(reader.get()) < ARCHIVE_WARN) {
        counts.error = "filter registration failed";
        return counts;
    }
    const int formatStatus = explicitSeekable
                                 ? archive_read_support_format_zip_seekable(reader.get())
                                 : archive_read_support_format_all(reader.get());
    if (formatStatus < ARCHIVE_WARN) {
        counts.error = "format registration failed";
        return counts;
    }
    if (archive_read_set_seek_callback(reader.get(), seekFile) < ARCHIVE_WARN) {
        counts.error = "seek callback registration failed";
        return counts;
    }
    state.path = path;
    const int openStatus = archive_read_open2(reader.get(), &state, openFile, readBlock,
                                               skipBlock, closeFile);
    if (openStatus != ARCHIVE_OK) {
        const char *message = archive_error_string(reader.get());
        counts.error = message == nullptr ? "archive_read_open2 failed" : message;
        return counts;
    }
    struct archive_entry *entry = nullptr;
    int status = ARCHIVE_OK;
    while ((status = archive_read_next_header(reader.get(), &entry)) == ARCHIVE_OK) {
        if (counts.entries == 0) {
            const char *name = archive_format_name(reader.get());
            counts.format = name == nullptr ? "unknown" : name;
        }
        ++counts.entries;
        if (imageSuffix(archive_entry_pathname_utf8(entry))) {
            ++counts.images;
            counts.imagePaths.emplace_back(archive_entry_pathname_utf8(entry));
        }
        ++counts.dataSkips;
        if (archive_read_data_skip(reader.get()) < ARCHIVE_WARN) {
            const char *message = archive_error_string(reader.get());
            counts.error = message == nullptr ? "archive_read_data_skip failed" : message;
            return counts;
        }
    }
    if (status != ARCHIVE_EOF) {
        const char *message = archive_error_string(reader.get());
        counts.error = message == nullptr ? "header iteration failed" : message;
        return counts;
    }
    counts.success = true;
    return counts;
}

void printJsonString(const std::string &value)
{
    for (const unsigned char ch : value) {
        if (ch == '"' || ch == '\\') {
            std::cout << '\\' << static_cast<char>(ch);
        } else if (ch >= 0x20) {
            std::cout << static_cast<char>(ch);
        }
    }
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc != 3) {
        std::cerr << "usage: archive_listing_benchmark <production|all|zip_seekable> <archive>\n";
        return 2;
    }
    const std::string mode(argv[1]);
    const std::string path(argv[2]);
    const auto start = std::chrono::steady_clock::now();
    Counts counts;
    ReaderState state;
    std::uint64_t readerOpens = 0;
    std::uint64_t backendHeaders = 0;
    std::uint64_t backendSkips = 0;
    std::uint64_t backendReads = 0;
    std::uint64_t backendReadBytes = 0;
    std::uint64_t backendSeeks = 0;
    qint64 backendOpenNs = 0;
    qint64 backendHeaderScanNs = 0;
    std::vector<std::string> selectedImages;

    if (mode == "production") {
        ketupaview::ui::NavigationPerformance::setObserver([&](const auto &event) {
            using ketupaview::ui::NavigationPerfStage;
            if (event.stage == NavigationPerfStage::ArchiveReaderOpen) {
                readerOpens += static_cast<std::uint64_t>(event.amount);
                backendOpenNs += event.durationNs;
            } else if (event.stage == NavigationPerfStage::ArchiveHeaderScan) {
                backendHeaders += static_cast<std::uint64_t>(event.amount);
                backendHeaderScanNs += event.durationNs;
            } else if (event.stage == NavigationPerfStage::ArchiveDataSkipCalls) {
                backendSkips += static_cast<std::uint64_t>(event.amount);
            } else if (event.stage == NavigationPerfStage::LinuxQFileRead) {
                backendReads += static_cast<std::uint64_t>(event.amount);
            } else if (event.stage == NavigationPerfStage::LinuxQFileReadBytes) {
                backendReadBytes += static_cast<std::uint64_t>(event.amount);
            } else if (event.stage == NavigationPerfStage::LinuxQFileSeek) {
                backendSeeks += static_cast<std::uint64_t>(event.amount);
            }
        });
        const auto operationId = ketupaview::ui::NavigationPerformance::beginOperation(false);
        ketupaview::ui::NavigationPerformance::OperationScope scope(
            operationId, ketupaview::ui::NavigationPerfThread::ArchiveWorker);
        const auto result = ketupaview::archive::listImages(
            QString::fromLocal8Bit(path.c_str()),
            {QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
             QStringLiteral("gif"), QStringLiteral("webp"), QStringLiteral("bmp"),
             QStringLiteral("tif"), QStringLiteral("tiff")});
        counts.success = result.error.isEmpty();
        counts.images = result.images.size();
        counts.error = result.error.toStdString();
        counts.entries = backendHeaders;
        selectedImages.reserve(static_cast<std::size_t>(result.images.size()));
        for (const auto &image : result.images) {
            selectedImages.push_back(image.path.toUtf8().toStdString());
        }
    } else if (mode == "all" || mode == "zip_seekable" || mode == "all_16k" ||
               mode == "all_4k" || mode == "all_1k" || mode == "zip_seekable_16k" ||
               mode == "zip_seekable_4k") {
        const bool explicitSeekable = mode.starts_with("zip_seekable");
        std::size_t blockSize = ReadBlockSize;
        if (mode.ends_with("_16k")) {
            blockSize = 16 * 1024;
        } else if (mode.ends_with("_4k")) {
            blockSize = 4 * 1024;
        } else if (mode.ends_with("_1k")) {
            blockSize = 1024;
        }
        counts = listWithLibarchive(path, explicitSeekable, blockSize, state);
        selectedImages = counts.imagePaths;
    } else {
        std::cerr << "unknown mode\n";
        return 2;
    }

    const auto finish = std::chrono::steady_clock::now();
    const double elapsedMs = std::chrono::duration<double, std::milli>(finish - start).count();
    std::cout << "{\"mode\":\"";
    printJsonString(mode);
    std::cout << "\",\"ok\":" << (counts.success ? "true" : "false")
              << ",\"entries\":" << counts.entries << ",\"images\":" << counts.images
              << ",\"format\":\"";
    printJsonString(counts.format);
    std::cout << "\",\"listing_ms\":" << elapsedMs
              << ",\"reader_opens\":" << (mode == "production" ? readerOpens : state.opens)
              << ",\"reader_open_ms\":" << static_cast<double>(backendOpenNs) / 1'000'000.0
              << ",\"header_scan_ms\":" << static_cast<double>(backendHeaderScanNs) / 1'000'000.0
              << ",\"metadata_queries\":0"
              << ",\"attribute_queries\":0"
              << ",\"read_calls\":" << (mode == "production" ? backendReads : state.reads)
              << ",\"bytes_read\":" << (mode == "production" ? backendReadBytes : state.bytesRead)
              << ",\"seek_calls\":" << (mode == "production" ? backendSeeks : state.seeks)
              << ",\"skip_calls\":" << (mode == "production" ? backendSkips : counts.dataSkips)
              << ",\"bytes_skipped\":" << state.bytesSkipped
              << ",\"image_paths_hash\":\"" << std::hex << imagePathsHash(selectedImages)
              << std::dec << "\""
              << ",\"peak_working_set_bytes\":" << peakWorkingSetBytes()
              << ",\"error\":\"";
    printJsonString(counts.error);
    std::cout << "\"}\n";
    return counts.success ? 0 : 1;
}
