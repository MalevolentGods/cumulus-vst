#include "PresetFile.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#else
#include <spawn.h>
#include <sys/wait.h>
extern char** environ;
#endif

namespace cumulus {
namespace fs=std::filesystem;
namespace {
constexpr const char* header="Cumulus preset v1";
constexpr const char* keys[9]={"position","size","pitch","density","texture",
                               "drywet","spread","feedback","reverb"};
constexpr const char* scatterKeys[3]={"positionscatter","sizescatter","pitchscatter"};
constexpr const char* modes[4]={"Granular","Stretch","LoopingDelay","Spectral"};
constexpr std::uintmax_t largest=4096;
constexpr std::size_t most=200;

std::string lower(std::string_view text) {
    std::string out(text);
    for(auto& c:out) c=char(std::tolower(static_cast<unsigned char>(c)));
    return out;
}
}

fs::path userPresetFolder() {
    if(auto custom=std::getenv("CUMULUS_PRESET_DIR"); custom && *custom) return fs::path(custom);
#ifdef _WIN32
    if(auto data=std::getenv("APPDATA"); data && *data)
        return fs::path(data)/"Malevolent Gods"/"Cumulus"/"Presets"/"User";
#else
    if(auto home=std::getenv("HOME"); home && *home)
        return fs::path(home)/"Library"/"Audio"/"Presets"/"Malevolent Gods"/"Cumulus"/"User";
#endif
    return {};
}

bool validPresetName(std::string_view name) {
    if(name.empty() || name.size()>120 || name.front()=='.' || name.front()==' ' || name.back()==' ' ||
       name.back()=='.')
        return false;
    for(unsigned char c:name)
        if(c<32 || c==127 || std::string_view("/\\:*?\"<>|").find(char(c))!=std::string_view::npos)
            return false;
    // Reserved device names on Windows.
    auto stem=lower(name.substr(0,name.find('.')));
    for(auto reserved:{"con","prn","aux","nul","com1","com2","com3","com4","lpt1","lpt2","lpt3"})
        if(stem==reserved) return false;
    return true;
}

std::string encodePreset(const PresetValues& p) {
    std::string out=header;
    out+="\nmode ";
    out+=modes[std::clamp(p.mode,0,3)];
    out+="\n";
    char line[128];
    for(int i=0;i<9;++i) {
        std::snprintf(line,sizeof line,"%s %.17g\n",keys[i],p.values[i]);
        out+=line;
    }
    out+=p.sync?"sync 1\n":"sync 0\n";
    for(int i=0;i<3;++i) {
        std::snprintf(line,sizeof line,"%s %.17g\n",scatterKeys[i],p.scatter[i]);
        out+=line;
    }
    std::snprintf(line,sizeof line,"tape %.17g\nboost %.17g\nenvelope %.17g\n",p.tape,p.boost,p.envelope);
    out+=line;
    return out;
}

std::optional<PresetValues> decodePreset(std::string_view text) {
    std::istringstream in{std::string(text)};
    std::string line;
    if(!std::getline(in,line)) return {};
    if(!line.empty() && line.back()=='\r') line.pop_back();
    if(line!=header) return {};
    PresetValues p;
    bool seenMode=false;
    std::array<bool,9> seen{};
    while(std::getline(in,line)) {
        if(!line.empty() && line.back()=='\r') line.pop_back();
        auto space=line.find(' ');
        if(space==std::string::npos) continue;
        auto key=line.substr(0,space), value=line.substr(space+1);
        if(key=="mode") {
            auto found=std::find_if(std::begin(modes),std::end(modes),[&](auto m){return value==m;});
            if(found==std::end(modes)) return {};
            p.mode=int(found-std::begin(modes));
            seenMode=true;
            continue;
        }
        auto unit=[&](double& out) {
            char* end=nullptr;
            double v=std::strtod(value.c_str(),&end);
            if(end==value.c_str() || *end || !std::isfinite(v) || v<0 || v>1) return false;
            out=v;
            return true;
        };
        if(key=="sync") {
            if(value!="0" && value!="1") return {};
            p.sync=value=="1";
            continue;
        }
        for(int i=0;i<3;++i) if(key==scatterKeys[i] && !unit(p.scatter[i])) return {};
        if((key=="tape" && !unit(p.tape)) || (key=="boost" && !unit(p.boost)) ||
           (key=="envelope" && !unit(p.envelope))) return {};
        for(int i=0;i<9;++i) {
            if(key!=keys[i]) continue;
            if(!unit(p.values[i])) return {};
            seen[i]=true;
        }
        // Lines from newer builds are ignored.
    }
    if(!seenMode || std::find(seen.begin(),seen.end(),false)!=seen.end()) return {};
    return p;
}

std::vector<UserPreset> scanUserPresets(const fs::path& folder) {
    std::vector<UserPreset> out;
    std::error_code error;
    if(folder.empty() || fs::is_symlink(folder,error) || !fs::is_directory(folder,error)) return out;
    for(fs::directory_iterator it(folder,error),end;!error && it!=end;it.increment(error)) {
        const auto& path=it->path();
        auto name=path.stem().u8string();
        std::string text(name.begin(),name.end());
        if(path.extension()!=presetExtension || !validPresetName(text) ||
           it->is_symlink(error) || !it->is_regular_file(error) || it->file_size(error)>largest)
            continue;
        std::ifstream file(path,std::ios::binary);
        std::stringstream contents;
        contents<<file.rdbuf();
        if(auto sound=decodePreset(contents.str())) out.push_back({text,*sound});
        if(out.size()==most) break;
    }
    std::sort(out.begin(),out.end(),[](const auto& a,const auto& b){
        auto x=lower(a.name), y=lower(b.name);
        return x!=y?x<y:a.name<b.name;
    });
    return out;
}

SaveResult saveUserPreset(const fs::path& folder,std::string_view name,const PresetValues& p,bool overwrite) {
    if(!validPresetName(name) || folder.empty()) return SaveResult::Invalid;
    std::error_code error;
    if(fs::is_symlink(folder,error)) return SaveResult::Failed;
    fs::create_directories(folder,error);
    if(!fs::is_directory(folder,error)) return SaveResult::Failed;
    std::u8string file(name.begin(),name.end());
    auto target=folder/fs::path(file+u8".cumulus-preset");
    if(fs::exists(target,error) && (!overwrite || fs::is_symlink(target,error) || !fs::is_regular_file(target,error)))
        return fs::is_regular_file(target,error) && !fs::is_symlink(target,error)?SaveResult::Exists:SaveResult::Failed;
    // Write beside the target, then rename, so a failed save never leaves half a file.
    auto pending=target;
    pending+=".tmp";
    {
        std::ofstream file(pending,std::ios::binary|std::ios::trunc);
        auto text=encodePreset(p);
        file.write(text.data(),std::streamsize(text.size()));
        file.flush();
        if(!file) {fs::remove(pending,error); return SaveResult::Failed;}
    }
    fs::rename(pending,target,error);
    if(error) {fs::remove(pending,error); return SaveResult::Failed;}
    return SaveResult::Saved;
}

bool revealFolder(const fs::path& folder) {
    std::error_code error;
    if(folder.empty()) return false;
    fs::create_directories(folder,error);
    if(!fs::is_directory(folder,error)) return false;
#ifdef _WIN32
    return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",folder.wstring().c_str(),
                                                   nullptr,nullptr,SW_SHOWNORMAL))>32;
#else
    auto path=folder.string();
    char* argv[]={const_cast<char*>("/usr/bin/open"),path.data(),nullptr};
    pid_t pid;
    if(posix_spawn(&pid,argv[0],nullptr,nullptr,argv,environ)) return false;
    int status=0;
    waitpid(pid,&status,0);
    return WIFEXITED(status) && WEXITSTATUS(status)==0;
#endif
}
}
