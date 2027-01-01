// Exercise the same non-elevated bridge as the dashboard against a synthetic cache.
#include "focus_worker.hpp"
#include <chrono>
#include <fstream>
#include <iostream>

int wmain(int argc,wchar_t** argv){
    using namespace std::chrono_literals;
    namespace fs=std::filesystem;
    if(argc!=3)return 1;
    const fs::path root=fs::absolute(argv[2]),cache=root/"Microsoft"/"Windows"/"Explorer";
    if(fs::exists(root)||!fs::create_directories(cache)||!SetEnvironmentVariableW(L"LOCALAPPDATA",root.c_str()))return 2;
    const auto file=cache/"thumbcache_32.db";
    std::ofstream(file)<<"demo";
    std::ofstream(cache/"other.db")<<"ignore";
    focus_worker::Client worker;
    if(!worker.start(argv[1]))return 3;
    auto ready=[&]{
        for(int i=0;i<400;++i){
            auto s=worker.snapshot();
            if(!s.connected||s.outcomeUnknown)return false;
            if(s.ready&&!s.busy)return true;
            std::this_thread::sleep_for(25ms);
        }
        return false;
    };
    if(!ready())return 4;
    for(auto lang:{"pt","en"}){
        if(!worker.preview(7,lang)||!ready())return 5;
        auto s=worker.snapshot();
        if(!s.result.available||s.lastEvent!="result"||s.result.bytesFreed!=-1||s.progressLog.empty())return 6;
        if(s.result.title!=(std::string_view(lang)=="pt"?"4 B identificados":"4 B found"))return 7;
        if(fs::file_size(file)!=4||fs::file_size(cache/"other.db")!=6)return 8;
    }
    std::cout<<"Worker preview PT/EN OK. Both files intact.\n";
}
