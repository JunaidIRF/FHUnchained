/* nonet.c (included by version_proxy.c): start and play with no network adapter at all.
 *
 * offline.ini [lan] nonetworkadapter=1, off by default. With every adapter disabled or unplugged the game
 * stops at the start with "The Ethernet cable has been disconnected": SystemStateManager (FUN_1407a8ed0,
 * every half second, so also when the cable is pulled while playing) wants one adapter whose address is not
 * 0.0.0.0 in GetAdaptersInfo. Other places that need an adapter:
 *   - FUN_141ec1aac (GetAdaptersAddresses, loopback left out): its caller FUN_141ed9750 reads the first
 *     address without checking that there is one
 *   - FUN_140661f94 (gethostbyname of this PC's name): reads the result without checking it
 *   - Storm's peer address list (GetUnicastIpAddressTable): may be empty; a match on one PC sends nothing to
 *     its own address
 * So when, and only when, there is no usable adapter these answer with this PC's own loopback address
 * (127.0.0.1). With an adapter up the answers are Windows' own, also with the setting on.
 *
 * [lan] test_no_adapter=1 (for testing, not in any menu): the game is told there are no adapters although there
 * are, like a PC with all of them disabled. Without nonetworkadapter=1 it shows the game's error. */
typedef ULONG (WINAPI *pfn_GetAdaptersInfo)(PIP_ADAPTER_INFO, PULONG);
typedef ULONG (WINAPI *pfn_GetAdaptersAddresses)(ULONG, ULONG, PVOID, PIP_ADAPTER_ADDRESSES, PULONG);
typedef struct hostent *(WSAAPI *pfn_gethostbyname)(const char *);
static pfn_GetAdaptersInfo orig_GetAdaptersInfo;
static pfn_GetAdaptersAddresses orig_GetAdaptersAddresses;
static pfn_gethostbyname orig_gethostbyname;
static int g_nonet;            /* [lan] nonetworkadapter */
static int g_nonet_test;       /* [lan] test_no_adapter */
static volatile LONG g_nonet_state = -1;   /* last seen by the half-second check: 1 = stand-in used, 0 = real adapter */

static ULONG WINAPI hooked_GetAdaptersInfo(PIP_ADAPTER_INFO info, PULONG len) {
    ULONG room = len ? *len : 0;
    ULONG r = g_nonet_test ? ERROR_NO_DATA : orig_GetAdaptersInfo(info, len);
    if (r == ERROR_BUFFER_OVERFLOW || !g_nonet || !len) return r;
    if (r == NO_ERROR)
        for (PIP_ADAPTER_INFO a = info; a; a = a->Next)
            for (PIP_ADDR_STRING s = &a->IpAddressList; s; s = s->Next)
                if (strcmp(s->IpAddress.String, "0.0.0.0")) {      /* the game's own check */
                    if (InterlockedExchange(&g_nonet_state, 0) == 1) conlog("~ lan: a network adapter is up again");
                    return r;
                }
    if (!info || room < sizeof(*info)) { *len = sizeof(*info); return ERROR_BUFFER_OVERFLOW; }
    memset(info, 0, sizeof(*info));
    strcpy(info->AdapterName, "offline");
    strcpy(info->Description, "No network adapter");
    info->Type = MIB_IF_TYPE_ETHERNET;
    info->AddressLength = 6;
    info->Address[0] = 2;                                          /* 02:... = an address nobody's hardware has */
    info->Address[5] = 1;
    strcpy(info->IpAddressList.IpAddress.String, "127.0.0.1");
    strcpy(info->IpAddressList.IpMask.String, "255.0.0.0");
    strcpy(info->GatewayList.IpAddress.String, "0.0.0.0");
    strcpy(info->GatewayList.IpMask.String, "0.0.0.0");
    if (InterlockedExchange(&g_nonet_state, 1) != 1)
        conlog("~ lan: no network adapter: going on without one (offline.ini [lan] nonetworkadapter=1)");
    return NO_ERROR;
}

static ULONG WINAPI hooked_GetAdaptersAddresses(ULONG fam, ULONG flags, PVOID res, PIP_ADAPTER_ADDRESSES buf, PULONG len) {
    struct stand_in { IP_ADAPTER_ADDRESSES a; IP_ADAPTER_UNICAST_ADDRESS u; struct sockaddr_in sa; WCHAR none[2]; char name[8]; };
    ULONG room = len ? *len : 0;
    ULONG r = orig_GetAdaptersAddresses(fam, flags, res, buf, len);
    if (r == NO_ERROR && g_nonet_test) {                           /* keep only the loopback adapter */
        PIP_ADAPTER_ADDRESSES a = buf;
        while (a && a->IfType != IF_TYPE_SOFTWARE_LOOPBACK) a = a->Next;
        if (a) { if (a != buf) *buf = *a; buf->Next = NULL; }
        else r = ERROR_NO_DATA;
    }
    if ((r != NO_ERROR && r != ERROR_NO_DATA) || !g_nonet || !len || (fam != AF_UNSPEC && fam != AF_INET)) return r;
    if (r == NO_ERROR)
        for (PIP_ADAPTER_ADDRESSES a = buf; a; a = a->Next)
            for (PIP_ADAPTER_UNICAST_ADDRESS u = a->FirstUnicastAddress; u; u = u->Next)
                if (a->IfType != IF_TYPE_SOFTWARE_LOOPBACK && u->Address.lpSockaddr && u->Address.lpSockaddr->sa_family == AF_INET)
                    return r;
    if (!buf || room < sizeof(struct stand_in)) { *len = sizeof(struct stand_in); return ERROR_BUFFER_OVERFLOW; }
    struct stand_in *s = (struct stand_in *)buf;
    memset(s, 0, sizeof(*s));
    s->a.Length = sizeof(s->a);
    strcpy(s->name, "offline");
    s->a.AdapterName = s->name;
    s->a.FirstUnicastAddress = &s->u;
    s->a.DnsSuffix = s->a.Description = s->a.FriendlyName = s->none;
    s->a.IfType = IF_TYPE_ETHERNET_CSMACD;
    s->a.OperStatus = IfOperStatusUp;
    s->a.Mtu = 1500;
    s->u.Length = sizeof(s->u);
    s->u.Address.lpSockaddr = (struct sockaddr *)&s->sa;
    s->u.Address.iSockaddrLength = sizeof(s->sa);
    s->sa.sin_family = AF_INET;
    s->sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return NO_ERROR;
}

static struct hostent *WSAAPI hooked_gethostbyname(const char *name) {
    struct hostent *h = orig_gethostbyname(name);
    char me[256];
    if (!h && g_nonet && name && gethostname(me, sizeof(me)) == 0 && !_stricmp(me, name)) h = orig_gethostbyname("127.0.0.1");
    return h;
}

/* test_no_adapter: the unicast table with only 127.0.0.1 left */
static void nonet_test_table(PMIB_UNICASTIPADDRESS_TABLE t) {
    DWORD n = 0;
    for (DWORD i = 0; i < t->NumEntries; i++)
        if (t->Table[i].Address.si_family == AF_INET && t->Table[i].Address.Ipv4.sin_addr.s_addr == htonl(INADDR_LOOPBACK))
            t->Table[n++] = t->Table[i];
    t->NumEntries = n;
}

static int ini_flag(const char *sec, const char *key, const char *path) {
    char v[16] = "";
    GetPrivateProfileStringA(sec, key, "", v, sizeof(v), path);
    return v[0] == '1' || !_stricmp(v, "true") || !_stricmp(v, "on") || !_stricmp(v, "yes");
}

/* After lan_ini_load (offline.ini exists then). */
static void nonet_init(HMODULE game) {
    char path[MAX_PATH];
    offline_ini_path(path);
    g_nonet = ini_flag("lan", "nonetworkadapter", path);
    g_nonet_test = ini_flag("lan", "test_no_adapter", path);
    if (!g_nonet && !g_nonet_test) return;                         /* off: the game's own network calls stay untouched */
    int a = hook_iat(game, "IPHLPAPI.DLL", "GetAdaptersInfo", (void *)hooked_GetAdaptersInfo, (void **)&orig_GetAdaptersInfo);
    int b = hook_iat(game, "IPHLPAPI.DLL", "GetAdaptersAddresses", (void *)hooked_GetAdaptersAddresses, (void **)&orig_GetAdaptersAddresses);
    int c = hook_ws2_ordinal(game, 52, (void *)hooked_gethostbyname, (void **)&orig_gethostbyname);
    patch_log("LAN: nonetworkadapter=%d test=%d hooks %d%d%d\n", g_nonet, g_nonet_test, a, b, c);
}
