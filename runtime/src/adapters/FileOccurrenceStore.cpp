#include "FileOccurrenceStore.h"

#include <cerrno>
#include <fcntl.h>
#include <fstream>
#include <stdexcept>
#include <unistd.h>

namespace bee::clock::runtime
{

std::set<std::string> FileOccurrenceStore::load(const std::filesystem::path& path)
{
    std::set<std::string> occurrences;
    std::ifstream input(path);
    if (!input) {
        std::error_code error;
        if (std::filesystem::exists(path, error) || error) {
            throw std::runtime_error("could not open occurrence file");
        }
        return occurrences;
    }

    std::string key;
    while (std::getline(input, key)) {
        if (!key.empty()) {
            occurrences.insert(key);
        }
    }

    if (input.bad()) {
        throw std::runtime_error("could not read occurrence file");
    }
    return occurrences;
}

bool FileOccurrenceStore::persist(const std::filesystem::path& path, const std::string& key)
{
    const int fileDescriptor = open(path.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
    if (fileDescriptor < 0) {
        return false;
    }

    const std::string record = key + '\n';
    std::size_t written = 0;
    while (written < record.size()) {
        const ssize_t count = write(fileDescriptor, record.data() + written, record.size() - written);
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            close(fileDescriptor);
            return false;
        }
        written += static_cast<std::size_t>(count);
    }

    if (fsync(fileDescriptor) != 0 || close(fileDescriptor) != 0) {
        return false;
    }

    const auto parent = path.parent_path();
    const std::string directory = parent.empty() ? "." : parent.string();
    const int directoryDescriptor = open(directory.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (directoryDescriptor < 0) {
        return false;
    }

    const bool ok = fsync(directoryDescriptor) == 0;
    close(directoryDescriptor);
    return ok;
}

} // namespace bee::clock::runtime
