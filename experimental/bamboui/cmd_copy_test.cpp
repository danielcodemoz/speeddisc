// Only run on a disposable Windows CI desktop.
#include <string>
#include <cstdio>
#include "cmd_copy.hpp"

int main() {
    HWND w=CreateWindowExW(0,L"STATIC",L"Clipboard test",WS_POPUP,0,0,1,1,
                           nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!w || copyCommand(-1,w) || copyCommand(int(std::size(cmdList)),w))return 1;
    for(int i=0;i<int(std::size(cmdList));++i){
        bool ok=false;
        for(int attempt=0;attempt<20&&!ok;++attempt){
            if(attempt)Sleep(40);
            if(!copyCommand(i,w)||!OpenClipboard(w))continue;
            auto h=GetClipboardData(CF_UNICODETEXT);
            auto s=h?static_cast<const wchar_t*>(GlobalLock(h)):nullptr;
            std::string cmd=cmdList[i].cmd;
            ok=s&&std::wstring(cmd.begin(),cmd.end())==s;
            if(s)GlobalUnlock(h);
            CloseClipboard();
        }
        if(!ok)return 2;
    }
    DestroyWindow(w);
    std::printf("Clipboard round trips: %zu\n",std::size(cmdList));
}
