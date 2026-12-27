// Quick Entry 0.1.8, LMB Native and Tequila Native. Adapted from Zlizz3R's Faster Startup 1.1.0
// (MIT, see LICENSE-upstream.txt). Windows hook library: MinHook 1.3.4.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <atomic>
#include <initializer_list>
#include <intrin.h>
#include <MinHook.h>

namespace {
using U = uint32_t;
using Byte = uint8_t;
struct Cmd { uint64_t *args, *result; int count, spare; };
using Command = void(*)(Cmd*);
using Account = void(*)(Byte*);
using Player = uint64_t(*)();
using Loading = bool(*)();
constexpr U sceneList=0x3c19150, createScene=0x4bf3120, timer=0x3e85810;
constexpr U account=0x27ed280, player=0x27ed730;
constexpr U loading=0x1f6a7c0, current=0x8002edc, manager=0xa9ecac8;
constexpr U proceed=0x3ccaf19b;
constexpr Byte cv[] = {0x52,0x53,0x44,0x53,0xba,0x12,0x69,0x2a,0x4f,0xeb,0x7f,0x42,
                       0x4c,0x4c,0x44,0x20,0x50,0x44,0x42,0x2e,1,0,0,0};
Byte* image;
bool tequila{};
Byte* tequilaModule{};
constexpr U setButton=0x439eeb0, crossReturn=0x20b727, menuReturn=0x20b7c3;
using SetButton=void(*)(Byte*,U,U);
SetButton setButtonOrig;
Command listOrig,createOrig,timerOrig;
Account accountOrig;
Player getPlayer;
Loading isLoading;
std::atomic<bool> cameraOn{}, accountOn{}, finished{};
std::atomic<ULONGLONG> deadline{};
HANDLE logFile=INVALID_HANDLE_VALUE;
void note(const char* msg) {
    if(logFile==INVALID_HANDLE_VALUE) return;
    char line[256];
    int n=sprintf_s(line,"[%llu] %s\r\n",GetTickCount64(),msg);
    DWORD written;
    if(n>0) WriteFile(logFile,line,static_cast<DWORD>(n),&written,nullptr);
}
template<class T> T get(const Byte* p) {
    T value;
    memcpy(&value,p,sizeof value);
    return value;
}
bool identity(Byte* base) {
    auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<0 || dos->e_lfanew>4096) return false;
    auto pe=reinterpret_cast<IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);
    auto& h=pe->OptionalHeader;
    if(pe->Signature!=IMAGE_NT_SIGNATURE || pe->FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64 ||
       h.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC) return false;
    // Tequila's classic-mod compatibility mode temporarily exposes the original image size.
    if(pe->FileHeader.NumberOfSections==12) {
        auto sec=IMAGE_FIRST_SECTION(pe);
        if((h.SizeOfImage!=0xb073000 && h.SizeOfImage!=0xb06d000) ||
           pe->FileHeader.TimeDateStamp!=0x6af783d4 ||
           pe->FileHeader.SizeOfOptionalHeader!=sizeof(IMAGE_OPTIONAL_HEADER64) ||
           sec[10].VirtualAddress!=0xb06d000 || memcmp(sec[10].Name,".pcdata",8) ||
           sec[11].VirtualAddress!=0xb072000 || memcmp(sec[11].Name,".pctext",8)) return false;
    } else if(h.SizeOfImage!=0xb545000 || pe->FileHeader.NumberOfSections!=15) return false;
    const auto& d=h.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
    if(d.Size!=sizeof(IMAGE_DEBUG_DIRECTORY) || d.VirtualAddress>h.SizeOfImage-d.Size) return false;
    auto debug=reinterpret_cast<IMAGE_DEBUG_DIRECTORY*>(base+d.VirtualAddress);
    return debug->Type==IMAGE_DEBUG_TYPE_CODEVIEW && debug->SizeOfData>=sizeof cv &&
           debug->AddressOfRawData<=h.SizeOfImage-sizeof cv &&
           !memcmp(base+debug->AddressOfRawData,cv,sizeof cv);
}
bool cameraMatches(Byte* b) {
    return !memcmp(b+sceneList,"\x56\x57\x48\x83\xec\x28\x83\x79\x10\x00\x48\x89\xce\x78\x34",15)
        && !memcmp(b+createScene,"\x56\x57\x53\x48\x83\xec\x40\x83\x79\x10\x00\x48\x89\xce\x78\x57",16)
        && !memcmp(b+timer,"\x56\x48\x83\xec\x20\x83\x79\x10\x00\x48\x89\xce\x78\x14",14)
        && !memcmp(b+loading,"\xe9\x0b\xbb\x01\x03",5)
        && !memcmp(b+0x4f862d0,"\x83\x3d\xf9\xdb\x4c\x02\x00\x0f\x95\xc0\xc3",11);
}
bool accountMatches(Byte* b) {
    return !memcmp(b+account,"\x56\x57\x55\x53\x48\x83\xec\x28\x80\xb9\x80\x00\x00\x00\x01",15)
        && !memcmp(b+player,"\x48\x83\xec\x28\xe8\x57\xad\xb9\xfd\x84\xc0\x74\x09",13);
}

// Only change the game's current GameInput sample. Never change historical
// readings, the underlying device, or keyboard state.
using ReadPad=bool(*)(void*,U*);
ReadPad readPadOrig;
struct PadLayout {U size,stamp,table,reader;};
constexpr PadLayout standard{0x55cd000,0x6b2fdc8b,0x18a90b8,0x289f00};
constexpr PadLayout dlc{0x5c4d000,0x6b2feefa,0x1d064d0,0xc40c20};
U padRva=0;
constexpr U currentSample=0x6aedaa, mergedSample=0x7a425b;
std::atomic<bool> usePad{},overviewSeen{};
std::atomic<ULONGLONG> pulseAt{};
std::atomic<bool> warmReady{};
std::atomic<ULONGLONG> pulseEnd{};
std::atomic<bool> observedCross{},observedMenu{},observedOther{};
#ifdef TEST_ENTRY
U testKey{};
bool windowKey(U key) {testKey=key;return true;}
#else
// Queue only to the foreground game window. Never send desktop-wide input.
bool windowKey(U key) {
    HWND hwnd=GetForegroundWindow();
    DWORD pid=0;
    GetWindowThreadProcessId(hwnd,&pid);
    if(!hwnd || pid!=GetCurrentProcessId() || GetWindow(hwnd,GW_OWNER) ||
       GetClassLongPtrW(hwnd,GCW_ATOM)==32770 || IsIconic(hwnd) ||
       (GetAsyncKeyState(key)&0x8000) || (GetAsyncKeyState(VK_MENU)&0x8000) ||
       (GetAsyncKeyState(VK_CONTROL)&0x8000) || (GetAsyncKeyState(VK_SHIFT)&0x8000))
        return false;
    LPARAM data=1|(MapVirtualKeyW(key,MAPVK_VK_TO_VSC)<<16);
    if(!PostMessageW(hwnd,WM_KEYDOWN,key,data)) return false;
    return PostMessageW(hwnd,WM_KEYUP,key,data|0xc0000000U)!=FALSE;
}
#endif
constexpr ULONGLONG spent=~0ULL;
bool currentCall(const void* caller) {
    return caller==image+currentSample || caller==image+mergedSample;
}
bool padMatches(Byte* runtime) {
    if(!runtime) {note("Pad: larp_runtime.dll not found by name.");return false;}
    __try {
        auto nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(runtime+get<U>(runtime+60));
        const auto& layout=nt->OptionalHeader.SizeOfImage==dlc.size ? dlc : standard;
        if(nt->Signature!=IMAGE_NT_SIGNATURE || nt->OptionalHeader.SizeOfImage!=layout.size ||
           nt->FileHeader.TimeDateStamp!=layout.stamp) {
            note("Pad: runtime header, size or build timestamp mismatch.");return false;
        }
        if(get<Byte*>(runtime+layout.table+22*8)!=runtime+layout.reader) {
            note("Pad: GameInput reader table entry mismatch.");return false;
        }
        constexpr Byte body[]={0x48,0x85,0xd2,0x0f,0x94,0xc0,0x0a,0x41,0x28,0x75,0x17,0xc5,0xf8,
            0x10,0x41,0x2c,0x4c,0x8b,0x41,0x3c,0x8b,0x49,0x44,0x89,0x4a,0x18,0x4c,0x89,0x42,
            0x10,0xc5,0xf8,0x11,0x02,0x34,0x01,0xc3};
        constexpr Byte dlcBody[]={0x48,0x85,0xd2,0x0f,0x94,0xc0,0x0a,0x41,0x28,0x75,0x15,0x0f,0x10,
            0x41,0x2c,0x4c,0x8b,0x41,0x3c,0x8b,0x49,0x44,0x89,0x4a,0x18,0x4c,0x89,0x42,
            0x10,0x0f,0x11,0x02,0x34,0x01,0xc3};
        const bool alt=layout.reader==dlc.reader;
        if(memcmp(runtime+layout.reader,alt?dlcBody:body,alt?sizeof dlcBody:sizeof body)) {
            note("Pad: reader code mismatch.");return false;
        }
        if(memcmp(image+currentSample-6,"\xff\x90\xb0\0\0\0\x84\xc0\x74\x16",10)) {
            note("Pad: current reading call mismatch.");return false;
        }
        if(memcmp(image+mergedSample-6,"\xff\x90\xb0\0\0\0\x84\xc0\x74\x53",10)) {
            note("Pad: merged reading call mismatch.");return false;
        }
        padRva=layout.reader;
        note(alt?"Pad: verified LMB-DLC reader.":"Pad: verified generic reader.");
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {note("Pad: unreadable runtime layout.");return false;}
}
bool tequilaMatches(Byte* rt) {
    if(!rt) return false;
    __try {
        auto nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(rt+get<U>(rt+60));
        if(nt->Signature!=IMAGE_NT_SIGNATURE || nt->OptionalHeader.SizeOfImage!=0x1c1c000 ||
           nt->FileHeader.TimeDateStamp!=0x6b3049e9) return false;
        return !memcmp(image+setButton,"\xb8\x01\x00\x00\x00\xc4\xe2\x69\xf7\xc0\x45\x85\xc0\x74\x10",15)
            && !memcmp(rt+crossReturn-21,"\xb0\xee\x39\x04\x41\x89\xf8\x41\x83\xe0\x04\x48\x89\xf1\xba\x06\0\0\0\xff\xd0",21)
            && !memcmp(rt+menuReturn-21,"\xb0\xee\x39\x04\x41\x89\xf8\x41\x83\xe0\x01\x48\x89\xf1\xba\x0b\0\0\0\xff\xd0",21);
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
Byte* findRuntime() {
    if(tequila) {
        auto rt=reinterpret_cast<Byte*>(GetModuleHandleW(L"tequila_native.dll"));
        return tequilaMatches(rt)?rt:nullptr;
    }
    auto named=reinterpret_cast<Byte*>(GetModuleHandleW(L"larp_runtime.dll"));
    if(padMatches(named)) return named;
    HMODULE modules[1024]{};
    DWORD bytes=0;
    if(!EnumProcessModules(GetCurrentProcess(),modules,sizeof modules,&bytes) || bytes>sizeof modules)
        return nullptr;
    for(size_t i=0;i<bytes/sizeof(HMODULE);++i) {
        MODULEINFO info{};
        auto candidate=reinterpret_cast<Byte*>(modules[i]);
        if(candidate==named || !GetModuleInformation(GetCurrentProcess(),modules[i],&info,sizeof info)
           || (info.SizeOfImage!=standard.size && info.SizeOfImage!=dlc.size)) continue;
        if(padMatches(candidate)) {
            note("Pad: matched verified runtime under an alternate name.");
            return candidate;
        }
    }
    return nullptr;
}
// Compare the actual UTC log line with this process's creation time. A marker
// left over from a previous launch must never start the pulse.
bool hasWarmMarker(const char* data,const char* earliest) {
    constexpr char marker[]="stage=\"blocking pipeline warm-up complete\"";
    for(auto p=strstr(data,marker);p;p=strstr(p+1,marker)) {
        auto line=p;
        while(line>data && line[-1]!='\n') --line;
        if(p-line>=20 && line[4]=='-' && line[10]=='T' && line[19]=='.'
           && strncmp(line,earliest,19)>=0) return true;
    }
    return false;
}
bool readWarmLog(const wchar_t* path,const char* earliest) {
    HANDLE h=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
        nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    char data[262145];
    if(GetFileSizeEx(h,&size) && size.QuadPart>262144) {
        size.QuadPart-=262144;
        SetFilePointerEx(h,size,nullptr,FILE_BEGIN);
    }
    DWORD got=0;
    bool ok=ReadFile(h,data,262144,&got,nullptr)!=FALSE;
    CloseHandle(h);
    data[got]=0;
    return ok && hasWarmMarker(data,earliest);
}
bool waitForWarmup() {
    FILETIME created{},exited{},kernel{},user{};
    SYSTEMTIME utc{};
    wchar_t file[1024]{};
    auto n=GetModuleFileNameW(nullptr,file,1024);
    if(!n || n>=990 || !GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user)
       || !FileTimeToSystemTime(&created,&utc)) return false;
    auto leaf=wcsrchr(file,L'\\');
    if(!leaf) return false;
    ++leaf;
    char earliest[32];
    sprintf_s(earliest,"%04u-%02u-%02uT%02u:%02u:%02u",utc.wYear,utc.wMonth,utc.wDay,
              utc.wHour,utc.wMinute,utc.wSecond);
    while(!finished && GetTickCount64()<deadline) {
        for(auto name:{L"larp-startup.log",L"logs\\play.log.err"}) {
            wcscpy_s(leaf,1024-(leaf-file),name);
            if(readWarmLog(file,earliest)) return true;
        }
        Sleep(150);
    }
    return false;
}
void samplePulse(U& buttons,ULONGLONG now,bool foreground) {
    auto start=pulseAt.load();
    if(!start || start==spent) return;
    if(buttons || !foreground || overviewSeen) {
        if(pulseAt.exchange(spent)!=spent)
            note(buttons?"Pad: real Cross input. Leaving startup manual.":
                !foreground?"Pad: game lost focus.":"Pad: overview already started.");
        return;
    }
    if(now<start) return;
    if(!pulseEnd && now<start+250) {
        ULONGLONG empty=0;
        pulseEnd.compare_exchange_strong(empty,now+120);
    }
    if(!pulseEnd || now>=pulseEnd) {
        if(pulseAt.exchange(spent)!=spent) note("Pad: pulse window closed.");
        return;
    }
    static std::atomic<bool> logged{};
    buttons|=4; // GameInputGamepadA, DualSense cross
    if(!logged.exchange(true)) note("Pad: applied Cross to current gamepad reading.");
}
// A single Menu press, scoped to the first overview after hands-free entry.
std::atomic<ULONGLONG> menuAt{},menuEnd{};
void menuSample(U& buttons,ULONGLONG now,bool foreground) {
    auto at=menuAt.load();
    if(!at || at==spent || now<at) return;
    if(!foreground || buttons || now-at>350) {
        if(menuAt.exchange(spent)!=spent && !menuEnd)
            note("Pause: skipped due to input, focus or delayed reading.");
        return;
    }
    ULONGLONG empty=0;
    if(menuEnd.compare_exchange_strong(empty,now+90))
        note("Pause: sent Menu on current gamepad reading.");
    if(now>=menuEnd) {menuAt=spent;return;}
    buttons|=1; // GameInputGamepadMenu (DualSense Options)
}
bool readPadHook(void* reading,U* state) {
    const bool ok=readPadOrig(reading,state);
    const auto at=pulseAt.load();
    const auto menu=menuAt.load();
    if(ok && state && ((at && at!=spent) || (menu && menu!=spent)) && currentCall(_ReturnAddress())) {
        DWORD pid=0;
        GetWindowThreadProcessId(GetForegroundWindow(),&pid);
        if(menu && menu!=spent) menuSample(*state,GetTickCount64(),pid==GetCurrentProcessId());
        else samplePulse(*state,GetTickCount64(),pid==GetCurrentProcessId());
    }
    return ok;
}
// Tequila 0.7.2 sends the joined controller state to the engine one button
// at a time. Only handle the two known calls from its update_pad routine.
bool tequilaButton(const void* caller,U number) {
    return (number==6 && caller==tequilaModule+crossReturn) ||
           (number==11 && caller==tequilaModule+menuReturn);
}
void buttonHook(Byte* pad,U number,U value) {
    auto caller=_ReturnAddress();
    if(number==6 || number==11) {
        if(tequilaButton(caller,number)) {
            auto& seen=number==6?observedCross:observedMenu;
            if(!seen.load() && !seen.exchange(true))
                note(number==6?"Pad: Tequila Cross callback observed.":"Pad: Tequila Menu callback observed.");
        } else if(!observedOther.load() && !observedOther.exchange(true)) {
            note("Pad: other button source observed; left untouched.");
        }
    }
    auto menu=menuAt.load();
    if(number==11 && menu && menu!=spent
       && tequilaButton(caller,number)) {
        DWORD pid=0;
        GetWindowThreadProcessId(GetForegroundWindow(),&pid);
        const bool front=pid==GetCurrentProcessId();
        menuSample(value,GetTickCount64(),front);
    }
    setButtonOrig(pad,number,value);
}
// Only script callbacks access scenes. No background polling of game memory.
struct Flight {
    U names[8]{};
    unsigned count{};
    ULONGLONG until{};
    void begin(ULONGLONG now) { count=0; until=now+90000; }
    void end() { until=0; count=0; }
    void record(U name) {
        if(!until || !name || count>=8) return;
        for(unsigned i=0;i<count;++i) if(names[i]==name) return;
        names[count++]=name;
    }
    bool shorten(Byte* scene) const {
        if(!scene || !until) return false;
        U name=get<U>(scene+0x5c);
        float seconds=get<float>(scene+0x480);
        if(!(seconds>0.5f && seconds<60.0f)) return false;
        for(unsigned i=0;i<count;++i) if(name==names[i]) {
            constexpr float brief=0.001f;
            memcpy(scene+0x480,&brief,4);
            return true;
        }
        return false;
    }
} flight;
SRWLOCK flightLock=SRWLOCK_INIT;
std::atomic<bool> armed{};
Byte* lookup(Byte* m,U id) {
    if(!m || !id) return nullptr;
    U groups=get<U>(m+8);
    Byte* block=get<Byte*>(m+16);
    if(!block || groups>4096) return nullptr;
    for(U i=0;i<groups;++i,block+=0x110) {
        for(int k=0;k<16;++k)
            if(block[k]<128 && get<U>(block+16+16*k)==id)
                return get<Byte*>(block+24+16*k);
    }
    return nullptr;
}
constexpr U cutscene=0x4bf56c0,dead=0x4bd0030,ped=0x4504480,streaming=0x445fa10,
    pauseFlags=0x3e86be0,pendingLoad=0x4461d70,fadedIn=0x3cd48c0;
bool readinessMatches() {
    struct Check {U offset;uint64_t head,tag;};
    const Check checks[]={
        {cutscene,0x798328ec83485756ULL,0x894805edee0a3d8dULL},
        {dead,0x798338ec83485756ULL,0x894805f0449a3d8dULL},
        {ped,tequila?0x8330ec8348535756ULL:0x8330ec06bf34dbe9ULL,0x48065d00493d8d48ULL},
        {streaming,0x798328ec83485756ULL,0x894806674aba3d8dULL},
        {pauseFlags,0x798328ec83485756ULL,0x894806c4d8ea3d8dULL},
        {pendingLoad,0x798328ec83485756ULL,0x89480667275a3d8dULL},
        {fadedIn,0x798328ec83485756ULL,0x894806dffc0a3d8dULL}};
    for(auto c:checks) if(get<uint64_t>(image+c.offset)!=c.head ||
        get<uint64_t>(image+c.offset+16)!=c.tag) return false;
    return true;
}
// Only called from the script timer callback, never from the input thread.
uint64_t query(U offset,uint64_t* out=nullptr) {
    alignas(16) uint64_t args[32]{},result[16]{};
    if(offset==dead) {args[0]=out[0];args[1]=out[1];args[2]=1;}
    Cmd ctx{args,result,offset==dead?3:0,4};
    reinterpret_cast<Command>(image+offset)(&ctx);
    if(offset==ped) {out[0]=result[0];out[1]=result[1];}
    return result[0];
}
enum class Play { Loading, Waiting, Ready, Cancel };
Play playState() {
    if(isLoading() || get<U>(image+0x78cb670) || query(pendingLoad)) return Play::Loading;
    if(query(cutscene)) return Play::Cancel;
    if(query(streaming) || !query(fadedIn)) return Play::Waiting;
    if(query(pauseFlags)) return Play::Cancel;
    uint64_t id[2]{};
    query(ped,id);
    if(!id[0] && !id[1]) return Play::Waiting;
    return query(dead,id)?Play::Cancel:Play::Ready;
}
struct AutoPause {
    bool enabled{},first{},leftLoad{},nativeStart{};
    ULONGLONG until{},next{},ready{};
    void begin(bool initial,ULONGLONG now,ULONGLONG cross) {
        first=enabled && initial && (nativeStart ? now<deadline : (cross && now<cross+90000));
        if(until) {until=0;note("Pause: cancelled on new overview.");}
    }
    void shortened(ULONGLONG now) {
        if(!first) return;
        first=false;until=now+20000;next=now+100;
        note("Pause: waiting for initial load and fade to finish.");
    }
    void update(ULONGLONG now,Play state) {
        if(!until) return;
        if(now>=until || state==Play::Cancel || (leftLoad && state==Play::Loading)) {
            until=0;note("Pause: skipped due to timeout, interrupted load or unavailable gameplay.");return;
        }
        if(state!=Play::Loading) leftLoad=true;
        if(state!=Play::Ready || now>next+250) ready=0;
        next=now+75;
        if(state!=Play::Ready) return;
        if(!ready) ready=now;
        if(now-ready>=375) {
            until=0;
            if(nativeStart && !observedMenu) {
                note(windowKey(VK_ESCAPE)?"Pause: posted Esc to game window.":"Pause: skipped Esc, window or input unavailable.");
            } else {
                menuAt=now;note("Pause: gameplay ready. Requested one Menu press.");
            }
        }
    }
} autoPause;
std::atomic<bool> checkingPlay{};
enum class Event { List, Create, Tick };
void observe(Event event,Cmd* c) {
    if(!cameraOn || (event!=Event::List && !armed && !checkingPlay)) return;
    if(!TryAcquireSRWLockExclusive(&flightLock)) return;
    __try {
        ULONGLONG now=GetTickCount64();
        if(autoPause.until && event==Event::Tick && now>=autoPause.next) {
            __try {autoPause.update(now,now>=autoPause.until?Play::Cancel:playState());}
            __except(EXCEPTION_EXECUTE_HANDLER) {
                autoPause.until=0;note("Pause: readiness check failed. Skipping.");
            }
        }
        if(!isLoading() || (flight.until && now>=flight.until)) {
            if(flight.until) note("Loading ended or timed out without a camera match.");
            flight.end();
        } else if(event==Event::List && !flight.until) {
            autoPause.begin(!overviewSeen.exchange(true),now,pulseEnd.load());
            flight.begin(now);
            note("Loading overview requested.");
        } else if(event==Event::Create && c && c->count>0 && c->args) {
            flight.record(static_cast<U>(c->args[0]));
        } else if(event==Event::Tick && flight.count) {
            U id=get<U>(image+current);
            Byte* scene=lookup(get<Byte*>(image+manager),id);
            if(scene && get<U>(image+current)==id && flight.shorten(scene)) {
                note("Loading camera shortened.");
                autoPause.shortened(now);
                flight.end();
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        flight.end(); cameraOn=false;
        note("Camera disabled after an unexpected scene layout.");
    }
    armed=flight.until!=0;
    checkingPlay=autoPause.until!=0;
    ReleaseSRWLockExclusive(&flightLock);
}
void listHook(Cmd* c) { observe(Event::List,c); listOrig(c); }
void createHook(Cmd* c) { observe(Event::Create,c); createOrig(c); }
void timerHook(Cmd* c) { timerOrig(c); observe(Event::Tick,c); }

enum class WaitReason { Unseen, Missing, Hidden, Picker, Busy, SignIn, Warmup };
std::atomic<WaitReason> lastReason{WaitReason::Unseen};
void waiting(WaitReason reason,const char* msg) {
    if(lastReason.exchange(reason)!=reason) note(msg);
}
void expireAccount() {
    if(!finished.exchange(true)) note(lastReason==WaitReason::Unseen ?
        "Account timeout: no screen callback in 120 seconds." :
        "Account timeout after 120 seconds. Continue manually.");
}
void accountHook(Byte* s) {
    accountOrig(s);
    if(!accountOn) return;
    __try {
        if(finished) {
            const auto at=pulseAt.load();
            if(usePad && at && at!=spent && (!s || (s[0x80]&1) || !(s[0x48]&1) ||
               get<U>(s+0x18) || !getPlayer())) {
                pulseAt=spent;
                note("Account: prompt changed. Stopped Cross.");
            }
            return;
        }
        if(GetTickCount64()>=deadline) return expireAccount();
        if(!s) return waiting(WaitReason::Missing,"Account: no screen data.");
        if(s[0x80]&1) return waiting(WaitReason::Picker,"Account: waiting for picker to close.");
        if(!(s[0x48]&1)) return waiting(WaitReason::Hidden,"Account: waiting for visible prompt.");
        auto action=get<U>(s+0x18);
        if(action==proceed) {
            finished=true; note("Account: Continue already pending. No action taken."); return;
        }
        if(action) return waiting(WaitReason::Busy,"Account: another action pending. Will retry.");
        if(!getPlayer()) return waiting(WaitReason::SignIn,"Account: waiting for sign-in.");
        if(usePad && !warmReady) return waiting(WaitReason::Warmup,"Account: waiting for shader warm-up.");
        if(finished.exchange(true)) return;
        if(usePad) {
            if(!overviewSeen) {
                pulseAt=GetTickCount64();
                note("Pad: armed Cross on signed-in Player prompt.");
            }
            return;
        }
        memcpy(s+0x18,&proceed,4);
        note("Account: requested Continue for the already signed-in player.");
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        pulseAt=spent;finished=true; note("Account helper disabled. Continue manually.");
    }
}

bool queue(U offset,void* fn,void** original) {
    auto site=image+offset;
    return MH_CreateHook(site,fn,original)==MH_OK && MH_QueueEnableHook(site)==MH_OK;
}
bool configure(bool camera,bool login,Byte* runtime=nullptr) {
    const bool cam=camera && cameraMatches(image);
    const bool acc=login && accountMatches(image);
    if(camera && !cam) note("Camera checks failed. Leaving it unchanged.");
    if(login && !acc) note("Account checks failed. Continue manually.");
    if(!cam && !acc) return false;
    if(MH_Initialize()!=MH_OK) return false;
    isLoading=reinterpret_cast<Loading>(image+loading);
    getPlayer=reinterpret_cast<Player>(image+player);
    bool camReady=cam && queue(sceneList,(void*)listHook,(void**)&listOrig)
                      && queue(createScene,(void*)createHook,(void**)&createOrig)
                      && queue(timer,(void*)timerHook,(void**)&timerOrig);
    if(autoPause.nativeStart && runtime && tequila) {
        tequilaModule=runtime;
        if(!tequilaMatches(runtime) || !queue(setButton,(void*)buttonHook,(void**)&setButtonOrig)) {
            MH_Uninitialize();
            autoPause.nativeStart=false;
            autoPause.enabled=false;
            note("Tequila button helper unavailable. Retrying with camera only.");
            return configure(camera,false);
        }
    } else if(acc && runtime) {
        auto site=runtime+padRva;
        if(MH_CreateHook(site,(void*)readPadHook,(void**)&readPadOrig)!=MH_OK ||
           MH_QueueEnableHook(site)!=MH_OK) {
            MH_Uninitialize();
            note("Pad hook unavailable. Retrying with camera only.");
            return configure(camera,false);
        }
    }
    bool accReady=acc && queue(account,(void*)accountHook,(void**)&accountOrig);
    if((cam && !camReady) || (acc && !accReady)) {
        MH_Uninitialize();
        return false;
    }
    deadline=GetTickCount64()+120000;
    if(MH_ApplyQueued()!=MH_OK) {
        note("Hook activation failed. All helpers inactive.");
        return false;
    }
    usePad=accReady && runtime;
    cameraOn=camReady; accountOn=accReady;
    if(usePad) note("Pad: startup Cross enabled.");
    if(cameraOn) note("Camera skip ready.");
    if(accountOn) note("Account Continue ready.");
    return true;
}
#ifndef TEST_ENTRY
DWORD WINAPI start(void* mod) {
    wchar_t file[1024]{};
    auto n=GetModuleFileNameW(static_cast<HMODULE>(mod),file,1024);
    if(!n || n>=1000) return 0;
    auto leaf=wcsrchr(file,L'\\');
    if(!leaf) return 0;
    ++leaf;
    size_t space=1024-(leaf-file);
    wcscpy_s(leaf,space,L"QuickEntry.log");
    logFile=CreateFileW(file,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    note("Quick Entry 0.1.8.");
    image=reinterpret_cast<Byte*>(GetModuleHandleW(nullptr));
    if(!identity(image)) { note("Unsupported game layout. Inactive."); return 0; }
    tequila=get<WORD>(image+get<U>(image+60)+6)==12;
    if(tequila) {
        if(!tequilaMatches(reinterpret_cast<Byte*>(GetModuleHandleW(L"tequila_native.dll")))) {
            note("Unknown Tequila runtime or input layout. Inactive.");return 0;
        }
        note("Tequila Native 0.7.2 verified.");
    }
    wcscpy_s(leaf,space,L"QuickEntry.ini");
    auto setting=[&](const wchar_t* key,int value=1) {
        return GetPrivateProfileIntW(L"QuickEntry",key,value,file)==1;
    };
    HMODULE pin;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN|GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                            reinterpret_cast<LPCWSTR>(mod),&pin)) return 0;
    const bool nativeStart=tequila;
    bool login=!nativeStart && setting(L"ContinueAccount",0);
    if(nativeStart) note("Tequila handles startup. Account helper disabled.");
    Byte* runtime=nullptr;
    if(login && setting(L"SendCross",0)) {
        runtime=findRuntime();
        if(!runtime) {
            note("Pad: unsupported runtime or reading layout. Keeping manual Continue.");
            runtime=nullptr; login=false;
        }
    }
    if(setting(L"PauseAfterLoading",0)) {
        if(nativeStart) runtime=findRuntime();
        autoPause.enabled=runtime && setting(L"SkipCamera") && readinessMatches();
        autoPause.nativeStart=nativeStart && autoPause.enabled;
        note(autoPause.enabled?"Pause: enabled for initial load.":"Pause: required startup helpers or checks unavailable.");
    }
    if(!configure(setting(L"SkipCamera"),login,runtime)) {
        note("No helpers installed. Check settings, layout or conflicting mods.");
        return 0;
    }
    if(accountOn) {
        if(usePad && !tequila && waitForWarmup()) {
            note("Pad: confirmed blocking pipeline warm-up complete for this launch.");
            warmReady=true;
        }
        while(!finished && GetTickCount64()<deadline) Sleep(100);
        if(!finished) expireAccount();
        if(usePad) {
            Sleep(2200);
            if(pulseAt.exchange(spent)!=spent && !pulseEnd)
                note("Pad: no completed pulse window. Check for current readings.");
            return 0;
        }
    }
    return 0;
}
#endif
}
#ifndef TEST_ENTRY
BOOL WINAPI DllMain(HINSTANCE dll,DWORD reason,LPVOID) {
    if(reason==DLL_PROCESS_ATTACH) {
        HANDLE worker=CreateThread(nullptr,4*1024*1024,start,dll,STACK_SIZE_PARAM_IS_A_RESERVATION,nullptr);
        if(!worker) return FALSE;
        CloseHandle(worker);
    }
    return TRUE;
}
#else
#include <cassert>
#include <vector>
#include <fstream>
static bool loadingTest=true;
static bool signedIn=false;
int main(int argc,char** argv) {
    if(argc!=3 || !*argv[1] || !*argv[2]) {
        puts("Supply absolute paths to larp.exe and larp_runtime.dll.");
        return 2;
    }
    // All callbacks below use dummy game data. Never execute the title.
    Byte screen[256]{},scene[0x490]{},mgr[32]{},block[0x110]{};
    deadline=GetTickCount64()+10000;
    accountOn=true;accountOrig=[](Byte*){};
    getPlayer=[]()->uint64_t{return signedIn?1:0;};
    accountHook(screen);assert(!finished && lastReason==WaitReason::Hidden);
    screen[0x48]=1;
    accountHook(screen);assert(!finished && lastReason==WaitReason::SignIn);
    screen[0x80]=1;signedIn=true;accountHook(screen);assert(!finished);
    screen[0x80]=0;screen[24]=7;accountHook(screen);assert(!finished && get<U>(screen+24)==7);
    screen[24]=0;accountHook(screen);assert(finished && get<U>(screen+24)==proceed);
    memset(screen+24,0,4);accountHook(screen);assert(get<U>(screen+24)==0);
    finished=false;memcpy(screen+24,&proceed,4);
    accountHook(screen);assert(finished && get<U>(screen+24)==proceed);
    finished=false;deadline=0;memset(screen+24,0,4);
    accountHook(screen);assert(finished && get<U>(screen+24)==0);
    puts("PASS: transient account states, single request, manual Continue and timeout.");
    puts("PASS: signed-out, picker, signed-in, one-shot checks.");
    std::ifstream input(argv[1],std::ios::binary);
    if(!input) return 2;
    image=(Byte*)VirtualAlloc(nullptr,0xb545000,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    assert(image && input.read((char*)image,4096));
    auto nt=(IMAGE_NT_HEADERS64*)(image+get<U>(image+60));
    tequila=nt->FileHeader.NumberOfSections==12;
    assert(tequila ? nt->OptionalHeader.SizeOfImage==0xb073000 :
        (nt->OptionalHeader.SizeOfImage==0xb545000 && nt->FileHeader.NumberOfSections==15));
    auto sh=IMAGE_FIRST_SECTION(nt);
    for(int i=0;i<nt->FileHeader.NumberOfSections;++i) {
        if(!sh[i].SizeOfRawData) continue;
        assert(uint64_t(sh[i].VirtualAddress)+sh[i].SizeOfRawData<=0xb545000);
        input.seekg(sh[i].PointerToRawData);
        assert(input.read((char*)image+sh[i].VirtualAddress,sh[i].SizeOfRawData));
    }
    assert(identity(image));
    assert(cameraMatches(image));
    assert(accountMatches(image));
    if(tequila) {
        nt->OptionalHeader.SizeOfImage=0xb06d000;assert(identity(image));
        nt->OptionalHeader.SizeOfImage=0xb06e000;assert(!identity(image));
        nt->OptionalHeader.SizeOfImage=0xb073000;
    }
    assert(currentCall(image+0x6aedaa) && currentCall(image+0x7a425b) && !currentCall(image+0x6aee5f));
    U buttons=0;
    constexpr char marker[]="2026-12-26T23:51:00.512528Z INFO stage=\"blocking pipeline warm-up complete\"";
    assert(hasWarmMarker(marker,"2026-12-26T23:50:42"));
    assert(!hasWarmMarker(marker,"2026-12-26T23:51:01"));
    assert(!hasWarmMarker("2026-12-26T23:51:00.125Z loading cache","2026-12-26T23:50:42"));
    finished=false;deadline=GetTickCount64()+10000;usePad=true;
    accountHook(screen);assert(!finished && !pulseAt && !get<U>(screen+24));
    warmReady=true;accountHook(screen);assert(finished && pulseAt && !get<U>(screen+24));
    screen[0x80]=1;accountHook(screen);assert(pulseAt==spent);
    screen[0x80]=0;accountHook(screen);assert(pulseAt==spent && !get<U>(screen+24));
    puts("PASS: Cross only, no direct Continue, cancellation on picker and no duplicate press.");
    usePad=false;warmReady=false;
    puts("PASS: stale and incomplete markers, account gate.");
    pulseAt=1000;samplePulse(buttons,1180,true);assert(buttons==4);
    buttons=0;samplePulse(buttons,1300,true);assert(!buttons && pulseAt==spent);
    pulseEnd=0;pulseAt=1000;samplePulse(buttons,2600,true);assert(!buttons && pulseAt==spent);
    pulseAt=1000;samplePulse(buttons,999,true);assert(!buttons);
    samplePulse(buttons,1000,true);assert(buttons==4);
    buttons=0;samplePulse(buttons,1120,true);assert(!buttons && pulseAt==spent);
    samplePulse(buttons,1200,true);assert(!buttons);
    pulseAt=1000;buttons=8;samplePulse(buttons,1001,true);assert(buttons==8 && pulseAt==spent);
    pulseAt=1000;buttons=0;samplePulse(buttons,1001,false);assert(!buttons && pulseAt==spent);
    pulseAt=1000;overviewSeen=true;samplePulse(buttons,1001,true);assert(!buttons && pulseAt==spent);
    overviewSeen=false;pulseAt=0;
    puts("PASS: current readings only, pulse timing, release, real input, focus and overview cancellation.");
    image[timer]^=1; assert(!cameraMatches(image)); image[timer]^=1;
    puts("PASS: native image identity, function signatures, mismatch rejection.");
    cameraOn=true;isLoading=[](){return loadingTest;};
    Byte* m=mgr;Byte* b=block;Byte* s=scene;
    memcpy(image+manager,&m,8);memcpy(mgr+16,&b,8);memcpy(block+24,&s,8);
    mgr[8]=1;block[16]=7;U cid=7;memcpy(image+current,&cid,4);
    float duration=6;memcpy(scene+0x480,&duration,4);
    uint64_t name=23;Cmd c{&name,nullptr,1,0};
    loadingTest=false;observe(Event::List,nullptr);assert(!armed);
    loadingTest=true;observe(Event::List,nullptr);observe(Event::Create,&c);
    observe(Event::Tick,nullptr);assert(get<float>(scene+0x480)==6);
    scene[0x5c]=23;loadingTest=false;observe(Event::Tick,nullptr);
    assert(!armed && get<float>(scene+0x480)==6);
    loadingTest=true;observe(Event::List,nullptr);observe(Event::Create,&c);
    observe(Event::Tick,nullptr);assert(!armed && get<float>(scene+0x480)==0.001f);
    puts("PASS: unrelated scene, non-loading, cancellation and matched overview.");
    assert(readinessMatches());
    image[fadedIn]^=1;assert(!readinessMatches());image[fadedIn]^=1;
    AutoPause test{};
    test.begin(true,2000,1100);test.shortened(2200);assert(!test.until);
    test.enabled=true;
    test.begin(true,2000,0);test.shortened(2200);assert(!test.until);
    test.begin(true,2000,1100);test.shortened(2200);
    test.update(2300,Play::Loading);test.update(2500,Play::Waiting);
    for(ULONGLONG t=2600;t<2975;t+=75) test.update(t,Play::Ready);
    assert(!menuAt);test.update(2975,Play::Ready);assert(menuAt==2975 && !test.until);
    buttons=0;menuSample(buttons,3000,true);assert(buttons==1);
    buttons=0;menuSample(buttons,3091,true);assert(!buttons && menuAt==spent);
    test.begin(false,5000,1100);test.shortened(5100);assert(!test.until);
    for(auto state:{Play::Cancel,Play::Loading,Play::Ready}) {
        AutoPause stop{true};stop.begin(true,2000,1100);stop.shortened(2200);
        stop.update(2300,Play::Waiting);stop.update(state==Play::Ready?25000:2450,state);
        assert(!stop.until && menuAt==spent);
    }
    menuEnd=0;menuAt=100;menuSample(buttons,105,false);assert(!buttons && menuAt==spent);
    menuAt=100;buttons=8;menuSample(buttons,105,true);assert(buttons==8 && menuAt==spent);
    puts("PASS: optional first-load pause, fade delay, one Menu press, reload, cancellation and focus.");
    DWORD old;
    for(U rva:{sceneList,createScene,timer,account})
        assert(VirtualProtect(image+rva,32,PAGE_EXECUTE_READ,&old));
    assert(configure(true,true) && cameraOn && accountOn);
    assert(MH_Uninitialize()==MH_OK && cameraMatches(image) && accountMatches(image));
    puts("PASS: camera and account hooks installed and removed on a private image copy.");
    {
    std::ifstream rt(argv[2],std::ios::binary);
    if(!rt) return 2;
    auto runtime=(Byte*)VirtualAlloc(nullptr,dlc.size,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    assert(runtime && rt.read((char*)runtime,4096));
    auto rh=(IMAGE_NT_HEADERS64*)(runtime+get<U>(runtime+60));
    const auto layout=tequila ? PadLayout{0x1c1c000,0x6b3049e9,0,0} :
        (rh->OptionalHeader.SizeOfImage==standard.size ? standard : dlc);
    assert(rh->OptionalHeader.SizeOfImage==layout.size);
    auto rs=IMAGE_FIRST_SECTION(rh);
    for(int i=0;i<2;++i) {
        assert(uint64_t(rs[i].VirtualAddress)+rs[i].SizeOfRawData<=layout.size);
        rt.seekg(rs[i].PointerToRawData);
        assert(rt.read((char*)runtime+rs[i].VirtualAddress,rs[i].SizeOfRawData));
    }
    if(tequila) {
        assert(tequilaMatches(runtime));
        runtime[crossReturn-1]^=1;assert(!tequilaMatches(runtime));runtime[crossReturn-1]^=1;
        assert(VirtualProtect(image+setButton,64,PAGE_EXECUTE_READ,&old));
        autoPause.enabled=autoPause.nativeStart=true;
        assert(configure(true,false,runtime) && !usePad && !accountOn && cameraOn && accountMatches(image));
        observedMenu=true;menuAt=0;menuEnd=0;
        autoPause.begin(true,1000,0);autoPause.shortened(1100);
        for(ULONGLONG t=1200;t<=1700;t+=100) autoPause.update(t,Play::Ready);
        assert(menuAt && !autoPause.until && !accountOn);
        autoPause.begin(false,1800,0);autoPause.shortened(1900);assert(!autoPause.until);
        autoPause.begin(true,deadline,0);assert(!autoPause.first);
        assert(MH_Uninitialize()==MH_OK && tequilaMatches(runtime) && cameraMatches(image));
        autoPause={};
        puts("PASS: native startup, untouched account, initial Menu only, timeout and reload.");
        assert(tequilaButton(runtime+crossReturn,6) && tequilaButton(runtime+menuReturn,11));
        assert(!tequilaButton(runtime+crossReturn,11) && !tequilaButton(runtime+menuReturn,6));
        puts("PASS: Tequila Native 0.7.2, both header sizes, controller calls, install and removal.");
        return 0;
    }
    auto entry=runtime+layout.table+22*8;
    assert(get<uint64_t>(entry)==rh->OptionalHeader.ImageBase+layout.reader);
    auto site=runtime+layout.reader;
    memcpy(entry,&site,sizeof site);
    assert(padMatches(runtime));
    *site^=1;assert(!padMatches(runtime));*site^=1;
    assert(VirtualProtect(site,48,PAGE_EXECUTE_READ,&old));
    assert(configure(true,true,runtime) && usePad && accountOn && cameraOn);
    assert(MH_Uninitialize()==MH_OK && padMatches(runtime));
    printf("PASS: verified reader, hook setup and removal for %s.\n",layout.reader==dlc.reader?"LMB-DLC":"generic LMB");
    VirtualFree(runtime,0,MEM_RELEASE);
    }
}
#endif
