/* dp4com.c -- dp4.c as an IDirectPlay4A object, for a 32-bit Windows program. Only what a game needs that uses no
 * groups, lobby or player data; every other method says DPERR_UNSUPPORTED, with its number in the log. */
#include "dp4com.h"
#include <objbase.h>
#include <stdio.h>
#include <string.h>

static const GUID AID_TOTAL = { 0x1318f560, 0x912c, 0x11d0, { 0x9d, 0xaa, 0, 0xa0, 0xc9, 0x0a, 0x43, 0xcb } };
static const GUID AID_PROVIDER = { 0x07d916c0, 0xe0af, 0x11cf, { 0x9c, 0x4e, 0, 0xa0, 0xc9, 0x05, 0x42, 0x5e } };
static const GUID AID_INET = { 0xc4a54da0, 0xe0af, 0x11cf, { 0x9c, 0x4e, 0, 0xa0, 0xc9, 0x05, 0x42, 0x5e } };
static const GUID SP_TCPIP = { 0x36e95ee0, 0x8577, 0x11cf, { 0x96, 0x0c, 0, 0x80, 0xc7, 0x53, 0x4e, 0x82 } };
static uint8_t* chunk(uint8_t* p, const GUID* g, const void* data, DWORD n) {
    memcpy(p, g, 16); memcpy(p + 16, &n, 4); memcpy(p + 20, data, n);
    return p + 20 + n;
}
DWORD dp4_com_address(void* out, DWORD room, const char* host) {
    DWORD n = (DWORD)strlen(host) + 1, total = 24 + 36 + 20 + n;
    if (room < total) return 0;
    uint8_t* p = chunk((uint8_t*)out, &AID_TOTAL, &total, 4);
    chunk(chunk(p, &AID_PROVIDER, &SP_TCPIP, 16), &AID_INET, host, n);
    return total;
}

/* ---- the object ---- */
typedef struct { dp4_iface i; LONG refs; dp4* g; } obj;
#define G ((obj*)self)->g
static const GUID IID_UNK = { 0, 0, 0, { 0xc0, 0, 0, 0, 0, 0, 0, 0x46 } };
static const GUID IID_4A = { 0x0ab1c531, 0x4745, 0x11d1, { 0xa7, 0xa1, 0, 0, 0xf8, 0x03, 0xab, 0xfc } };
static HRESULT WINAPI o_QueryInterface(dp4_iface* self, const GUID* iid, void** out) {
    if (!memcmp(iid, &IID_UNK, 16) || !memcmp(iid, &IID_4A, 16)) { InterlockedIncrement(&((obj*)self)->refs); *out = self; return S_OK; }
    *out = NULL; return E_NOINTERFACE;
}
static ULONG WINAPI o_AddRef(dp4_iface* self) { return (ULONG)InterlockedIncrement(&((obj*)self)->refs); }
static ULONG WINAPI o_Release(dp4_iface* self) { LONG n = InterlockedDecrement(&((obj*)self)->refs); if (!n) { dp4_free(G); HeapFree(GetProcessHeap(), 0, self); } return (ULONG)n; }
static HRESULT WINAPI o_Close(dp4_iface* self) { dp4_close(G); return S_OK; }
static HRESULT WINAPI o_CreatePlayer(dp4_iface* self, DWORD* id, DPNAMES* n, HANDLE event, void* data, DWORD size, DWORD flags) {
    uint32_t v = 0; HRESULT hr; if (event || (data && size)) return DP4_UNSUPPORTED;
    hr = (HRESULT)dp4_create_player(G, &v, n ? n->short_name : NULL, n ? n->long_name : NULL, flags); if (!hr) *id = v; return hr;
}
static HRESULT WINAPI o_DestroyPlayer(dp4_iface* self, DWORD id) { return (HRESULT)dp4_destroy_player(G, id); }
static HRESULT WINAPI o_EnumPlayers(dp4_iface* self, GUID* instance, dp_players_cb cb, void* ctx, DWORD flags) {
    dp4_player* mine = (dp4_player*)HeapAlloc(GetProcessHeap(), 0, 64 * sizeof *mine); int n = dp4_players(G, mine, 64); (void)instance; (void)flags;
    for (int i = 0; i < n; i++) { DPNAMES nm = { sizeof nm, 0, mine[i].has_short ? mine[i].short_name : NULL, mine[i].has_long ? mine[i].long_name : NULL }; if (!cb(mine[i].id, 1, &nm, mine[i].flags, ctx)) break; }
    HeapFree(GetProcessHeap(), 0, mine); return S_OK;
}
static HRESULT WINAPI o_EnumSessions(dp4_iface* self, DPDESC* d, DWORD timeout, dp_sessions_cb cb, void* ctx, DWORD flags) {
    if (flags & 0x20) { dp4_ask(G, NULL, 0, 0); return S_OK; }              /* DPENUMSESSIONS_STOPASYNC */
    dp4_ask(G, (const dp4_guid*)&d->app, flags, 1);
    if (!(flags & 0x10)) { Sleep(timeout ? timeout : 1000); dp4_ask(G, NULL, 0, 0); }
    dp4_session s[32]; int n = dp4_sessions(G, s, 32);
    for (int i = 0; i < n; i++) { DPDESC o; DWORD t = timeout; memcpy(&o, &s[i].d, sizeof o); o.name = s[i].name; o.password = NULL; if (!cb(&o, &t, 0, ctx)) return S_OK; }
    DWORD t = timeout; cb(NULL, &t, 1, ctx);                                 /* DPESC_TIMEDOUT */
    return S_OK;
}
static HRESULT WINAPI o_GetMessageCount(dp4_iface* self, DWORD id, DWORD* n) { *n = (DWORD)dp4_waiting(G, id); return S_OK; }
static HRESULT WINAPI o_GetSessionDesc(dp4_iface* self, void* out, DWORD* size) {
    dp4_session s; HRESULT hr = (HRESULT)dp4_get_desc(G, &s); if (hr) return hr;
    DWORD need = 80 + (DWORD)strlen(s.name) + 1, room = out ? *size : 0; *size = need; if (room < need) return (HRESULT)DP4_TOOSMALL;
    memcpy(out, &s.d, 80); ((DPDESC*)out)->name = (char*)out + 80; ((DPDESC*)out)->password = NULL; memcpy((char*)out + 80, s.name, need - 80); return S_OK;
}
static HRESULT WINAPI o_SetSessionDesc(dp4_iface* self, DPDESC* d, DWORD flags) { (void)flags; return (HRESULT)dp4_set_desc(G, (const dp4_desc*)d, d->name); }
static HRESULT WINAPI o_Open(dp4_iface* self, DPDESC* d, DWORD flags) { return (HRESULT)((flags & 2) ? dp4_host(G, (const dp4_desc*)d, d->name) : dp4_join(G, (const dp4_guid*)&d->instance)); }
static HRESULT WINAPI o_Receive(dp4_iface* self, DWORD* from, DWORD* to, DWORD flags, void* data, DWORD* size) {
    if (flags & 6) return DP4_UNSUPPORTED;                                  /* for one player only: nobody asks for that */
    uint32_t f, t, n = *size; HRESULT hr = (HRESULT)dp4_receive(G, &f, &t, flags & 8, data, (uint32_t)(uintptr_t)data, &n);
    if (hr != (HRESULT)DP4_NOMESSAGES) { *from = f; *to = t; *size = n; }
    return hr;
}
static HRESULT WINAPI o_Send(dp4_iface* self, DWORD from, DWORD to, DWORD flags, void* data, DWORD size) { return (HRESULT)dp4_send(G, from, to, flags, data, size); }
static HRESULT WINAPI o_SendEx(dp4_iface* self, DWORD from, DWORD to, DWORD flags, void* data, DWORD size, DWORD pri, DWORD timeout, void* ctx, DWORD* id) {
    (void)pri; (void)timeout; (void)ctx; if (id) *id = 0; return (HRESULT)dp4_send(G, from, to, flags, data, size);
}
static HRESULT WINAPI o_EnumConnections(dp4_iface* self, const GUID* app, dp_connections_cb cb, void* ctx, DWORD flags) {
    uint8_t a[128]; DWORD n = dp4_com_address(a, sizeof a, "") - 21; DPNAMES nm = { sizeof nm, 0, "Internet TCP/IP Connection For DirectPlay", NULL }; (void)self; (void)app; (void)flags;
    memcpy(a + 20, &n, 4); cb(&SP_TCPIP, a, n, &nm, 1, ctx); return S_OK;   /* DPCONNECTION_DIRECTPLAY; no address in it */
}
static HRESULT WINAPI o_InitializeConnection(dp4_iface* self, void* conn, DWORD flags) {
    const uint8_t *p = (const uint8_t*)conn, *end; DWORD total; char host[128] = ""; int tcp = 0; (void)flags;
    if (!p || memcmp(p, &AID_TOTAL, 16)) return (HRESULT)DP4_INVALIDPARAMS;
    memcpy(&total, p + 20, 4); end = p + total;
    for (p += 24; p + 20 <= end;) {
        DWORD n; memcpy(&n, p + 16, 4); if (n > (DWORD)(end - p - 20)) break;
        if (!memcmp(p, &AID_PROVIDER, 16) && n == 16) tcp = !memcmp(p + 20, &SP_TCPIP, 16);
        if (!memcmp(p, &AID_INET, 16)) { if (n >= sizeof host) n = sizeof host - 1; memcpy(host, p + 20, n); host[n] = 0; memcpy(&n, p + 16, 4); }
        p += 20 + n;
    }
    if (!tcp) return (HRESULT)0x8877005Au;                                  /* DPERR_UNAVAILABLE: IPX, modem, cable */
    dp4_address(G, host); return S_OK;
}
#define NO(k, args) static HRESULT WINAPI no_##k args { (void)self; fprintf(stderr, "[dp4] method %d of IDirectPlay4 is not made\n", k); return (HRESULT)DP4_UNSUPPORTED; }
#define P1 dp4_iface* self
#define A(x) , DWORD x
NO(3, (P1 A(a) A(b))) NO(5, (P1 A(a) A(b) A(c) A(d) A(e))) NO(7, (P1 A(a) A(b))) NO(8, (P1 A(a))) NO(10, (P1 A(a) A(b) A(c) A(d) A(e))) NO(11, (P1 A(a) A(b) A(c) A(d)))
NO(14, (P1 A(a) A(b))) NO(15, (P1 A(a) A(b) A(c) A(d))) NO(16, (P1 A(a) A(b) A(c))) NO(18, (P1 A(a) A(b) A(c))) NO(19, (P1 A(a) A(b) A(c))) NO(20, (P1 A(a) A(b) A(c) A(d))) NO(21, (P1 A(a) A(b) A(c)))
NO(23, (P1 A(a))) NO(27, (P1 A(a) A(b) A(c) A(d))) NO(28, (P1 A(a) A(b) A(c))) NO(29, (P1 A(a) A(b) A(c) A(d))) NO(30, (P1 A(a) A(b) A(c)))
NO(32, (P1 A(a) A(b))) NO(33, (P1 A(a) A(b) A(c) A(d) A(e) A(f))) NO(34, (P1 A(a) A(b))) NO(36, (P1 A(a) A(b) A(c) A(d) A(e))) NO(37, (P1 A(a) A(b) A(c) A(d)))
NO(39, (P1 A(a) A(b) A(c) A(d))) NO(40, (P1 A(a) A(b) A(c) A(d))) NO(41, (P1 A(a) A(b) A(c))) NO(42, (P1 A(a) A(b))) NO(43, (P1 A(a) A(b))) NO(44, (P1 A(a) A(b))) NO(45, (P1 A(a) A(b) A(c) A(d))) NO(46, (P1 A(a) A(b)))
NO(47, (P1 A(a) A(b))) NO(48, (P1 A(a) A(b))) NO(50, (P1 A(a) A(b) A(c) A(d) A(e))) NO(51, (P1 A(a) A(b))) NO(52, (P1 A(a) A(b) A(c)))
static const dp4_vtbl VT = { o_QueryInterface, o_AddRef, o_Release, no_3, o_Close, no_5, o_CreatePlayer, no_7, no_8, o_DestroyPlayer, no_10, no_11, o_EnumPlayers, o_EnumSessions, (void*)no_14, no_15, no_16, o_GetMessageCount,
    no_18, no_19, no_20, (void*)no_21, o_GetSessionDesc, no_23, o_Open, o_Receive, o_Send, no_27, no_28, no_29, no_30, o_SetSessionDesc, no_32, no_33, no_34, o_EnumConnections, no_36, no_37, o_InitializeConnection,
    no_39, no_40, no_41, no_42, no_43, no_44, no_45, no_46, no_47, no_48, o_SendEx, no_50, no_51, no_52 };
HRESULT dp4_com_create(void** out) {
    obj* o = (obj*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *o); *out = o; if (!o) return E_OUTOFMEMORY;
    o->i.v = &VT; o->refs = 1; o->g = dp4_new(); return S_OK;
}

/* ---- the lobby ---- */
typedef struct { const void* const* v; LONG refs; } lobby;
static const GUID IID_L3A = { 0x2db72491, 0x652c, 0x11d1, { 0xa7, 0xa8, 0, 0, 0xf8, 0x03, 0xab, 0xfc } };
static const GUID CLASS_PLAY = { 0xd1eb6d20, 0x8923, 0x11d0, { 0x9d, 0x97, 0, 0xa0, 0xc9, 0x0a, 0x43, 0xcb } };
static const GUID CLASS_LOBBY = { 0x2fe8f810, 0xb2a5, 0x11d0, { 0xa7, 0x87, 0, 0, 0xf8, 0x03, 0xab, 0xfc } };
#define NOTLOBBIED ((HRESULT)0x8877042Eu)
static HRESULT WINAPI l_QueryInterface(lobby* l, const GUID* iid, void** out) { if (!memcmp(iid, &IID_UNK, 16) || !memcmp(iid, &IID_L3A, 16)) { InterlockedIncrement(&l->refs); *out = l; return S_OK; } *out = NULL; return E_NOINTERFACE; }
static ULONG WINAPI l_AddRef(lobby* l) { return (ULONG)InterlockedIncrement(&l->refs); }
static ULONG WINAPI l_Release(lobby* l) { LONG n = InterlockedDecrement(&l->refs); if (!n) HeapFree(GetProcessHeap(), 0, l); return (ULONG)n; }
static HRESULT WINAPI l_CreateAddress(lobby* l, const GUID* sp, const GUID* type, const void* data, DWORD n, void* addr, DWORD* size) {
    uint8_t b[256]; char host[128]; DWORD need; (void)l;
    if (memcmp(sp, &SP_TCPIP, 16) || memcmp(type, &AID_INET, 16)) return DP4_UNSUPPORTED;
    if (n >= sizeof host) return (HRESULT)DP4_INVALIDPARAMS;
    memcpy(host, data, n); host[n] = 0; need = dp4_com_address(b, sizeof b, host);
    if (!addr || *size < need) { *size = need; return (HRESULT)DP4_TOOSMALL; }
    memcpy(addr, b, need); *size = need; return S_OK;
}
static HRESULT WINAPI l_1(lobby* l, DWORD a) { (void)l; (void)a; return NOTLOBBIED; }
static HRESULT WINAPI l_2(lobby* l, DWORD a, DWORD b) { (void)l; (void)a; (void)b; return DP4_UNSUPPORTED; }
static HRESULT WINAPI l_3(lobby* l, DWORD a, DWORD b, DWORD c) { (void)l; (void)a; (void)b; (void)c; return NOTLOBBIED; }
static HRESULT WINAPI l_4(lobby* l, DWORD a, DWORD b, DWORD c, DWORD d) { (void)l; (void)a; (void)b; (void)c; (void)d; return NOTLOBBIED; }
static HRESULT WINAPI l_5(lobby* l, DWORD a, DWORD b, DWORD c, DWORD d, DWORD e) { (void)l; (void)a; (void)b; (void)c; (void)d; (void)e; return NOTLOBBIED; }
/* Connect, CreateAddress, EnumAddress, EnumAddressTypes, EnumLocalApplications, GetConnectionSettings, ReceiveLobbyMessage, RunApplication, SendLobbyMessage,
 * SetConnectionSettings, SetLobbyMessageEvent, CreateCompoundAddress, ConnectEx, RegisterApplication, UnregisterApplication, WaitForConnectionSettings */
static const void* const LT[] = { l_QueryInterface, l_AddRef, l_Release, l_3, l_CreateAddress, l_4, l_4, l_3, l_3, l_5, l_4, l_4, l_3, l_3, l_4, l_4, l_2, l_2, l_1 };
HRESULT dp4_com_lobby(void** out) { lobby* l = (lobby*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *l); *out = l; if (!l) return E_OUTOFMEMORY; l->v = LT; l->refs = 1; return S_OK; }
int dp4_com_class(const GUID* what, void** out, HRESULT* hr) {
    if (!memcmp(what, &CLASS_PLAY, 16)) { *hr = dp4_com_create(out); return 1; }
    if (!memcmp(what, &CLASS_LOBBY, 16)) { *hr = dp4_com_lobby(out); return 1; }
    return 0;
}
