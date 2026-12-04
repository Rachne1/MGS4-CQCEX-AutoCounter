// CQCEX_Knockout - MGS4 (PC) plugin
// Holds back the knockout (and the matching hit reaction and voice) from a CQC throw until the
// thrown enemy's animation reaches the slam (frame ~105), so the stars and the grunt line up with
// the CQC EX counter.
typedef unsigned long DWORD; typedef int BOOL; typedef void* HANDLE; typedef unsigned char BYTE;
typedef unsigned long long SIZE_T, U64; typedef long long I64; typedef void* HMODULE; typedef void* LPVOID;
#define WINAPI __stdcall
int _fltused=0;

__declspec(dllimport) HMODULE WINAPI GetModuleHandleA(const char*);
__declspec(dllimport) BOOL    WINAPI VirtualProtect(LPVOID,SIZE_T,DWORD,DWORD*);
__declspec(dllimport) LPVOID  WINAPI VirtualAlloc(LPVOID,SIZE_T,DWORD,DWORD);
typedef struct { void* BaseAddress; void* AllocationBase; DWORD AllocationProtect; SIZE_T RegionSize; DWORD State, Protect, Type; } MBI;
__declspec(dllimport) SIZE_T  WINAPI VirtualQuery(const void*,MBI*,SIZE_T);
__declspec(dllimport) HANDLE  WINAPI CreateThread(void*,SIZE_T,DWORD(WINAPI*)(LPVOID),LPVOID,DWORD,DWORD*);
__declspec(dllimport) void    WINAPI Sleep(DWORD);
__declspec(dllimport) BOOL    WINAPI FlushInstructionCache(HANDLE,const void*,SIZE_T);
__declspec(dllimport) HANDLE  WINAPI GetCurrentProcess(void);

#define PAGE_RW  0x04
#define PAGE_RX  0x20
#define PAGE_RWX 0x40


#define RVA_KO_CALL     0x8165F7u  /* call KnockOut(enemy) inside CQC damage handling */
#define RVA_KO_FUNC     0x820100u
#define RVA_REACT_CALL  0x8165E5u  /* call HitReaction(enemy,0), same block */
#define RVA_REACT_FUNC  0x810A30u
#define RVA_VOICE_CALL  0x8165EFu  /* call Voice(enemy,0), same block */
#define RVA_VOICE_FUNC  0x88DB20u
#define RVA_TICK_CALL   0x93D918u  /* per frame: call DownTimers(enemy) */
#define RVA_TICK_FUNC   0x816A60u
#define SLAM_TICKS      528.0f     /* frame 105.6 of the counter reaction (5 ticks per frame) */
#define HOLD_BELOW      520.0f

static BYTE* base;
typedef void (*fn1)(void*); typedef void (*fn2)(void*,int);
static fn1 KnockOut, DownTimers; static fn2 React, Voice;


static float motion_time(void* e){
    void** vt=*(void***)e; void* (*f)(void*)=(void*(*)(void*))vt[0x128/8];
    char* a=(char*)f(e); if(!a) return -1; char* c=*(char**)(a+8); if(!c) return -1;
    char* m=*(char**)(c+8); if(!m) return -1; return *(float*)(m+0x34);
}

typedef struct { void* e; float last; int frames; int react, voice, ko; int ra, va; } Pend;
static Pend pend[32];
static void* cur_hold; static int cur_slot=-1;

static void hook_react(void* e,int a){
    float t=motion_time(e); cur_hold=0; cur_slot=-1;
    if(t>=0 && t<HOLD_BELOW){
        for(int i=0;i<32;i++) if(!pend[i].e || pend[i].e==e){
            pend[i].e=e; pend[i].last=t; pend[i].frames=0; pend[i].react=1; pend[i].ra=a; pend[i].voice=0; pend[i].ko=0;
            cur_hold=e; cur_slot=i; return; }
    }
    React(e,a);
}
static void hook_voice(void* e,int a){
    if(cur_hold==e && cur_slot>=0){ pend[cur_slot].voice=1; pend[cur_slot].va=a; return; }
    Voice(e,a);
}
static void hook_ko(void* e){
    if(cur_hold==e && cur_slot>=0){ pend[cur_slot].ko=1; cur_hold=0; cur_slot=-1; return; }
    KnockOut(e);
}
static void hook_tick(void* e){
    DownTimers(e);
    for(int i=0;i<32;i++) if(pend[i].e==e){
        float t=motion_time(e); pend[i].frames++;
        int release = (t>=SLAM_TICKS) || (t>=0 && t+1.0f<pend[i].last) || t<0 || pend[i].frames>2400;
        if(t>=0) pend[i].last=t;
        if(release){ pend[i].e=0;
            if(pend[i].react) React(e,pend[i].ra);
            if(pend[i].voice) Voice(e,pend[i].va);
            if(pend[i].ko)    KnockOut(e); }
        break;
    }
}

static BYTE* alloc_near(BYTE* target){
    MBI m; U64 lo=(U64)target>0x7FF00000?(U64)target-0x7FF00000:0x10000;
    for(U64 a=((U64)target-0x1000000)&~0xFFFFull; a>lo; a-=0x10000){
        if(!VirtualQuery((void*)a,&m,sizeof m)) continue;
        if(m.State==0x10000){ BYTE* p=(BYTE*)VirtualAlloc((void*)a,0x1000,0x3000,PAGE_RW); if(p) return p; }
    }
    return 0;
}
static int is_call_to(DWORD site_rva, DWORD target_rva){
    BYTE* s=base+site_rva; return s[0]==0xE8 && s+5+*(int*)(s+1)==base+target_rva;
}
static void write_stub(BYTE* st, void* fn){ st[0]=0x48; st[1]=0xB8; *(U64*)(st+2)=(U64)fn; st[10]=0xFF; st[11]=0xE0; } /* mov rax,fn; jmp rax */
static void redirect(DWORD site_rva, BYTE* stub){
    BYTE* s=base+site_rva; DWORD old;
    VirtualProtect(s,5,PAGE_RWX,&old); *(int*)(s+1)=(int)((I64)stub-(I64)(s+5)); VirtualProtect(s,5,old,&old);
}

static int install(void){
    if(!is_call_to(RVA_KO_CALL,RVA_KO_FUNC) || !is_call_to(RVA_REACT_CALL,RVA_REACT_FUNC) ||
       !is_call_to(RVA_VOICE_CALL,RVA_VOICE_FUNC) || !is_call_to(RVA_TICK_CALL,RVA_TICK_FUNC)) return 0;
    KnockOut=(fn1)(base+RVA_KO_FUNC); DownTimers=(fn1)(base+RVA_TICK_FUNC);
    React=(fn2)(base+RVA_REACT_FUNC); Voice=(fn2)(base+RVA_VOICE_FUNC);
    BYTE* stubs=alloc_near(base); if(!stubs) return 0;
    write_stub(stubs+0x00,(void*)hook_tick);
    write_stub(stubs+0x10,(void*)hook_ko);
    write_stub(stubs+0x20,(void*)hook_react);
    write_stub(stubs+0x30,(void*)hook_voice);
    DWORD old; VirtualProtect(stubs,0x1000,PAGE_RX,&old);
    FlushInstructionCache(GetCurrentProcess(),stubs,0x1000);
    redirect(RVA_TICK_CALL, stubs+0x00);   
    redirect(RVA_REACT_CALL,stubs+0x20);
    redirect(RVA_VOICE_CALL,stubs+0x30);
    redirect(RVA_KO_CALL,   stubs+0x10);
    FlushInstructionCache(GetCurrentProcess(),0,0);
    return 1;
}
static DWORD WINAPI start(LPVOID p){
    base=(BYTE*)GetModuleHandleA(0);
    for(int t=0;t<60000;t++){                 
        if(is_call_to(RVA_TICK_CALL,RVA_TICK_FUNC)){ install(); return 0; }
        Sleep(1);
    }
    return 0;
}
BOOL WINAPI DllMain(HMODULE h, DWORD reason, LPVOID r){ if(reason==1) CreateThread(0,0,start,0,0,0); return 1; }
