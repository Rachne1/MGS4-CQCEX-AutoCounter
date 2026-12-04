// CQCEX_AutoCounter - MGS4 (PC) plugin
// When a regular soldier (hit type 95) or a Frog (hit type 98) melees Snake while he faces them,
// the hit is cancelled and Snake performs his CQC counter throw (the CQC EX animation from the
// accompanying animation mod), with any weapon equipped. Frogs cannot counter this counter.
// No controller input is touched; no files are written.
typedef unsigned long DWORD; typedef int BOOL; typedef void* HANDLE; typedef unsigned char BYTE;
typedef unsigned short WORD; typedef unsigned long long SIZE_T, U64; typedef long long I64;
typedef void* HMODULE; typedef void* LPVOID;
#define WINAPI __stdcall
int _fltused=0;
#pragma function(memset)
void* memset(void* d,int c,unsigned long long n){ volatile BYTE* p=(volatile BYTE*)d; while(n--) *p++=(BYTE)c; return d; }

__declspec(dllimport) HMODULE WINAPI GetModuleHandleA(const char*);
__declspec(dllimport) BOOL    WINAPI VirtualProtect(LPVOID,SIZE_T,DWORD,DWORD*);
__declspec(dllimport) LPVOID  WINAPI VirtualAlloc(LPVOID,SIZE_T,DWORD,DWORD);
typedef struct { void* BaseAddress; void* AllocationBase; DWORD AllocationProtect; SIZE_T RegionSize; DWORD State, Protect, Type; } MBI;
__declspec(dllimport) SIZE_T  WINAPI VirtualQuery(const void*,MBI*,SIZE_T);
__declspec(dllimport) HANDLE  WINAPI CreateThread(void*,SIZE_T,DWORD(WINAPI*)(LPVOID),LPVOID,DWORD,DWORD*);
__declspec(dllimport) void    WINAPI Sleep(DWORD);
__declspec(dllimport) BOOL    WINAPI FlushInstructionCache(HANDLE,const void*,SIZE_T);
__declspec(dllimport) HANDLE  WINAPI GetCurrentProcess(void);
__declspec(dllimport) DWORD   WINAPI GetTickCount(void);

#define PAGE_RW   0x04
#define PAGE_RX   0x20
#define PAGE_RWX  0x40


#define RVA_HIT_APPROVE   0x6902D1u  /* call [rax+0D8h]: "apply this hit to Snake?"   */
#define RVA_HIT_APPROVE_R 0x6902D7u
#define RVA_CQC_THINK     0x72AF00u  /* Snake CQC: choose next CQC state              */
#define RVA_CONTACT_STATE 0x73A570u  /* CQC contact state (231)                       */
#define RVA_CHOICE_HOLD   0x73AA7Bu  /* 231: "is the button held?"                    */
#define RVA_CHOICE_STICK  0x73AB2Fu  /* 231: "is the stick pushed?" -> throw (234)    */
#define RVA_FROG_DECIDE   0x8AA53Bu  /* Frog: call "should I counter this CQC?"       */
#define RVA_FROG_DECIDE_F 0x8D6ED0u

#define TYPE_SOLDIER_MELEE 95u
#define TYPE_FROG_MELEE    98u
#define COOLDOWN_MS 2500u
#define ARM_MS      1500u
#define ACTIVE_MS   8000u

static BYTE* base;
static BYTE* data;   
#define D_ARMED   0x00   /* BYTE  counter pending: emulate hold, force throw */
#define D_TRIGGER 0x01   /* BYTE  one-shot: CQC think picks the contact state */
#define D_ACTIVE  0x02   /* BYTE  counter playing: Frogs may not counter       */
#define D_CQC     0x08   /* U64   Snake's CQC plugin (set by think cave)       */
#define D_DIR     0x10   /* WORD  stick direction to report (Snake's own yaw)  */
#define D_SNAKE   0x18   /* U64   Snake actor (set by hit cave)                */

static volatile DWORD block_until, arm_until, active_until;

static BYTE approve_hook(void* obj, void* rec, BYTE* desc, void* x){
    if(desc){
        DWORD ty=*(DWORD*)(desc+0x10)&0x1ff;
        if(ty==TYPE_SOLDIER_MELEE || ty==TYPE_FROG_MELEE){
            DWORD now=GetTickCount();
            if((int)(block_until-now)>0) return 0;          
            block_until=now+COOLDOWN_MS;
            BYTE* sn=*(BYTE**)(data+D_SNAKE);
            if(sn) *(volatile WORD*)(data+D_DIR)=*(WORD*)(sn+0xF6C);
            arm_until=now+ARM_MS; active_until=now+ACTIVE_MS;
            data[D_ACTIVE]=1; data[D_ARMED]=1; data[D_TRIGGER]=1;
            return 0;                                          
        }
    }
    BYTE (*orig)(void*,void*,void*,void*)=(BYTE(*)(void*,void*,void*,void*))((*(void***)obj)[0xD8/8]);
    return orig(obj,rec,desc,x);
}


static DWORD WINAPI housekeeping(LPVOID x){
    for(;;){
        Sleep(5);
        DWORD now=GetTickCount(), st=0;
        BYTE* cqc=*(BYTE* volatile*)(data+D_CQC);
        if(cqc){ BYTE* par=*(BYTE* volatile*)(cqc+0x38); if(par) st=*(volatile DWORD*)(par+0x10C); }
        if(data[D_ARMED] && (st==0xEA || (int)(now-arm_until)>0)) data[D_ARMED]=0;
        if(data[D_ACTIVE] && !data[D_ARMED] && ((st!=0xE7 && st!=0xEA) || (int)(now-active_until)>0)) data[D_ACTIVE]=0;
    }
}


static BYTE* q;
static void emit(const BYTE* b,int n){ for(int i=0;i<n;i++) *q++=b[i]; }
static void emit_rel32(BYTE* target,int instr_end_extra){ *(int*)q=(int)((I64)target-(I64)(q+4+instr_end_extra)); q+=4; }
static void emit_cmp_flag(int off){ BYTE b[]={0x80,0x3D}; emit(b,2); emit_rel32(data+off,1); *q++=0; }   /* cmp byte [rip+x],0 */
static void emit_jmp_abs(BYTE* to){ BYTE b[]={0xFF,0x25,0,0,0,0}; emit(b,6); *(U64*)q=(U64)to; q+=8; }
static void emit_mov_rax(U64 v){ *q++=0x48; *q++=0xB8; *(U64*)q=v; q+=8; }

static int matches(BYTE* p,const BYTE* b,int n){ for(int i=0;i<n;i++) if(p[i]!=b[i]) return 0; return 1; }
static void patch_jmp(BYTE* site,int len,BYTE* to){
    DWORD old; VirtualProtect(site,len,PAGE_RWX,&old);
    site[0]=0xE9; *(int*)(site+1)=(int)((I64)to-(I64)(site+5)); for(int i=5;i<len;i++) site[i]=0x90;
    VirtualProtect(site,len,old,&old);
}
static BYTE* alloc_near(BYTE* target,DWORD prot){
    MBI m; U64 lo=(U64)target>0x7FF00000?(U64)target-0x7FF00000:0x10000;
    for(U64 a=((U64)target-0x1000000)&~0xFFFFull; a>lo; a-=0x10000){
        if(!VirtualQuery((void*)a,&m,sizeof m)) continue;
        if(m.State==0x10000){ BYTE* p=(BYTE*)VirtualAlloc((void*)a,0x1000,0x3000,prot); if(p) return p; }
    }
    return 0;
}

static const BYTE X_APPROVE[]={0xFF,0x90,0xD8,0x00,0x00,0x00,0x84,0xC0};
static const BYTE X_THINK[]  ={0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56};
static const BYTE X_CONTACT[]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20};
static const BYTE X_HOLD[]   ={0xf6,0x81,0x00,0x01,0x00,0x00,0x06,0x0f,0x84,0x4f,0x01,0x00,0x00};
static const BYTE X_STICK[]  ={0x66,0x41,0x83,0xbe,0x74,0x02,0x00,0x00,0x00,0x7e,0x16};

static int install(void){
    BYTE* fd=base+RVA_FROG_DECIDE;
    if(!matches(base+RVA_HIT_APPROVE,X_APPROVE,8) || !matches(base+RVA_CQC_THINK,X_THINK,14) ||
       !matches(base+RVA_CONTACT_STATE,X_CONTACT,15) || !matches(base+RVA_CHOICE_HOLD,X_HOLD,13) ||
       !matches(base+RVA_CHOICE_STICK,X_STICK,11) || fd[0]!=0xE8 || fd+5+*(int*)(fd+1)!=base+RVA_FROG_DECIDE_F)
        return 0;                                            
    data=alloc_near(base,PAGE_RW); BYTE* code=alloc_near(base,PAGE_RW);
    if(!data||!code) return 0;
    BYTE *cApprove,*cThink,*cContact,*cHold,*cStick,*cFrog;

    
    q=cApprove=code;
    emit_mov_rax((U64)(data+D_SNAKE)); { BYTE b[]={0x4C,0x89,0x28}; emit(b,3); }           
    emit_mov_rax((U64)approve_hook); { BYTE b[]={0xFF,0xD0}; emit(b,2); }                  
    emit_jmp_abs(base+RVA_HIT_APPROVE_R);

    
    q=cThink=code+0x80;
    emit_cmp_flag(D_TRIGGER); { BYTE b[]={0x74,0x1F}; emit(b,2); }
    { BYTE b[]={0xC6,0x05}; emit(b,2); emit_rel32(data+D_TRIGGER,1); *q++=0; }               
    { BYTE b[]={0x48,0x89,0x0D}; emit(b,3); emit_rel32(data+D_CQC,0); }                      
    emit_mov_rax((U64)(base+RVA_CONTACT_STATE));
    { BYTE b[]={0x48,0x89,0x41,0x68, 0xB0,0x01, 0xC3}; emit(b,7); }                           
    emit(X_THINK,14); emit_jmp_abs(base+RVA_CQC_THINK+14);

    
    q=cContact=code+0x100;
    emit_cmp_flag(D_ARMED); { BYTE b[]={0x74,0x3E}; emit(b,2); }
    { BYTE b[]={0x48,0x8b,0x41,0x38, 0x48,0x8b,0x40,0x38, 0x44,0x8b,0x91,0x10,0x01,0x00,0x00, 0x45,0x85,0xd2, 0x75,0x06,
                0x41,0xba,0x00,0x20,0x00,0x00, 0x44,0x09,0x50,0x64, 0x41,0xf7,0xd2, 0x44,0x21,0x50,0x60,
                0x66,0xc7,0x80,0x74,0x02,0x00,0x00,0x00,0x40, 0x66,0x44,0x8b,0x15}; emit(b,sizeof b); }
    emit_rel32(data+D_DIR,0);
    { BYTE b[]={0x66,0x44,0x89,0x90,0x76,0x02,0x00,0x00}; emit(b,8); }
    emit(X_CONTACT,15); emit_jmp_abs(base+RVA_CONTACT_STATE+15);

    
    q=cHold=code+0x180;
    emit_cmp_flag(D_ARMED); { BYTE b[]={0x75,0x09}; emit(b,2); } emit(X_HOLD,7); { BYTE b[]={0x74,0x0E}; emit(b,2); }
    emit_jmp_abs(base+0x73AA88); emit_jmp_abs(base+0x73ABD7);
    q=cStick=code+0x200;
    emit_cmp_flag(D_ARMED); { BYTE b[]={0x75,0x0B}; emit(b,2); } emit(X_STICK,9); { BYTE b[]={0x7E,0x0E}; emit(b,2); }
    emit_jmp_abs(base+0x73AB3A); emit_jmp_abs(base+0x73AB50);

    
    q=cFrog=code+0x280;
    emit_cmp_flag(D_ACTIVE); { BYTE b[]={0x74,0x03, 0x31,0xC0,0xC3}; emit(b,5); }
    emit_jmp_abs(base+RVA_FROG_DECIDE_F);

    
    DWORD old; VirtualProtect(code,0x1000,PAGE_RX,&old);
    FlushInstructionCache(GetCurrentProcess(),code,0x1000);

    CreateThread(0,0,housekeeping,0,0,0);
    patch_jmp(base+RVA_CHOICE_HOLD,13,cHold);
    patch_jmp(base+RVA_CHOICE_STICK,11,cStick);
    patch_jmp(base+RVA_CONTACT_STATE,15,cContact);
    patch_jmp(base+RVA_CQC_THINK,14,cThink);
    { DWORD o; VirtualProtect(fd,5,PAGE_RWX,&o); *(int*)(fd+1)=(int)((I64)cFrog-(I64)(fd+5)); VirtualProtect(fd,5,o,&o); }
    patch_jmp(base+RVA_HIT_APPROVE,6,cApprove);
    FlushInstructionCache(GetCurrentProcess(),0,0);
    return 1;
}

static DWORD WINAPI start(LPVOID x){
    base=(BYTE*)GetModuleHandleA(0);
    for(int t=0;t<60000;t++){                 
        if(matches(base+RVA_HIT_APPROVE,X_APPROVE,8)){ install(); return 0; }
        Sleep(1);
    }
    return 0;
}
BOOL WINAPI DllMain(HMODULE h, DWORD reason, LPVOID r){ if(reason==1) CreateThread(0,0,start,0,0,0); return 1; }
