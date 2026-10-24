#pragma once

#include <QString>

#include <memory>

struct archive;

namespace ketupaview::archive::detail {

class LibarchiveFileReader final {
public:
    explicit LibarchiveFileReader(QString archivePath);
    ~LibarchiveFileReader();

    LibarchiveFileReader(const LibarchiveFileReader &) = delete;
    LibarchiveFileReader &operator=(const LibarchiveFileReader &) = delete;

    [[nodiscard]] bool open(struct archive *reader, QString *error);

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace ketupaview::archive::detail
