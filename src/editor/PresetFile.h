#pragma once
#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace cumulus {
// What a preset sets: Mode and the nine dials, normalized like parameters 100–108.
struct PresetValues {
    int mode{};
    std::array<double,9> values{};
    // Parameters 113–116. Older files lack them: Sync off, scatter centered.
    bool sync{};
    std::array<double,3> scatter{.5,.5,.5};
    // Parameters 117 and 118, zero in older files.
    double tape{},boost{};
    // Parameter 119, centered in older files.
    double envelope{.5};
};
struct UserPreset {
    std::string name;
    PresetValues sound;
};
enum class SaveResult { Saved, Exists, Invalid, Failed };

// macOS: ~/Library/Audio/Presets/Malevolent Gods/Cumulus/User
// Windows: %APPDATA%\Malevolent Gods\Cumulus\Presets\User
// CUMULUS_PRESET_DIR overrides both (tests).
std::filesystem::path userPresetFolder();
bool validPresetName(std::string_view);
std::string encodePreset(const PresetValues&);
std::optional<PresetValues> decodePreset(std::string_view);
// Editor thread only. Skips hidden, linked, foreign and malformed files.
std::vector<UserPreset> scanUserPresets(const std::filesystem::path& folder);
SaveResult saveUserPreset(const std::filesystem::path& folder,std::string_view name,
                          const PresetValues&,bool overwrite);
// Opens the folder in Finder or Explorer, creating it first.
bool revealFolder(const std::filesystem::path&);
inline constexpr const char* presetExtension=".cumulus-preset";
}
