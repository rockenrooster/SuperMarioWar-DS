#pragma once

#include <filesystem>
#include <string>
#include <string_view>

bool FileExists(const std::string& path);

/* All filenames must go through this door */
// TODO: Return fs::path
std::string convertPath(const std::string& source);
std::string convertPath(std::string_view relpath, const std::filesystem::path& packdir);

constexpr char dirSeparator() { return '/'; }

std::string GetNameFromFileName(const std::string& path, bool stripAuthor = false);
std::string stripCreatorAndExt(const std::string& filename);
std::string stripPathAndExtension(const std::string& path);
