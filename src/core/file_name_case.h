#pragma once

namespace ketupaview {

enum class FileNameCase {
    Sensitive,
    Insensitive,
};

// Case rule of the platform's default file systems. Paths typed, dropped or
// passed on the command line may differ in case from directory listings on
// Windows and macOS, so path matching there must ignore case.
inline constexpr FileNameCase PlatformFileNameCase =
#if defined(_WIN32) || defined(__APPLE__)
    FileNameCase::Insensitive;
#else
    FileNameCase::Sensitive;
#endif

} // namespace ketupaview
