#include "editor/PresetFile.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

using namespace cumulus;
namespace fs = std::filesystem;
#define require(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); return 1; } } while (0)

int main() {
    auto root = fs::temp_directory_path() / "cumulus-preset-test";
    fs::remove_all(root);
    auto folder = root / "User";

    // Names become file names, so path characters and hidden names are refused.
    require(validPresetName("Shimmer 2"));
    for (auto bad : {"", ".hidden", "a/b", "a\\b", "a:b", "tab\tname", " lead", "trail "})
        require(!validPresetName(bad));
    require(!validPresetName(std::string(121, 'x')));

    // Round trip keeps every value exactly.
    PresetValues sound{2, {.1, .2, .5 + 7 / 96., .3, .4, .5, .6, .7, .8}};
    auto text = encodePreset(sound);
    auto decoded = decodePreset(text);
    require(decoded && decoded->mode == 2 && decoded->values == sound.values);

    // Malformed or out-of-range files are rejected, unknown lines ignored.
    require(!decodePreset(""));
    require(!decodePreset("Cumulus preset v2\nmode Granular\n"));
    auto missing = text.substr(0, text.find("reverb"));
    require(!decodePreset(missing));
    require(!decodePreset(text + "position 2\n"));
    require(!decodePreset("Cumulus preset v1\nmode Wobble\n" + text.substr(text.find("position"))));
    require(decodePreset(text + "comment from a newer build\n"));

    // Sync and scatter (BEADS_UPDATE.md) round trip too. Files written
    // before they existed load with Sync off and scatter centered.
    PresetValues moving{0, sound.values, true, {.1, .9, .65}};
    auto motion = decodePreset(encodePreset(moving));
    require(motion && motion->sync && motion->scatter == moving.scatter);
    require(text.find("sync 0") != std::string::npos);
    std::string older;
    for (size_t at = 0; at < text.size();) {
        auto end = text.find('\n', at) + 1;
        auto line = text.substr(at, end - at);
        if (line.rfind("sync", 0) && line.find("scatter") == std::string::npos) older += line;
        at = end;
    }
    auto legacy = decodePreset(older);
    require(older.find("scatter") == std::string::npos && legacy && !legacy->sync);
    require(legacy->scatter == (std::array<double, 3>{.5, .5, .5}));
    require(!decodePreset(text + "pitchscatter 1.5\n"));
    require(!decodePreset(text + "sync 2\n"));

    // Tape and Feedback boost round trip; older files load with both at zero.
    PresetValues worn{1, sound.values, false, {.5, .5, .5}, .65, .25};
    auto character = decodePreset(encodePreset(worn));
    require(character && character->tape == .65 && character->boost == .25);
    std::string plain;
    for (size_t at = 0; at < text.size();) {
        auto end = text.find('\n', at) + 1;
        auto line = text.substr(at, end - at);
        if (line.rfind("tape", 0) && line.rfind("boost", 0) && line.rfind("envelope", 0)) plain += line;
        at = end;
    }
    auto untouched = decodePreset(plain);
    require(text.find("tape 0") != std::string::npos && plain.find("tape") == std::string::npos);
    require(untouched && untouched->tape == 0 && untouched->boost == 0);
    require(!decodePreset(text + "tape -0.1\n"));
    require(!decodePreset(text + "boost nan\n"));
    // Envelope likewise; older files load centered.
    PresetValues shaped{0, sound.values, false, {.5, .5, .5}, 0, 0, .1};
    auto envelope = decodePreset(encodePreset(shaped));
    require(envelope && envelope->envelope == .1 && untouched->envelope == .5);
    require(!decodePreset(text + "envelope 1.2\n"));

    // An empty or missing folder lists nothing; saving creates it.
    require(scanUserPresets(folder).empty());
    require(saveUserPreset(folder, "b second", sound, false) == SaveResult::Saved);
    require(saveUserPreset(folder, "A first", PresetValues{0, sound.values}, false) == SaveResult::Saved);
    require(saveUserPreset(folder, "A first", sound, false) == SaveResult::Exists);
    require(saveUserPreset(folder, "bad/name", sound, false) == SaveResult::Invalid);
    {
        std::ofstream(folder / "broken.cumulus-preset") << "nonsense";
        std::ofstream(folder / "notes.txt") << encodePreset(sound);
        std::ofstream(folder / ".hidden.cumulus-preset") << encodePreset(sound);
    }
    auto list = scanUserPresets(folder);
    require(list.size() == 2);
    require(list[0].name == "A first" && list[0].sound.mode == 0);  // case-insensitive order
    require(list[1].name == "b second" && list[1].sound.values == sound.values);

    // Replacing needs an explicit overwrite and leaves no temporary files.
    require(saveUserPreset(folder, "A first", sound, true) == SaveResult::Saved);
    list = scanUserPresets(folder);
    require(list.size() == 2 && list[0].sound.mode == 2);
    for (auto& entry : fs::directory_iterator(folder))
        require(entry.path().extension() != ".tmp");

    // Tests and hosts can redirect the folder.
#ifdef _WIN32
    _putenv_s("CUMULUS_PRESET_DIR", folder.string().c_str());
#else
    setenv("CUMULUS_PRESET_DIR", folder.string().c_str(), 1);
#endif
    require(userPresetFolder() == folder);
    fs::remove_all(root);
    return 0;
}
