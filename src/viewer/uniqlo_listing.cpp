#include "uniqlo_listing.hpp"
#include <algorithm>
#include <charconv>
#include <filesystem>
#include <sstream>
#include <stdexcept>
#include <system_error>
#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <mach-o/dyld.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace closet {
namespace {
namespace fs=std::filesystem;
constexpr std::size_t maximumOutput=16*1024;

#ifdef _WIN32
fs::path helperDirectory() {
    std::wstring executable(32768,L'\0');
    const auto length=GetModuleFileNameW(nullptr,executable.data(),DWORD(executable.size()));
    if(!length || length>=executable.size()) throw std::runtime_error("Could not locate the fitting room executable.");
    executable.resize(length);
    return fs::path(executable).parent_path()/"uniqlo-browser";
}

std::string browserOutput(const fs::path& script,const std::string& url) {
    std::wstring node(32768,L'\0');
    const DWORD length=SearchPathW(nullptr,L"node.exe",nullptr,DWORD(node.size()),node.data(),nullptr);
    if(!length || length>=node.size()) throw std::runtime_error("Install Node.js 18 or newer to import from UNIQLO.");
    node.resize(length);
    std::wstring command=L"\""+node+L"\" \""+script.wstring()+L"\" \""+std::wstring(url.begin(),url.end())+L"\"";

    SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES),nullptr,TRUE};
    HANDLE reader=nullptr,writer=nullptr;
    if(!CreatePipe(&reader,&writer,&security,0)) throw std::runtime_error("Could not open the UNIQLO browser output.");
    STARTUPINFOW startup{};
    startup.cb=sizeof(startup);
    startup.dwFlags=STARTF_USESTDHANDLES;
    startup.hStdOutput=writer;
    startup.hStdError=writer;
    startup.hStdInput=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ,&security,OPEN_EXISTING,0,nullptr);
    PROCESS_INFORMATION process{};
    const bool started=SetHandleInformation(reader,HANDLE_FLAG_INHERIT,0) &&
        CreateProcessW(node.c_str(),command.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&process);
    if(startup.hStdInput!=INVALID_HANDLE_VALUE) CloseHandle(startup.hStdInput);
    CloseHandle(writer);
    if(!started) {
        CloseHandle(reader);
        throw std::runtime_error("Could not start the UNIQLO browser helper.");
    }
    CloseHandle(process.hThread);
    std::string output;
    output.reserve(maximumOutput);
    char buffer[1024];
    for(DWORD received;ReadFile(reader,buffer,sizeof(buffer),&received,nullptr) && received;)
        output.append(buffer,std::min<std::size_t>(received,maximumOutput-output.size()));
    CloseHandle(reader);
    WaitForSingleObject(process.hProcess,INFINITE);
    CloseHandle(process.hProcess);
    return output;
}
#else
fs::path helperDirectory() {
    uint32_t capacity=0;
    _NSGetExecutablePath(nullptr,&capacity);
    std::string executable(capacity,'\0');
    if(_NSGetExecutablePath(executable.data(),&capacity)!=0)
        throw std::runtime_error("Could not locate the fitting room executable.");
    return fs::weakly_canonical(fs::path(executable.c_str())).parent_path()/"uniqlo-browser";
}

std::string browserOutput(const fs::path& script,const std::string& url) {
    std::string node="node";
    // Finder gives bundles a shorter PATH than an interactive terminal.
    for(const char* candidate:{"/opt/homebrew/bin/node","/usr/local/bin/node"}) {
        if(access(candidate,X_OK)==0) {
            node=candidate;
            break;
        }
    }
    std::string path=script.string(),address=url;
    char* args[]={node.data(),path.data(),address.data(),nullptr};

    int descriptors[2];
    if(pipe(descriptors)!=0) throw std::runtime_error("Could not open the UNIQLO browser output.");
    posix_spawn_file_actions_t actions;
    int error=posix_spawn_file_actions_init(&actions);
    pid_t pid{};
    if(!error) {
        error=posix_spawn_file_actions_addclose(&actions,descriptors[0]);
        if(!error) error=posix_spawn_file_actions_adddup2(&actions,descriptors[1],STDOUT_FILENO);
        if(!error) error=posix_spawn_file_actions_adddup2(&actions,descriptors[1],STDERR_FILENO);
        if(!error) error=posix_spawn_file_actions_addclose(&actions,descriptors[1]);
        if(!error) error=posix_spawnp(&pid,node.c_str(),&actions,nullptr,args,environ);
        posix_spawn_file_actions_destroy(&actions);
    }
    close(descriptors[1]);
    if(error) {
        close(descriptors[0]);
        if(error==ENOENT) throw std::runtime_error("Install Node.js 18 or newer to import from UNIQLO.");
        throw std::runtime_error("Could not start the UNIQLO browser helper.");
    }

    std::string output;
    output.reserve(maximumOutput);
    char buffer[1024];
    for(;;) {
        const auto received=read(descriptors[0],buffer,sizeof(buffer));
        if(received<0 && errno==EINTR) continue;
        if(received<=0) break;
        output.append(buffer,std::min<std::size_t>(received,maximumOutput-output.size()));
    }
    close(descriptors[0]);
    while(waitpid(pid,nullptr,0)<0 && errno==EINTR) {}
    return output;
}
#endif

UniqloListingResult readListing(const std::string& output) {
    std::istringstream stream(output);
    auto line=[&] {
        std::string value;
        std::getline(stream,value);
        if(!value.empty() && value.back()=='\r') value.pop_back();
        return value;
    };
    std::string status;
    while(stream && status!="OK" && status!="ERROR") status=line();
    if(status=="ERROR") return line();
    if(status!="OK") return "The browser helper did not return a finished size chart.";

    const auto name=line(),colorName=line(),colorCode=line(),hex=line(),mens=line(),oversized=line();
    const auto small=line(),medium=line(),large=line();
    const auto chart=parseUniqloTeeChart(small+'\n'+medium+'\n'+large);
    unsigned rgb=0;
    const auto hexResult=std::from_chars(hex.data(),hex.data()+hex.size(),rgb,16);
    if(name.empty() || colorName.empty() || colorCode.size()!=2 || hex.size()!=6 ||
       hexResult.ec!=std::errc{} || hexResult.ptr!=hex.data()+hex.size() || !chart ||
       (mens!="0" && mens!="1") || (oversized!="0" && oversized!="1"))
        return "UNIQLO returned an incomplete or unsupported finished size chart.";
    const Vec3 color{(rgb>>16)/255.f,((rgb>>8)&255)/255.f,(rgb&255)/255.f};
    return UniqloTeeListing{name,colorName,colorCode,color,mens=="1",oversized=="1",*chart};
}
}

UniqloListingResult fetchUniqloListing(const UniqloLink& link) {
    try {
        const auto helper=helperDirectory()/"uniqlo-browser.cjs";
        if(!fs::exists(helper)) return "The UNIQLO browser helper is missing from this build.";
        return readListing(browserOutput(helper,link.url));
    } catch(const std::exception& error) {
        return std::string(error.what());
    }
}
}
