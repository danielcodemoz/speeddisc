#pragma once
#include <cstring>
#include <iterator>
#include "commands.hpp"
#ifdef _WIN32
#include <windows.h>
#endif
inline bool copyCommand(int index
#ifdef _WIN32
    , HWND owner=GetActiveWindow()
#endif
){
    if(index<0||index>=int(std::size(cmdList)))return false;
#ifdef _WIN32
    const char* value=cmdList[index].cmd;
    const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value,-1,nullptr,0);
    if(count<=1||std::strpbrk(value,"\r\n"))return false;
    if(!owner)return false;
    auto h=GlobalAlloc(GMEM_MOVEABLE,size_t(count)*sizeof(wchar_t));
    if(!h)return false;
    auto dest=(wchar_t*)GlobalLock(h);
    if(!dest){GlobalFree(h);return false;}
    const bool valid=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value,-1,dest,count)==count;
    GlobalUnlock(h);
    bool ok=false;
    if(valid&&OpenClipboard(owner)){
        ok=EmptyClipboard()&&SetClipboardData(CF_UNICODETEXT,h)!=nullptr;
        CloseClipboard();
    }
    if(!ok)GlobalFree(h);
    return ok;
#else
    return false;
#endif
}
