#pragma once
// Whether a path names its place on its own. The C++ library on Windows
// (libstdc++) reads a path that starts with two separators, a network path
// ("\\server\share\dir") or one such as "\\?\D:\Photos", as a path from the
// root of the current drive: is_absolute() is false for it, and
// "C:\config" / "\\server\share" gives "C:\server\share". Every check of
// whether a path the operator gave is whole asks is_whole_path instead.
#include <filesystem>

namespace va {

// On Windows, whether `path` starts with two separators ('\' or '/'): a
// network path or one in the \\?\ or \\.\ form. Never on Linux, where
// "//server" is a path from the root.
bool starts_with_two_separators(const std::filesystem::path& path);

// Whether `path` names its place without a working directory or a folder to
// complete it: an absolute path, and on Windows one that starts with two
// separators.
bool is_whole_path(const std::filesystem::path& path);

} // namespace va
