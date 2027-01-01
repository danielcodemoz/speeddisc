#pragma once
// Focus's same-user NDJSON transport. The Go worker retains all authority
// over operation confirmation and execution. This header launches only the
// installed review engine in explicit worker mode; it never elevates or
// issues maintenance requests on its own.
#include <algorithm>
#include <array>
#include <charconv>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace focus_worker {
inline constexpr std::size_t requestLimit=64u*1024u;
inline constexpr std::size_t eventLimit=8u*1024u*1024u;

struct Progress { int step=0,total=0,percent=-1; std::string label; };
struct Row { std::string label,value; };
struct Result {
    bool available=false;
    std::string title,status,lang,started;
    std::int64_t durationMS=0,bytesFreed=-1;
    std::vector<Row> rows;
    std::int64_t rowsOmitted=0;
};
struct StartupItem {
    std::string id,name,detail;
    bool canDisable=false;
};
struct CatalogItem {
    std::string id,category,title,detail;
    bool needsAdmin=false,mutates=false,guided=false;
};
struct ExportResult { bool available=false,ok=false; std::string path,error; };
struct StorageCategory { std::string name; std::int64_t bytes=0,count=0; };
struct StorageLargest { std::string path; std::int64_t bytes=0; };
struct StorageDuplicate { std::int64_t bytes=0; std::vector<std::string> files; };
struct StorageResult {
    bool available=false,partial=false;
    std::string root,reason;
    std::int64_t scannedFiles=0,scannedBytes=0,skipped=0,duplicateGroups=0,hashedBytes=0;
    std::vector<StorageCategory> categories;
    std::vector<StorageLargest> largest;
    std::vector<StorageDuplicate> duplicates;
};
struct HardwareResult {
    bool available=false,memoryKnown=false,diskKnown=false,batteryKnown=false,batteryPresent=false,batteryCharging=false,diskHealthKnown=false;
    std::int64_t memoryTotal=0,memoryAvailable=0,diskTotal=0,diskFree=0;
    int memoryLoad=0,batteryPercent=-1;
    std::string diskRoot,powerSource;
};
struct Snapshot {
    bool connected=false,ready=false,busy=false,admin=false;
    // An interrupted/lost stream during an operation does not prove success.
    bool outcomeUnknown=false;
    std::uint64_t revision=0;
    std::string lastEvent,pendingAction,errorMessage,errorCode;
    Progress progress;
    std::vector<Progress> progressLog;
    Result result;
    std::vector<StartupItem> startupItems;
    bool startupAvailable=false;
    std::vector<std::string> warnings;
    std::int64_t itemsOmitted=0,warningsOmitted=0;
    std::vector<CatalogItem> catalogItems;
    bool catalogAvailable=false;
    ExportResult exportResult;
    StorageResult storageResult;
    HardwareResult hardwareResult;
};

namespace detail {
struct Value {
    enum Kind { Null,Bool,Number,String,Array,Object } kind=Null;
    bool b=false,integer=false;
    std::int64_t n=0;
    std::string s;
    std::vector<Value> a;
    std::map<std::string,Value,std::less<>> o;
    const Value* field(std::string_view k) const {
        auto it=o.find(k); return it==o.end()?nullptr:&it->second;
    }
};
[[noreturn]] inline void invalid() { throw std::runtime_error("Invalid worker JSON"); }

class Parser {
    std::string_view src_;
    std::size_t p_=0,nodes_=0;
    bool more() const { return p_<src_.size(); }
    char peek() const { return more()?src_[p_]:'\0'; }
    char take(){ if(!more()) invalid(); return src_[p_++]; }
    void ws(){while(more()&&(peek()==' '||peek()=='\t'||peek()=='\r'||peek()=='\n'))++p_;}
    void literal(std::string_view x){if(src_.substr(p_,x.size())!=x)invalid();p_+=x.size();}
    static unsigned hex(char c){
        if(c>='0'&&c<='9')return static_cast<unsigned>(c-'0');
        if(c>='a'&&c<='f')return static_cast<unsigned>(c-'a'+10);
        if(c>='A'&&c<='F')return static_cast<unsigned>(c-'A'+10);
        invalid();
    }
    unsigned codeUnit(){ unsigned u=0;for(int i=0;i<4;++i)u=u*16+hex(take());return u; }
    static void utf8(std::string& out,unsigned u){
        if(u<=0x7f)out.push_back(static_cast<char>(u));
        else if(u<=0x7ff) {out.push_back(static_cast<char>(0xc0|(u>>6)));out.push_back(static_cast<char>(0x80|(u&63)));}
        else if(u<=0xffff) {out.push_back(static_cast<char>(0xe0|(u>>12)));out.push_back(static_cast<char>(0x80|((u>>6)&63)));out.push_back(static_cast<char>(0x80|(u&63)));}
        else if(u<=0x10ffff) {out.push_back(static_cast<char>(0xf0|(u>>18)));out.push_back(static_cast<char>(0x80|((u>>12)&63)));out.push_back(static_cast<char>(0x80|((u>>6)&63)));out.push_back(static_cast<char>(0x80|(u&63)));}
        else invalid();
    }
    std::string string(){
        if(take()!='"')invalid();
        std::string out;
        while(more()){
            char c=take();
            if(c=='"')return out;
            if(static_cast<unsigned char>(c)<0x20)invalid();
            if(c!='\\'){out.push_back(c);continue;}
            switch(take()){
                case '"':out.push_back('"');break;
                case '\\':out.push_back('\\');break;
                case '/':out.push_back('/');break;
                case 'b':out.push_back('\b');break;
                case 'f':out.push_back('\f');break;
                case 'n':out.push_back('\n');break;
                case 'r':out.push_back('\r');break;
                case 't':out.push_back('\t');break;
                case 'u':{
                    unsigned u=codeUnit();
                    if(u>=0xd800&&u<=0xdbff){
                        if(take()!='\\'||take()!='u')invalid();
                        unsigned low=codeUnit();if(low<0xdc00||low>0xdfff)invalid();
                        u=0x10000+((u-0xd800)<<10)+(low-0xdc00);
                    }else if(u>=0xdc00&&u<=0xdfff)invalid();
                    utf8(out,u);break;
                }
                default:invalid();
            }
        }
        invalid();
    }
    static bool digit(char c){return c>='0'&&c<='9';}
    Value number(){
        std::size_t first=p_;
        if(peek()=='-')++p_;
        if(peek()=='0')++p_;
        else{if(peek()<'1'||peek()>'9')invalid();while(digit(peek()))++p_;}
        bool whole=true;
        if(peek()=='.'){whole=false;++p_;if(!digit(peek()))invalid();while(digit(peek()))++p_;}
        if(peek()=='e'||peek()=='E'){whole=false;++p_;if(peek()=='+'||peek()=='-')++p_;if(!digit(peek()))invalid();while(digit(peek()))++p_;}
        Value v;v.kind=Value::Number;
        if(whole){
            auto r=std::from_chars(src_.data()+first,src_.data()+p_,v.n);
            v.integer=r.ec==std::errc{}&&r.ptr==src_.data()+p_;
        }
        return v;
    }
    Value value(unsigned depth){
        ws();if(depth>32||++nodes_>131072)invalid();
        Value v;
        switch(peek()){
            case 'n':literal("null");return v;
            case 't':literal("true");v.kind=Value::Bool;v.b=true;return v;
            case 'f':literal("false");v.kind=Value::Bool;return v;
            case '"':v.kind=Value::String;v.s=string();return v;
            case '[':{
                ++p_;v.kind=Value::Array;ws();
                if(peek()==']'){++p_;return v;}
                for(;;){v.a.push_back(value(depth+1));ws();char c=take();if(c==']')return v;if(c!=',')invalid();ws();}
            }
            case '{':{
                ++p_;v.kind=Value::Object;ws();
                if(peek()=='}'){++p_;return v;}
                for(;;){
                    if(peek()!='"')invalid();auto k=string();ws();if(take()!=':')invalid();
                    auto x=value(depth+1);
                    if(!v.o.emplace(std::move(k),std::move(x)).second)invalid();
                    ws();char c=take();if(c=='}')return v;if(c!=',')invalid();ws();
                }
            }
            default:if(peek()=='-'||digit(peek()))return number();invalid();
        }
    }
public:
    explicit Parser(std::string_view s):src_(s){}
    Value parse(){if(src_.size()>eventLimit)invalid();auto v=value(0);ws();if(more())invalid();return v;}
};
inline std::string quote(std::string_view s) {
    static constexpr char hex[]="0123456789abcdef";
    std::string out="\"";out.reserve(s.size()+2);
    for(unsigned char c:s){
        switch(c){
            case '"':out+="\\\"";break;
            case '\\':out+="\\\\";break;
            case '\b':out+="\\b";break;
            case '\f':out+="\\f";break;
            case '\n':out+="\\n";break;
            case '\r':out+="\\r";break;
            case '\t':out+="\\t";break;
            default:if(c<0x20){out+="\\u00";out.push_back(hex[c>>4]);out.push_back(hex[c&15]);}else out.push_back(static_cast<char>(c));break;
        }
    }
    out+='"';return out;
}
inline std::string str(const Value& v,std::string_view k,bool required=false){
    const auto* p=v.field(k);if(!p){if(required)invalid();return {};}
    if(p->kind!=Value::String)invalid();return p->s;
}
inline bool boolean(const Value& v,std::string_view k,bool required=false){
    const auto* p=v.field(k);if(!p){if(required)invalid();return false;}
    if(p->kind!=Value::Bool)invalid();return p->b;
}
inline std::int64_t integer(const Value& v,std::string_view k,std::int64_t fallback=0){
    const auto* p=v.field(k);if(!p)return fallback;
    if(p->kind!=Value::Number||!p->integer)invalid();return p->n;
}
inline int limitedInt(const Value& v,std::string_view k,int low,int high,int fallback=0){
    auto n=integer(v,k,fallback);if(n<low||n>high)invalid();return static_cast<int>(n);
}
inline std::int64_t nonnegative(const Value& v,std::string_view k){auto n=integer(v,k);if(n<0)invalid();return n;}
inline const std::vector<Value>& array(const Value& v,std::string_view k,bool required=false){
    static const std::vector<Value> empty;
    const auto* p=v.field(k);
    if(!p){if(required)invalid();return empty;}
    // Go nil slices may encode as null. Treat them as empty, not a failure.
    if(p->kind==Value::Null)return empty;
    if(p->kind!=Value::Array)invalid();return p->a;
}
inline void object(const Value& v){if(v.kind!=Value::Object)invalid();}
inline bool language(std::string_view l){return l=="pt"||l=="en";}
inline bool validId(std::string_view id){
    for(int i=1;i<=19;++i)if(id==std::to_string(i))return true;return false;
}
inline std::string pathUtf8(const std::filesystem::path& p){
    const auto u=p.u8string();return std::string(u.begin(),u.end());
}

// Pure protocol reducer; no I/O, no native UI. It rejects malformed or
// out-of-sequence events. An error from the worker is a terminal response,
// but a malformed/closed transport is not proof an operation completed.
inline void apply(Snapshot& state,const Value& v){
    object(v);
    auto event=str(v,"event",true);
    if(event=="ready"){
        if(state.ready||integer(v,"protocol",-1)!=1)invalid();
        state.admin=boolean(v,"admin",true);
        state.connected=true;state.ready=true;
    }else{
        if(!state.ready&&event!="bye")invalid();
        if(event=="progress"){
            if((state.pendingAction!="run"&&state.pendingAction!="preview"&&state.pendingAction!="storage")||!state.busy)invalid();
            Progress next;
            next.step=limitedInt(v,"step",0,100000);
            next.total=limitedInt(v,"total",0,100000);
            next.percent=limitedInt(v,"percent",-1,100,-1);
            next.label=str(v,"label",true);
            if(next.label.size()>8192)invalid();
            const auto distinct=state.progressLog.empty()||
                state.progressLog.back().step!=next.step||state.progressLog.back().total!=next.total||
                state.progressLog.back().percent!=next.percent||state.progressLog.back().label!=next.label;
            if(distinct){
                if(state.progressLog.size()>=100)state.progressLog.erase(state.progressLog.begin());
                state.progressLog.push_back(next);
            }
            state.progress=std::move(next);
        }else if(event=="result"){
            if((state.pendingAction!="run"&&state.pendingAction!="preview")||!state.busy)invalid();
            Result r;r.available=true;r.title=str(v,"title",true);r.status=str(v,"status",true);
            r.lang=str(v,"lang");r.started=str(v,"started");r.durationMS=nonnegative(v,"durationMS");
            r.rowsOmitted=nonnegative(v,"rowsOmitted");
            r.bytesFreed=integer(v,"bytesFreed",-1);if(r.bytesFreed < -1)invalid();
            for(const auto& item:array(v,"rows",true)){
                object(item);r.rows.push_back({str(item,"label",true),str(item,"value",true)});
            }
            state.result=std::move(r);state.busy=false;state.pendingAction.clear();state.outcomeUnknown=false;
        }else if(event=="startup"){
            if(state.pendingAction!="startup"||!state.busy)invalid();
            std::vector<StartupItem> out;std::vector<std::string> warnings;
            for(const auto& item:array(v,"items",true)){
                object(item);out.push_back({str(item,"id",true),str(item,"name",true),str(item,"detail"),boolean(item,"canDisable")});
            }
            for(const auto& item:array(v,"warnings")){
                if(item.kind!=Value::String)invalid();warnings.push_back(item.s);
            }
            state.startupItems=std::move(out);state.warnings=std::move(warnings);
            state.itemsOmitted=nonnegative(v,"itemsOmitted");state.warningsOmitted=nonnegative(v,"warningsOmitted");state.startupAvailable=true;
            state.busy=false;state.pendingAction.clear();
        }else if(event=="catalog"){
            if(state.pendingAction!="catalog"||!state.busy)invalid();
            std::vector<CatalogItem> out;
            for(const auto& item:array(v,"items",true)){
                object(item);out.push_back({str(item,"id",true),str(item,"category"),str(item,"title",true),str(item,"detail"),boolean(item,"needsAdmin"),boolean(item,"mutates"),boolean(item,"guided")});
            }
            state.catalogItems=std::move(out);state.catalogAvailable=true;state.busy=false;state.pendingAction.clear();
        }else if(event=="export"){
            if(state.pendingAction!="export"||!state.busy)invalid();
            state.exportResult={true,boolean(v,"ok",true),str(v,"path"),str(v,"error")};
            state.busy=false;state.pendingAction.clear();
        }else if(event=="storage"){
            if(state.pendingAction!="storage"||!state.busy)invalid();
            const auto* p=v.field("storage");if(!p)invalid();object(*p);
            StorageResult r;r.available=true;r.root=str(*p,"root",true);r.reason=str(*p,"reason");
            r.partial=boolean(*p,"partial");r.scannedFiles=nonnegative(*p,"scannedFiles");r.scannedBytes=nonnegative(*p,"scannedBytes");
            r.skipped=nonnegative(*p,"skipped");r.duplicateGroups=nonnegative(*p,"duplicateGroups");r.hashedBytes=nonnegative(*p,"hashedBytes");
            for(const auto& item:array(*p,"categories")){
                object(item);r.categories.push_back({str(item,"name",true),nonnegative(item,"bytes"),nonnegative(item,"count")});
            }
            for(const auto& item:array(*p,"largest")){
                object(item);r.largest.push_back({str(item,"path",true),nonnegative(item,"bytes")});
            }
            for(const auto& item:array(*p,"duplicates")){
                object(item);StorageDuplicate group;group.bytes=nonnegative(item,"bytes");
                for(const auto& f:array(item,"files",true)){if(f.kind!=Value::String)invalid();group.files.push_back(f.s);}
                r.duplicates.push_back(std::move(group));
            }
            state.storageResult=std::move(r);state.busy=false;state.pendingAction.clear();
        }else if(event=="hardware"){
            if(state.pendingAction!="hardware"||!state.busy)invalid();
            const auto* p=v.field("hardware");if(!p)invalid();object(*p);
            HardwareResult r;r.available=true;
            r.memoryKnown=boolean(*p,"memoryKnown");r.memoryTotal=nonnegative(*p,"memoryTotal");
            r.memoryAvailable=nonnegative(*p,"memoryAvailable");r.memoryLoad=limitedInt(*p,"memoryLoad",-1,100);
            r.diskKnown=boolean(*p,"diskKnown");r.diskRoot=str(*p,"diskRoot");
            r.diskTotal=nonnegative(*p,"diskTotal");r.diskFree=nonnegative(*p,"diskFree");
            r.batteryKnown=boolean(*p,"batteryKnown");r.batteryPresent=boolean(*p,"batteryPresent");
            r.batteryPercent=limitedInt(*p,"batteryPercent",-1,100,-1);r.batteryCharging=boolean(*p,"batteryCharging");
            r.powerSource=str(*p,"powerSource");r.diskHealthKnown=boolean(*p,"diskHealthKnown");
            state.hardwareResult=std::move(r);state.busy=false;state.pendingAction.clear();
        }else if(event=="error"){
            state.errorMessage=str(v,"message",true);state.errorCode=str(v,"code");
            state.busy=false;state.pendingAction.clear();
        }else if(event=="bye"){
            if(state.busy)invalid();
            state.ready=false;
        }else invalid();
    }
    state.lastEvent=event;++state.revision;
}
} // namespace detail

#ifdef _WIN32
namespace detail {
class Handle {
    HANDLE h_=nullptr;
public:
    Handle()=default;
    explicit Handle(HANDLE h):h_(h){}
    ~Handle(){reset();}
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
    Handle(Handle&& x) noexcept:h_(x.release()){}
    Handle& operator=(Handle&& x) noexcept{if(this!=&x)reset(x.release());return *this;}
    bool valid() const{return h_&&h_!=INVALID_HANDLE_VALUE;}
    HANDLE get()const{return h_;}
    HANDLE release(){auto h=h_;h_=nullptr;return h;}
    void reset(HANDLE h=nullptr){if(valid())CloseHandle(h_);h_=h;}
};
struct Pipes {Handle inParent,outParent,process;};
inline bool makeWorker(const std::filesystem::path& absolute,Pipes& out){
    if(!absolute.is_absolute()||absolute.filename()!=L"SpeedDisc-GUI.exe")return false;
    auto path=absolute.wstring();
    if(path.find(L'"')!=std::wstring::npos||path.find(L'\0')!=std::wstring::npos)return false;
    std::error_code ec;if(!std::filesystem::is_regular_file(absolute,ec)||ec)return false;
    SECURITY_ATTRIBUTES sa{};sa.nLength=sizeof(sa);sa.bInheritHandle=TRUE;
    HANDLE a=nullptr,b=nullptr,c=nullptr,d=nullptr;
    if(!CreatePipe(&a,&b,&sa,static_cast<DWORD>(requestLimit)))return false;
    Handle childIn(a),parentIn(b);
    if(!SetHandleInformation(parentIn.get(),HANDLE_FLAG_INHERIT,0))return false;
    if(!CreatePipe(&c,&d,&sa,65536))return false;
    Handle parentOut(c),childOut(d);
    if(!SetHandleInformation(parentOut.get(),HANDLE_FLAG_INHERIT,0))return false;
    Handle childErr(CreateFileW(L"NUL",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));
    if(!childErr.valid())return false;
    SIZE_T bytes=0;
    (void)InitializeProcThreadAttributeList(nullptr,1,0,&bytes);
    if(!bytes)return false;
    // HeapAlloc guarantees alignment for Win32's opaque attribute list.
    auto attrs=static_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(HeapAlloc(GetProcessHeap(),0,bytes));
    if(!attrs)return false;
    struct AttributeGuard{
        LPPROC_THREAD_ATTRIBUTE_LIST list;bool valid=false;
        ~AttributeGuard(){if(valid)DeleteProcThreadAttributeList(list);HeapFree(GetProcessHeap(),0,list);}
    } guard{attrs};
    if(!InitializeProcThreadAttributeList(attrs,1,0,&bytes))return false;
    guard.valid=true;
    HANDLE inherited[]={childIn.get(),childOut.get(),childErr.get()};
    if(!UpdateProcThreadAttribute(attrs,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,inherited,sizeof(inherited),nullptr,nullptr))return false;
    STARTUPINFOEXW si{};si.StartupInfo.cb=sizeof(si);
    si.StartupInfo.dwFlags=STARTF_USESTDHANDLES|STARTF_USESHOWWINDOW;
    si.StartupInfo.wShowWindow=SW_HIDE;
    si.StartupInfo.hStdInput=childIn.get();si.StartupInfo.hStdOutput=childOut.get();si.StartupInfo.hStdError=childErr.get();
    si.lpAttributeList=attrs;
    PROCESS_INFORMATION pi{};
    std::wstring args=L"\""+path+L"\" --focus-worker";
    const auto workdir=absolute.parent_path().wstring();
    // Same token as Focus, fixed executable/argument, explicit inherited
    // stdin/stdout/NUL only. Never use a shell or request elevation.
    if(!CreateProcessW(path.c_str(),args.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW|EXTENDED_STARTUPINFO_PRESENT,nullptr,workdir.c_str(),&si.StartupInfo,&pi))return false;
    Handle thread(pi.hThread);
    out.process.reset(pi.hProcess);
    out.inParent=std::move(parentIn);out.outParent=std::move(parentOut);
    return true;
}
} // namespace detail
#endif

class Client {
    mutable std::mutex mu_;
    std::condition_variable cv_;
    Snapshot state_;
    bool closing_=false,stopWriter_=false;
    std::string pending_;
    std::thread writer_,reader_;
#ifdef _WIN32
    detail::Handle process_;
#endif
    void failure_locked(std::string reason){
        if(state_.busy&&state_.pendingAction=="run")state_.outcomeUnknown=true;
        state_.connected=false;state_.ready=false;
        state_.errorMessage=std::move(reason);state_.errorCode="transport";
        state_.lastEvent="error";++state_.revision;
        closing_=true;stopWriter_=true;pending_.clear();cv_.notify_one();
    }
    bool queue(std::string action,std::string request){
        if(request.size()+1>=requestLimit)return false;
        request+='\n';
        std::lock_guard lock(mu_);
        if(!state_.connected||!state_.ready||state_.busy||closing_||!pending_.empty())return false;
        state_.errorMessage.clear();state_.errorCode.clear();state_.outcomeUnknown=false;
        state_.pendingAction=std::move(action);state_.busy=true;
        if(state_.pendingAction=="run"||state_.pendingAction=="preview"){
            state_.progress={};state_.progressLog.clear();state_.result={};state_.exportResult={};
        }else if(state_.pendingAction=="startup"){
            state_.startupAvailable=false;state_.startupItems.clear();state_.warnings.clear();state_.itemsOmitted=0;state_.warningsOmitted=0;
        }else if(state_.pendingAction=="catalog"){
            state_.catalogAvailable=false;state_.catalogItems.clear();
        }else if(state_.pendingAction=="export")state_.exportResult={};
        else if(state_.pendingAction=="storage"){state_.progress={};state_.progressLog.clear();state_.storageResult={};}
        else if(state_.pendingAction=="hardware")state_.hardwareResult={};
        pending_=std::move(request);++state_.revision;cv_.notify_one();return true;
    }
#ifdef _WIN32
    void write_loop(detail::Handle input) noexcept{
        try{
            for(;;){
                std::string request;
                {
                    std::unique_lock lock(mu_);
                    cv_.wait(lock,[&]{return stopWriter_||!pending_.empty();});
                    if(pending_.empty()&&stopWriter_)break;
                    request.swap(pending_);
                }
                std::size_t at=0;
                while(at<request.size()){
                    DWORD n=0;
                    if(!WriteFile(input.get(),request.data()+at,static_cast<DWORD>(request.size()-at),&n,nullptr)||!n){
                        std::lock_guard lock(mu_);failure_locked("Unable to write to the SpeedDisc worker.");return;
                    }
                    at+=n;
                }
            }
        }catch(...){
            std::lock_guard lock(mu_);failure_locked("SpeedDisc worker input error.");
        }
        // EOF after final request. Never terminate the child.
    }
    void read_loop(detail::Handle output,HANDLE process) noexcept{
        bool broken=false;
        try{
            std::array<char,8192> buffer{};
            std::string line;line.reserve(8192);
            DWORD n=0;
            while(ReadFile(output.get(),buffer.data(),static_cast<DWORD>(buffer.size()),&n,nullptr)&&n){
                for(DWORD i=0;i<n;++i){
                    if(broken)continue; // Drain remaining bytes without trusting them.
                    char c=buffer[i];
                    if(c=='\n'){
                        if(!line.empty()&&line.back()=='\r')line.pop_back();
                        if(line.empty())continue;
                        try{
                            auto v=detail::Parser(line).parse();
                            std::lock_guard lock(mu_);
                            detail::apply(state_,v);
                        }catch(...){
                            std::lock_guard lock(mu_);failure_locked("Invalid response from the SpeedDisc worker.");broken=true;
                        }
                        line.clear();
                    }else if(line.size()>=eventLimit){
                        std::lock_guard lock(mu_);failure_locked("SpeedDisc worker response exceeded its size limit.");broken=true;line.clear();
                    }else line.push_back(c);
                }
            }
            if(!line.empty()&&!broken){
                std::lock_guard lock(mu_);failure_locked("Incomplete response from the SpeedDisc worker.");broken=true;
            }
        }catch(...){
            std::lock_guard lock(mu_);failure_locked("SpeedDisc worker output error.");broken=true;
        }
        {
            std::lock_guard lock(mu_);
            if(state_.busy||(!closing_&&state_.lastEvent!="bye"))failure_locked(state_.errorMessage.empty()?"SpeedDisc worker disconnected.":state_.errorMessage);
            state_.connected=false;state_.ready=false;stopWriter_=true;closing_=true;
            ++state_.revision;cv_.notify_one();
        }
        // Wait for the child to exit before marking the session idle.
        // This does NOT kill it, even after a broken connection.
        if(process)WaitForSingleObject(process,INFINITE);
        {
            std::lock_guard lock(mu_);
            state_.busy=false;state_.pendingAction.clear();++state_.revision;
        }
    }
#endif
    // Used on destruction or before reusing an exited session. Closing
    // stdin lets the sequential worker finish any accepted operation safely.
    void join_session() noexcept{
        {
            std::lock_guard lock(mu_);closing_=true;stopWriter_=true;cv_.notify_one();
        }
        if(writer_.joinable())writer_.join();
        if(reader_.joinable())reader_.join();
#ifdef _WIN32
        process_.reset();
#endif
    }
public:
    Client()=default;
    Client(const Client&)=delete;
    Client& operator=(const Client&)=delete;
    ~Client(){join_session();} // Parent should block app closure while busy.
    Snapshot snapshot() const {std::lock_guard lock(mu_);return state_;}
    std::uint64_t revision() const {std::lock_guard lock(mu_);return state_.revision;}

    bool start(const std::filesystem::path& executable){
#ifdef _WIN32
        // Do not create another worker while the prior worker still exists.
        if(process_.valid()&&WaitForSingleObject(process_.get(),0)!=WAIT_OBJECT_0)return false;
        join_session();
        detail::Pipes pipes;
        std::error_code ec;
        auto p=std::filesystem::absolute(executable,ec);
        bool created=false;
        try{created=!ec&&detail::makeWorker(p,pipes);}catch(...){created=false;}
        {
            std::lock_guard lock(mu_);
            const auto rev=state_.revision+1;state_={};state_.revision=rev;
            closing_=false;stopWriter_=false;pending_.clear();
            if(!created){failure_locked("Could not start the SpeedDisc worker.");return false;}
            state_.connected=true;
        }
        process_=std::move(pipes.process);
        try{
            // The native process handle stays alive until both threads join.
            reader_=std::thread([this,output=std::move(pipes.outParent),p=process_.get()]()mutable{read_loop(std::move(output),p);});
            writer_=std::thread([this,input=std::move(pipes.inParent)]()mutable{write_loop(std::move(input));});
        }catch(...){
            // No request has been sent. EOF is safe; close handles and allow
            // the worker to exit naturally. Never kill a process.
            pipes.inParent.reset();pipes.outParent.reset();
            {
                std::lock_guard lock(mu_);failure_locked("Could not create SpeedDisc worker threads.");
            }
            join_session();return false;
        }
        return true;
#else
        (void)executable;std::lock_guard lock(mu_);
        failure_locked("SpeedDisc worker is available only on Windows.");return false;
#endif
    }
    bool catalog(std::string_view lang){
        if(!detail::language(lang))return false;
        return queue("catalog","{\"action\":\"catalog\",\"lang\":"+detail::quote(lang)+"}");
    }
    bool preview(int id,std::string_view lang){
        if(!detail::language(lang))return false;
        return queue("preview","{\"action\":\"preview\",\"id\":"+detail::quote(std::to_string(id))+",\"lang\":"+detail::quote(lang)+"}");
    }
    bool startup(std::string_view lang){
        if(!detail::language(lang))return false;
        return queue("startup","{\"action\":\"startup\",\"lang\":"+detail::quote(lang)+"}");
    }
    bool run(std::string_view id,std::string_view lang,bool confirmed,bool winsock=false,const std::vector<std::string>& startupIDs={}){
        if(!detail::validId(id)||!detail::language(lang)||startupIDs.size()>256)return false;
        if(winsock&&id!="19")return false;
        if(!startupIDs.empty()&&(id!="14"||!confirmed))return false;
        std::string s="{\"action\":\"run\",\"id\":"+detail::quote(id)+",\"lang\":"+detail::quote(lang)
            +",\"confirmed\":"+(confirmed?"true":"false")+",\"winsock\":"+(winsock?"true":"false")+",\"startupIDs\":[";
        for(std::size_t i=0;i<startupIDs.size();++i){
            if(startupIDs[i].empty()||startupIDs[i].size()>1024)return false;
            if(i)s+=',';s+=detail::quote(startupIDs[i]);
            if(s.size()>=requestLimit)return false;
        }
        s+="]}";return queue("run",std::move(s));
    }
    bool run(int id,std::string_view lang,bool confirmed,bool winsock=false,const std::vector<std::string>& startupIDs={}){
        return run(std::to_string(id),lang,confirmed,winsock,startupIDs);
    }
    bool export_report(std::string_view format,const std::filesystem::path& path){
        if((format!="txt"&&format!="pdf")||!path.is_absolute())return false;
        // No local file write here. The worker's exclusive-create export
        // is authoritative; this path came from a user-selected save dialog.
        try{return queue("export","{\"action\":\"export\",\"format\":"+detail::quote(format)+",\"path\":"+detail::quote(detail::pathUtf8(path))+"}");}catch(...){return false;}
    }
    bool storage(const std::filesystem::path& path,std::string_view lang){
        if(!path.is_absolute()||!detail::language(lang))return false;
        try{return queue("storage","{\"action\":\"storage\",\"path\":"+detail::quote(detail::pathUtf8(path))+",\"lang\":"+detail::quote(lang)+"}");}
        catch(...){return false;}
    }
    bool hardware(std::string_view lang){
        if(!detail::language(lang))return false;
        return queue("hardware","{\"action\":\"hardware\",\"lang\":"+detail::quote(lang)+"}");
    }
    bool close_when_idle(){
        std::lock_guard lock(mu_);
        if(state_.busy)return false;
        if(closing_)return true;
        closing_=true;stopWriter_=true;
        if(state_.connected&&state_.ready&&pending_.empty())pending_="{\"action\":\"quit\"}\n";
        cv_.notify_one();return true; // Nonblocking; destructor joins.
    }
};
} // namespace focus_worker
