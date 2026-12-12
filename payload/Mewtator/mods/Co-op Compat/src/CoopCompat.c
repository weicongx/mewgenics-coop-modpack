/* Co-op Compat: lets Mewjector DLL mods share functions with FFB Co-op (mewcoop.dll).
 *
 * FFB Co-op finds game functions by byte signature after the mods have loaded, so a mod that has
 * already hooked one of them makes that lookup fail. This DLL loads first, holds back only the
 * clashing hooks, and puts them in once FFB Co-op has hooked everything:
 *   - function hooked by FFB Co-op: the mod is chained INSIDE its hook (game -> co-op -> mod -> game),
 *     by swapping FFB Co-op's stored "original function" pointer. No game bytes are touched.
 *   - function FFB Co-op only calls: the normal Mewjector hook, just installed later.
 * FFB Co-op may also hook BEFORE the mods load (the order varies). Then its hooks are lifted while the
 * mods look for their functions, and put back by CoopCompatEnd.dll, which must load last.
 * Does nothing unless the co-op launcher sets MEWCOOP_COMPAT=1. If anything does not look as expected,
 * the held hooks stay out (that mod feature is off) and the reason is in mod_logs\chainloader.log.
 */
#include <windows.h>
#include <stdint.h>
#include <string.h>

typedef int  (*InstallFn)(uint64_t rva, int stolen, void *fn, void **tramp, int pri, const char *owner);
typedef int  (*QueryFn)(uint64_t rva);
typedef void (*LogFn)(const char *owner, const char *fmt, ...);
#define ME "Co-op Compat"
#define GAME_STAMP 0x6A9C51E5u          /* Mewgenics 1.1.21239 */
#define LAST_COOP_HOOK 0x8E1610u        /* SCUM: the last hook FFB Co-op v142.1 installs */

typedef struct { uint32_t rva; int coop_hooks; const char *name; } Site;
static const Site SITES[] = {
    {0x81AEE0,1,"StatusMenu::update"}, {0x8E2A30,1,"TurnControl::update"},
    {0x97E8E0,1,"Button::Click"},      {0x97E330,1,"Button::update"},
    {0x289D90,1,"PauseMenu settings sync"}, {0x384450,1,"LevelUpScreen::roll_options"},
    {0x483120,1,"status factory"},     {0x1C69D0,1,"BeatHouseBoss"},   /* Terminatrix / csf_core */
    {0x97CF80,0,"MenuPanel::register_selector"}, {0x9A8C00,0,"MovieClip::gotoAndStop"},
};
#define NSITE (sizeof SITES/sizeof *SITES)
#define MAXH 4
typedef struct { void *fn; int stolen, pri; const char *owner; uint8_t *thunk; } Held;   /* thunk = what the mod calls as "original" */
static struct { uint8_t orig[16], coop[16]; int lifted; Held h[MAXH]; int n; void **slot[8]; int nslot; void *inner; } S[NSITE];

static InstallFn rInstall; static QueryFn rQuery; static LogFn rLog;
static uint8_t *game; static CRITICAL_SECTION cs; static volatile LONG done; static DWORD main_tid;
static uint8_t *pool; static size_t pool_used;

static int site_of(uint64_t rva){ for(unsigned i=0;i<NSITE;i++) if(SITES[i].rva==rva) return (int)i; return -1; }
static uint8_t *jmp_thunk(void *to){            /* jmp [rip+0]; dq to -- the target can be changed later, atomically */
    uint8_t *t=pool+pool_used; pool_used+=16; memset(t,0xCC,16);
    t[0]=0xFF; t[1]=0x25; memset(t+2,0,4); memcpy(t+6,&to,8); return t; }
static void retarget(uint8_t *t, void *to){ memcpy(t+6,&to,8); }
/* other threads that reach a held "original" while its late hook goes in wait here: pause; jmp back to the thunk */
static void *gate(uint8_t *thunk){ uint8_t *t=pool+pool_used; int32_t d; pool_used+=16; t[0]=0xF3; t[1]=0x90; t[2]=0xE9; d=(int32_t)(thunk-(t+7)); memcpy(t+3,&d,4); return t; }

/* TurnControl::update: Combat Speed+ calls the original a second time in the frame a speed key is pressed.
 * That would tick the fight twice on one PC only, so the original runs once per frame here. */
static void *turn_orig; static void *turn_mod; static int turn_allow;
static void turn_next(void *tc){ if(turn_allow){ turn_allow=0; ((void(*)(void*))turn_orig)(tc); } }
static void turn_hook(void *tc){ turn_allow=1; ((void(*)(void*))turn_mod)(tc); if(turn_allow){ turn_allow=0; ((void(*)(void*))turn_orig)(tc); } }

static int put(uint8_t *at,const uint8_t *from){ DWORD p; if(!VirtualProtect(at,16,PAGE_EXECUTE_READWRITE,&p)) return 0;
    memcpy(at,from,16); VirtualProtect(at,16,p,&p); FlushInstructionCache(GetCurrentProcess(),at,16); return 1; }
static int is_jmp(const uint8_t *q){ return q[0]==0xE9||(q[0]==0xFF&&q[1]==0x25); }
static volatile LONG lifted;
/* called by CoopCompatEnd.dll after the last mod, on the thread that loads the mods */
__declspec(dllexport) void compat_mods_loaded(void){
    int n=0; if(!InterlockedExchange(&lifted,0)) return;
    for(unsigned i=0;i<NSITE;i++) if(S[i].lifted){ if(memcmp(game+SITES[i].rva,S[i].orig,16)) rLog(ME,"WARNING: %s changed while the mods loaded",SITES[i].name); n+=put(game+SITES[i].rva,S[i].coop); S[i].lifted=0; }
    rLog(ME,"mods loaded; %d co-op hook(s) put back",n); }

/* first 16 bytes of each function, from the exe on disk */
static int read_orig(void){
    wchar_t f[1024]; if(!GetModuleFileNameW(0,f,1024)) return 0;
    HANDLE h=CreateFileW(f,GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,0,0); if(h==INVALID_HANDLE_VALUE) return 0;
    IMAGE_NT_HEADERS *nt=(void*)(game+((IMAGE_DOS_HEADER*)game)->e_lfanew); int ok=1;
    for(unsigned i=0;i<NSITE&&ok;i++){ IMAGE_SECTION_HEADER *s=IMAGE_FIRST_SECTION(nt); ok=0;
        for(int k=0;k<nt->FileHeader.NumberOfSections;k++,s++) if(SITES[i].rva>=s->VirtualAddress&&SITES[i].rva<s->VirtualAddress+s->SizeOfRawData){ DWORD n;
            SetFilePointer(h,(LONG)(SITES[i].rva-s->VirtualAddress+s->PointerToRawData),0,FILE_BEGIN); ok=ReadFile(h,S[i].orig,16,&n,0)&&n==16; } }
    CloseHandle(h); return ok; }

static int readable(const void *p, size_t n){ MEMORY_BASIC_INFORMATION m;
    if(!VirtualQuery(p,&m,sizeof m)||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS))) return 0;
    return (const uint8_t*)p+n<=(const uint8_t*)m.BaseAddress+m.RegionSize; }
static int is_exec_private(const void *p){ MEMORY_BASIC_INFORMATION m;
    return VirtualQuery(p,&m,sizeof m)&&m.State==MEM_COMMIT&&m.Type!=MEM_IMAGE&&(m.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE)); }

/* is p FFB Co-op's trampoline for this site: starts with the function's own first bytes, then jumps back just past its hook */
static int is_tramp(const uint8_t *p, int i){
    const uint8_t *site=game+SITES[i].rva;
    if(!is_exec_private(p)||!readable(p,64)||memcmp(p,S[i].orig,3)) return 0;
    for(int k=5;k<48;k++){ const uint8_t *t=0; int32_t d; memcpy(&d,p+k+1,4);
        if(p[k]==0xE9) t=p+k+5+d;
        else if(p[k]==0xFF&&p[k+1]==0x25){ memcpy(&d,p+k+2,4); if(readable(p+k+6+d,8)) memcpy(&t,p+k+6+d,8); }
        if(t&&t>=site+5&&t<=site+32) return 1; }
    return 0; }

static void find_slots(HMODULE co){
    uint8_t *b=(uint8_t*)co; IMAGE_NT_HEADERS *nt=(void*)(b+((IMAGE_DOS_HEADER*)b)->e_lfanew); IMAGE_SECTION_HEADER *s=IMAGE_FIRST_SECTION(nt);
    for(unsigned i=0;i<NSITE;i++) S[i].nslot=0;
    for(int k=0;k<nt->FileHeader.NumberOfSections;k++,s++){
        if(!(s->Characteristics&IMAGE_SCN_MEM_WRITE)) continue;
        uint8_t *a=b+s->VirtualAddress,*e=a+(s->Misc.VirtualSize&~7u);
        while(a<e){ MEMORY_BASIC_INFORMATION m; if(!VirtualQuery(a,&m,sizeof m)) break;
            uint8_t *re=(uint8_t*)m.BaseAddress+m.RegionSize; if(re>e) re=e;
            if(m.State==MEM_COMMIT&&(m.Protect&(PAGE_READWRITE|PAGE_WRITECOPY|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)))
                for(;a+8<=re;a+=8){ uint8_t *v=*(uint8_t**)a; if((uintptr_t)v<0x10000||(uintptr_t)v>>47) continue;
                    if((uint8_t*)v>=b&&(uint8_t*)v<b+nt->OptionalHeader.SizeOfImage) continue;
                    for(unsigned i=0;i<NSITE;i++) if(SITES[i].coop_hooks&&S[i].nslot<8&&readable(v,3)&&!memcmp(v,S[i].orig,3)&&is_tramp(v,(int)i)) S[i].slot[S[i].nslot++]=(void**)a; }
            a=re; } } }

/* put the held hooks of site i in; called with cs held, after FFB Co-op is done */
static void apply(int i){
    if(!S[i].n) return;
    if(!SITES[i].coop_hooks){
        for(int k=0;k<S[i].n;k++){ Held *h=&S[i].h[k]; void *t=0; if(h->fn) retarget(h->thunk,gate(h->thunk));
            if(h->fn&&rInstall(SITES[i].rva,h->stolen,h->fn,&t,h->pri,h->owner)&&t) retarget(h->thunk,t);
            else if(h->fn) retarget(h->thunk,game+SITES[i].rva),rLog(ME,"%s: late hook for %s FAILED, that feature is off",SITES[i].name,h->owner);
            if(h->fn&&t) rLog(ME,"%s: %s hooked after co-op",SITES[i].name,h->owner);
            h->fn=0; }
        return; }
    if(!S[i].nslot){ rLog(ME,"%s: co-op's original pointer not found, %d mod hook(s) left out",SITES[i].name,S[i].n); return; }
    /* lowest priority number runs first, as Mewjector orders a chain */
    for(int a=0;a<S[i].n;a++) for(int b=a+1;b<S[i].n;b++) if(S[i].h[b].pri<S[i].h[a].pri){ Held t=S[i].h[a]; S[i].h[a]=S[i].h[b]; S[i].h[b]=t; }
    if(!S[i].inner) S[i].inner=*S[i].slot[0];
    for(int k=S[i].n-1;k>=0;k--) retarget(S[i].h[k].thunk,k==S[i].n-1?S[i].inner:S[i].h[k+1].fn);
    void *first=S[i].h[0].fn;
    if(SITES[i].rva==0x8E2A30&&S[i].n==1){ turn_orig=S[i].inner; turn_mod=first; retarget(S[i].h[0].thunk,(void*)turn_next); first=(void*)turn_hook; }
    for(int k=0;k<S[i].nslot;k++) InterlockedExchangePointer(S[i].slot[k],first);
    for(int k=0;k<S[i].n;k++) rLog(ME,"%s: %s chained inside co-op's hook (%d of %d, %d pointer(s))",SITES[i].name,S[i].h[k].owner,k+1,S[i].n,S[i].nslot); }

static int my_install(uint64_t rva,int stolen,void *fn,void **tramp,int pri,const char *owner){
    int i=site_of(rva);
    if(i<0||!fn||!tramp) return rInstall(rva,stolen,fn,tramp,pri,owner);
    EnterCriticalSection(&cs);
    if(S[i].n>=MAXH){ LeaveCriticalSection(&cs); rLog(ME,"%s: too many hooks, %s refused",SITES[i].name,owner?owner:"?"); return 0; }
    Held *h=&S[i].h[S[i].n++]; h->fn=fn; h->stolen=stolen; h->pri=pri; h->owner=owner?owner:"?"; h->thunk=jmp_thunk(game+rva); *tramp=h->thunk;
    if(done) apply(i); else rLog(ME,"%s (RVA 0x%X): %s held until co-op has hooked",SITES[i].name,(unsigned)rva,h->owner);
    LeaveCriticalSection(&cs); return 1; }
static int my_query(uint64_t rva){ int i=site_of(rva); return rQuery(rva)+(i>=0&&(SITES[i].coop_hooks||!done)?S[i].n:0); }

static int patch_iat(uint8_t *game,const char *dll,const char *fn,void *to,void **old){
    IMAGE_NT_HEADERS *nt=(void*)(game+((IMAGE_DOS_HEADER*)game)->e_lfanew); DWORD r=nt->OptionalHeader.DataDirectory[1].VirtualAddress;
    for(IMAGE_IMPORT_DESCRIPTOR *d=(void*)(game+r);d->Name;d++){ if(lstrcmpiA((char*)game+d->Name,dll)||!d->OriginalFirstThunk) continue;
        IMAGE_THUNK_DATA *o=(void*)(game+d->OriginalFirstThunk),*t=(void*)(game+d->FirstThunk);
        for(;o->u1.AddressOfData;o++,t++){ if(IMAGE_SNAP_BY_ORDINAL(o->u1.Ordinal)) continue;
            if(strcmp((char*)((IMAGE_IMPORT_BY_NAME*)(game+o->u1.AddressOfData))->Name,fn)) continue;
            DWORD p; if(!VirtualProtect(&t->u1.Function,8,PAGE_READWRITE,&p)) return 0;
            *old=(void*)t->u1.Function; t->u1.Function=(ULONGLONG)to; VirtualProtect(&t->u1.Function,8,p,&p); return 1; } }
    return 0; }
/* FFB Co-op fingerprints every file in a mod folder and refuses a peer whose folders differ. These
 * are written by the mods themselves at run time, so they never match on two PCs: leave them out of
 * FFB Co-op's folder listing. Every other file is still compared. */
static const wchar_t *const GENERATED[]={ L"SoloLeveling.log", L"CollarMenuExtender_State.ini",
    L"cat_part_ranges.tsv", L"item_frame_ranges.tsv" /* MewCatPartFramework adds lines at every launch */ };
typedef BOOL (WINAPI *NextFn)(HANDLE,LPWIN32_FIND_DATAW); static NextFn rNext;
static BOOL WINAPI my_next(HANDLE h,LPWIN32_FIND_DATAW d){
    for(;;){ if(!rNext(h,d)) return FALSE; int skip=0;
        for(unsigned i=0;i<sizeof GENERATED/sizeof*GENERATED;i++) if(!lstrcmpiW(d->cFileName,GENERATED[i])) skip=1;
        if(!skip) return TRUE; } }
#ifdef FPTEST   /* test build only: FFB Co-op v142.1's own folder fingerprint, with and without the filter */
typedef struct { wchar_t *p; uint64_t pad, len, cap; } WStr;
static void fptest(HMODULE co){ static const wchar_t *const D[]={L"Solo Leveling",L"Collar Menu Extender",L"Co-op Compat"};
    for(int i=0;i<3;i++){ static wchar_t b[300]; WStr w={b,0,0,299}; uint32_t n=0; uint64_t z=0;
        w.len=(uint64_t)wsprintfW(b,L"Mewtator\\mods\\%s",D[i]);
        uint64_t f=((uint64_t(*)(WStr*,uint32_t*,uint64_t*))((uint8_t*)co+0x56310))(&w,&n,&z);
        rLog(ME,"FPTEST %d: %u files, %u bytes, %08X%08X",i,n,(unsigned)z,(unsigned)(f>>32),(unsigned)f); } }
#endif

static void flush(void){
    static DWORD next; static int logged; if(done||GetCurrentThreadId()!=main_tid) return;
    DWORD now=GetTickCount(); if(now<next) return; next=now+20;
    HMODULE co=GetModuleHandleA("mewcoop.dll"); if(!co) return;
    if(lifted||!is_jmp(game+LAST_COOP_HOOK)) return;
    EnterCriticalSection(&cs);
    find_slots(co); int ok=1; for(unsigned i=0;i<NSITE;i++) if(SITES[i].coop_hooks&&!S[i].nslot) ok=0;
    if(!ok&&logged++<100){ LeaveCriticalSection(&cs); return; }     /* give it ~2 s, then go on with what is there */
#ifdef FPTEST
    fptest(co);
#endif
    if(!patch_iat((uint8_t*)co,"KERNEL32.dll","FindNextFileW",(void*)my_next,(void**)&rNext)) rLog(ME,"WARNING: could not leave the mods' own log files out of co-op's mod check; a friend may be refused");
#ifdef FPTEST
    fptest(co);
#endif
    done=1; rLog(ME,"co-op has finished hooking; putting the held mod hooks in");
    for(unsigned i=0;i<NSITE;i++){ const uint8_t *b=game+SITES[i].rva;
        rLog(ME,"  %s: bytes now %02X %02X %02X %02X %02X, co-op pointers %d",SITES[i].name,b[0],b[1],b[2],b[3],b[4],S[i].nslot); apply((int)i); }
    LeaveCriticalSection(&cs); }

typedef BOOL (WINAPI *PeekFn)(LPMSG,HWND,UINT,UINT,UINT); static PeekFn rPeek;
static BOOL WINAPI my_peek(LPMSG m,HWND w,UINT a,UINT b,UINT f){ if(!done) flush(); return rPeek(m,w,a,b,f); }

static int patch_export(HMODULE m,const char *fn,void *to){
    uint8_t *b=(uint8_t*)m; IMAGE_NT_HEADERS *nt=(void*)(b+((IMAGE_DOS_HEADER*)b)->e_lfanew);
    IMAGE_EXPORT_DIRECTORY *e=(void*)(b+nt->OptionalHeader.DataDirectory[0].VirtualAddress);
    DWORD *n=(void*)(b+e->AddressOfNames),*f=(void*)(b+e->AddressOfFunctions); WORD *o=(void*)(b+e->AddressOfNameOrdinals);
    for(DWORD i=0;i<e->NumberOfNames;i++) if(!strcmp((char*)b+n[i],fn)){ DWORD p; uint8_t *t=jmp_thunk(to);
        if(t<b||(uint64_t)(t-b)>0xFFFFFFFFu||!VirtualProtect(&f[o[i]],4,PAGE_READWRITE,&p)) return 0;
        f[o[i]]=(DWORD)(t-b); VirtualProtect(&f[o[i]],4,p,&p); return 1; }
    return 0; }

static void start(void){
    char v[8]; HMODULE mj=GetModuleHandleA("version.dll"); if(!mj) return;
    rInstall=(InstallFn)GetProcAddress(mj,"MJ_InstallHook"); rQuery=(QueryFn)GetProcAddress(mj,"MJ_QueryHook"); rLog=(LogFn)GetProcAddress(mj,"MJ_Log");
    if(!rInstall||!rQuery||!rLog) return;
    if(!GetEnvironmentVariableA("MEWCOOP_COMPAT",v,sizeof v)||v[0]!='1'){ rLog(ME,"not a co-op launch, nothing to do"); return; }
    game=(uint8_t*)GetModuleHandleA(0); IMAGE_NT_HEADERS *nt=(void*)(game+((IMAGE_DOS_HEADER*)game)->e_lfanew);
    if(nt->FileHeader.TimeDateStamp!=GAME_STAMP){ rLog(ME,"this game version (%08X) is not the one this was made for; mods are not held back",(unsigned)nt->FileHeader.TimeDateStamp); return; }
    if(!read_orig()){ rLog(ME,"could not read the game exe; mods are not held back"); return; }
    for(uint8_t *a=(uint8_t*)(((uintptr_t)mj+0x100000)&~(uintptr_t)0xFFFF);a<(uint8_t*)mj+0x7FFF0000u&&!pool;a+=0x10000) pool=VirtualAlloc(a,0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE);
    if(!pool){ rLog(ME,"no memory near Mewjector; mods are not held back"); return; }
    InitializeCriticalSection(&cs); main_tid=GetCurrentThreadId();
    if(!patch_iat(game,"USER32.dll","PeekMessageW",(void*)my_peek,(void**)&rPeek)){ rLog(ME,"could not hook the message loop; mods are not held back"); return; }
    int nl=0; for(unsigned i=0;i<NSITE;i++){ uint8_t *q=game+SITES[i].rva; if(!memcmp(q,S[i].orig,16)) continue;
        if(!is_jmp(q)||!GetModuleHandleA("mewcoop.dll")){ rLog(ME,"WARNING: %s does not have its original bytes; this DLL must load first",SITES[i].name); continue; }
        memcpy(S[i].coop,q,16); if(put(q,S[i].orig)){ S[i].lifted=1; nl++; } }
    if(nl) lifted=1;
    rLog(ME,nl?"co-op hooked first: %d of its hooks lifted while the mods load":"the mods load before co-op (%d lifted)",nl);
    int a=patch_export(mj,"MJ_InstallHook",(void*)my_install),b=patch_export(mj,"MJ_QueryHook",(void*)my_query);
    rLog(ME,"1.2 ready: holding back hooks on %d functions co-op needs%s",(int)NSITE,a&&b?"":" -- FAILED, Mewjector's exports could not be changed"); }

BOOL WINAPI DllMain(HINSTANCE h,DWORD r,LPVOID x){ (void)x; if(r==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); start(); } return TRUE; }
