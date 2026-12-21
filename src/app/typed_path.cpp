#include "app/typed_path.h"

#include "common/utf8.h"
#include "common/whole_path.h"
#include "core/engine/candidates.h"
#include "platform/platform_services.h"

#include <system_error>

namespace va::app {
namespace {

// Whether `text`, a root refused for being written in the \\?\ or \\.\ form,
// names a volume by its GUID behind its four-character prefix ("Volume{", in
// any case): a volume's GUID path written otherwise than in the \\?\ form
// that mountvol lists, which is taken (decision 0029, point 3), as with
// "\\.\" in front or with its GUID cut short.
bool names_a_volume_guid(std::string_view text)
{
    constexpr std::string_view volume = "volume{";
    if (text.size() < 4 + volume.size()) {
        return false;
    }
    for (std::size_t index = 0; index < volume.size(); ++index) {
        const char character = text[4 + index];
        const char lower = character >= 'A' && character <= 'Z' ? static_cast<char>(character - 'A' + 'a') : character;
        if (lower != volume[index]) {
            return false;
        }
    }
    return true;
}

} // namespace

std::filesystem::path typed_path(std::string_view text)
{
    if (text.empty()) {
        return {};
    }
    const auto typed = path_from_utf8(text);
    if (starts_with_two_separators(typed)) {
        // As typed, but for a volume's GUID path, made normal after its GUID
        // (decision 0029, point 3): Windows reads it as given, so ".." and
        // "." in it would otherwise be read as names.
        return platform::normal_volume_guid_path(typed);
    }
    std::error_code error;
    const auto absolute = std::filesystem::absolute(typed, error);
    return (error ? typed : absolute).lexically_normal();
}

std::filesystem::path typed_root(std::string_view text)
{
    return platform::resolve_subst_drive(without_trailing_separators(typed_path(text)));
}

std::optional<std::string> root_refusal(const std::filesystem::path& root)
{
    switch (platform::archive_root_kind(root)) {
    case platform::RootKind::NetworkShare:
        return "the archive root is on a network share; VeriArchive registers and verifies folders on volumes "
               "attached to this computer";
    case platform::RootKind::DevicePath: {
        const auto text = path_to_utf8(root);
        if (names_a_volume_guid(text)) {
            return R"(write a volume's GUID path exactly as mountvol lists it, with \\?\ in front)";
        }
        // The four characters of the prefix as typed: "\\?\", "\\.\", "//?/".
        return "write the archive root without " + text.substr(0, 4) + " in front (for example D:\\Photos)";
    }
    case platform::RootKind::Usable:
        break;
    }
    return std::nullopt;
}

std::optional<std::string> root_absent(const std::filesystem::path& root, std::string_view typed)
{
    switch (platform::root_presence(root)) {
    case platform::RootPresence::Missing:
        return "the folder or volume " + std::string(typed) + " was not found";
    case platform::RootPresence::NotAttached: {
        // Only a root that starts with a drive letter is not attached.
        auto drive = path_to_utf8(root).substr(0, 2);
        if (drive[0] >= 'a' && drive[0] <= 'z') {
            drive[0] = static_cast<char>(drive[0] - 'a' + 'A');
        }
        return "the folder or volume " + std::string(typed) + " was not found: no volume is attached as " + drive +
               "; check that the device that holds it is attached";
    }
    case platform::RootPresence::Folder:
    case platform::RootPresence::NotAFolder:
    case platform::RootPresence::Unknown:
        break;
    }
    return std::nullopt;
}

std::optional<std::string> root_not_taken(const std::filesystem::path& root, std::string_view typed)
{
    if (auto refusal = root_refusal(root)) {
        return refusal;
    }
    if (auto absent = root_absent(root, typed)) {
        return absent;
    }
    // Asked of the platform: the C++ library cannot tell that a volume's GUID
    // path is a folder (decision 0029, point 3).
    if (!platform::is_directory(root)) {
        return "not a directory: " + std::string(typed);
    }
    return std::nullopt;
}

} // namespace va::app
