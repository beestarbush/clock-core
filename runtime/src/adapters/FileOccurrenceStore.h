#pragma once

#include <filesystem>
#include <set>
#include <string>

namespace bee::clock::runtime
{

// Local file-backed occurrence persistence used only in headless tests without org.bee.Store.
class FileOccurrenceStore
{
  public:
    static std::set<std::string> load(const std::filesystem::path& path);
    static bool persist(const std::filesystem::path& path, const std::string& key);
};

} // namespace bee::clock::runtime
