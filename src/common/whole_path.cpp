#include "common/whole_path.h"

namespace va {

bool starts_with_two_separators(const std::filesystem::path& path)
{
    if constexpr (std::filesystem::path::preferred_separator == '\\') {
        const auto& native = path.native();
        const auto separator = [](auto character) { return character == '\\' || character == '/'; };
        return native.size() >= 2 && separator(native[0]) && separator(native[1]);
    }
    return false;
}

bool is_whole_path(const std::filesystem::path& path)
{
    return path.is_absolute() || starts_with_two_separators(path);
}

} // namespace va
