/* The account side: who we are, who else is there, and what is allowed. The connection is Noise_IK with the key of the server ("Tailscale
 * Control Protocol"), and in it HTTP/2: /machine/register once, /machine/map for as long as we run, whose answer never ends. */
static int ctl_fd = -1; static struct ctl { u8 tx[32], rx[32], r[4096]; u32 ntx, nrx, n, got, stream, map, reg_, began; int early; u8 h[9]; u32 hn, left, type, sid, flags; u8 body[2048]; u32 bn; int ok, done; u32 want, have; u8 lh[4]; struct json j; } *ctl_;
#define ctl (*ctl_)	/* early: bytes of the greeting that are still to come */
static u32 ctl_try, ctl_heard, ctl_wait = 2; static char ctl_host[100]; static int ctl_port, ctl_tls, ctl_pid, ctl_out = -1;
static void ctl_end(const char *reason) { if (ctl_fd >= 0) { close(ctl_fd); if (ctl_out != ctl_fd) close(ctl_out), stop_(ctl_pid); } ctl_fd = ctl_out = -1; ctl_try = now() + ctl_wait; ctl_wait = ctl_wait < 120 ? ctl_wait * 2 : 120; if (reason) say_why("%s", reason); }
static int ctl_all(u8 *b, int n) { int k; while (n) { struct pollfd p = { ctl_fd, POLLIN, 0 }; if (poll(&p, 1, 20000) <= 0 || (k = read(ctl_fd, b, n)) <= 0) return -1; b += k; n -= k; } return 0; }
static void count_be(u8 *n, u32 c) { memset(n, 0, 12); be32(n + 8, c); }
static int ctl_say(const void *d_, u32 n)	/* as records of Noise */
{
	const u8 *d = d_; u8 b[3 + 1024 + 16], x[12]; while (n) { u32 k = n > 1024 ? 1024 : n; count_be(x, ctl.ntx++); b[0] = 4; b[1] = (k + 16) >> 8; b[2] = k + 16; seal(b + 3, ctl.tx, x, "", 0, d, k); if (write(ctl_out, b, k + 19) != (int)k + 19) return -1; d += k; n -= k; } return 0;
}
static void frame_head(u8 *h, u32 n, int type, int flags, u32 id) { h[0] = n >> 16; h[1] = n >> 8; h[2] = n; h[3] = type; h[4] = flags; be32(h + 5, id); }
static u32 text_(u8 *b, int name, const char *v) { u32 n = strlen(v); b[0] = name; b[1] = n; memcpy(b + 2, v, n); return n + 2; }	/* a header whose name is in HPACK's table, not kept */
static int ctl_post(const char *where, const char *body)
{
	u8 h[9 + 260]; u32 n = 9, l = strlen(body); char len[12]; ctl.stream = ctl.stream ? ctl.stream + 2 : 1; h[n++] = 0x83; h[n++] = ctl_tls ? 0x87 : 0x86; n += text_(h + n, 4, where); n += text_(h + n, 1, ctl_host); h[n++] = 0x0f; sprintf(len, "%u", (unsigned)l); n += text_(h + n, 13, len); frame_head(h, n - 9, 1, 4, ctl.stream);
	if (ctl_say(h, n)) return -1; frame_head(h, l, 0, 1, ctl.stream); return ctl_say(h, 9) || ctl_say(body, l) ? -1 : (int)ctl.stream;
}
static int hostinfo(char *b, int n) { char k[65]; (void)k; return snprintf(b, n, "\"Hostinfo\":{\"IPNVersion\":\"1.80.0-picolinux\",\"OS\":\"linux\",\"OSVersion\":\"6.12\",\"Distro\":\"picolinux\",\"DeviceModel\":\"Raspberry Pi Pico 2 W\",\"GoArch\":\"arm\",\"Hostname\":\"%s\",\"NetInfo\":{\"PreferredDERP\":%d,\"WorkingUDP\":true}}", hostname, home); }
static char *letter(void) { ROOM(char, b, 1400); return b; }
static int ctl_register(void)
{
	char *b = letter(), k[65]; int n; hex(k, me_p, 32); n = snprintf(b, 1100, "{\"Version\":%d,\"NodeKey\":\"nodekey:%s\",", CAPVER, k); if (authkey[0]) n += snprintf(b + n, 1100 - n, "\"Auth\":{\"AuthKey\":\"%s\"},", authkey); if (url[0]) n += snprintf(b + n, 1100 - n, "\"Followup\":\"%s\",", url);
	n += hostinfo(b + n, 1100 - n); b[n++] = '}'; b[n] = 0; ctl.reg_ = ctl_post("/machine/register", b); ctl.bn = 0; ctl.ok = ctl.done = 0; return (int)ctl.reg_ < 0;
}
static int ctl_map(int stream)	/* stream: tell us everything, now and later; else: this is where we can be found */
{
	char *b = letter(), k[65], d[65]; int n, id; hex(k, me_p, 32); hex(d, disco_p, 32); n = snprintf(b, 1400, "{\"Version\":%d,\"KeepAlive\":true,\"NodeKey\":\"nodekey:%s\",\"DiscoKey\":\"discokey:%s\",\"Stream\":%s,\"OmitPeers\":%s,\"Compress\":\"\",", CAPVER, k, d, stream ? "true" : "false", stream ? "false" : "true");
	if (!stream) { u32 a = local_ip(); n += snprintf(b + n, 1400 - n, "\"Endpoints\":["); if (a) n += snprintf(b + n, 1400 - n, "\"%s:%d\"", ips(a), PORT); if (pub_ip && pub_ip != a) n += snprintf(b + n, 1400 - n, "%s\"%s:%d\"", a ? "," : "", ips(pub_ip), pub_port); n += snprintf(b + n, 1400 - n, "],\"EndpointTypes\":[%s],", a && pub_ip && pub_ip != a ? "1,2" : a ? "1" : pub_ip ? "2" : ""); }
	n += hostinfo(b + n, 1400 - n); b[n++] = '}'; b[n] = 0; id = ctl_post("/machine/map", b); if (stream && id > 0) ctl.map = id, ctl.have = ctl.want = 0, json_start(&ctl.j); return id < 0;
}
/* ---- connecting ---- */
static int server_key(u8 *k)	/* over https, so that it is the right one; from then on everything is encrypted with it */
{ char b[600], *p; int n = get_(server, "/key?v=113", b, sizeof b); if (n < 10 || !(p = strstr(b, "\"publicKey\"")) || !(p = strstr(p, "mkey:"))) { note("the key of %s: %d bytes: %s", server, n, n > 0 ? b : "nothing"); return -1; } return unhex(k, p + 5, 32); }
static void split_server(void) { const char *p = server; ctl_tls = !strncmp(p, "https://", 8); p = strstr(p, "://"); p = p ? p + 3 : server; snprintf(ctl_host, sizeof ctl_host, "%s", p); ctl_host[strcspn(ctl_host, "/")] = 0; }
static int ctl_connect(void)
{
	u8 h[32], ck[32], k[32], k2[32], e[32], pub[32], sk[32], m[101], r[51], t[16]; char a[200], b64[140], name[100]; int n, port; static const char A[] = "Noise_IK_25519_ChaChaPoly_BLAKE2s"; char *c; split_server(); if (server_key(sk)) { ctl_end("the server does not answer"); return -1; }
	hash2(h, A, 33, "", 0); memcpy(ck, h, 32); n = sprintf(a, "Tailscale Control Protocol v%d", CAPVER); hash2(h, h, 32, a, n); hash2(h, h, 32, sk, 32); noise(e, 32); crypto_x25519_public_key(pub, e);
	m[0] = CAPVER >> 8; m[1] = CAPVER; m[2] = 1; m[3] = 0; m[4] = 96; memcpy(m + 5, pub, 32); hash2(h, h, 32, pub, 32); mix(ck, k, e, sk); seal(m + 37, k, NONE, h, 32, mach_p, 32); hash2(h, h, 32, m + 37, 48); mix(ck, k, mach_s, sk); seal(m + 85, k, NONE, h, 32, "", 0); hash2(h, h, 32, m + 85, 16); base64(b64, m, 101);
	strcpy(name, ctl_host); c = strchr(name, ':'); port = c ? atoi(c + 1) : 80; if (c) *c = 0;	/* what goes over it is encrypted already, so port 80 does when the address has no port */
	if (ctl_tls && c) { if (pipe_to(name, port, &ctl_fd, &ctl_out, &ctl_pid)) ctl_fd = -1; } else ctl_fd = ctl_out = connect_(name, port); if (ctl_fd < 0) { ctl_end("the server does not answer"); return -1; }
	n = snprintf(a, sizeof a, "POST /ts2021 HTTP/1.1\r\nHost: %s\r\nUpgrade: tailscale-control-protocol\r\nConnection: upgrade\r\nX-Tailscale-Handshake: ", ctl_host); write(ctl_out, a, n); write(ctl_out, b64, strlen(b64)); write(ctl_out, "\r\nContent-Length: 0\r\n\r\n", 23);
	{ char w[600]; int i = 0; while (i < 599) { if (ctl_all((u8 *)w + i, 1)) { ctl_end("the server ended the connection"); return -1; } i++; if (i > 3 && !memcmp(w + i - 4, "\r\n\r\n", 4)) break; } w[i] = 0; if (strncmp(w, "HTTP/1.1 101", 12)) { note("%s", w); ctl_end("the server does not speak this protocol"); return -1; } }
	if (ctl_all(r, 3) || r[0] != 2 || r[1] || r[2] != 48 || ctl_all(r + 3, 48)) { ctl_end("the server refuses the key of this board"); return -1; }
	hash2(h, h, 32, r + 3, 32); mix(ck, k, e, r + 3); mix(ck, k, mach_s, r + 3); if (unseal(t, k, NONE, h, 32, r + 35, 16)) { ctl_end("the server cannot prove who it is"); return -1; } memset(&ctl, 0, sizeof ctl); kdf(ctl.tx, ctl.rx, NULL, ck, "", 0); crypto_wipe(e, 32); crypto_wipe(k2, 32); ctl.early = -1; ctl.began = ctl_heard = now();
	{ u8 p[24 + 9 + 9 + 13]; memcpy(p, "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n", 24); frame_head(p + 24, 0, 4, 0, 0); frame_head(p + 33, 4, 8, 0, 0); be32(p + 42, 1 << 20); if (ctl_say(p, 46) || ctl_register()) { ctl_end("the server ended the connection"); return -1; } } note("connected to %s", ctl_host); return 0;
}
/* ---- what the server says about the tailnet ---- */
static struct peer pn; static int pn_has; static struct region rn; static int listing, derp_new;
static struct region *regs_new; static int nreg_new;
static int key_of(u8 *k, const char *v) { const char *p = strchr(v, ':'); return p && strlen(p) >= 65 ? unhex(k, p + 1, 32) : -1; }
static void rule(struct json *j, int base)	/* ..[i].SrcIPs[k], ..[i].DstPorts[k].IP, .Ports.First, .Last, IPProto */
{
	static char proto; struct row *w; const char *e; int i = j->index[base]; u32 a; ruled = 1; if (!row_new && !(row_new = malloc(NRULE * sizeof *row_new))) { over = 1; return; } w = &row_new[nrow_new]; if (j->deep == base + 3 && at(j, base + 1, "SrcIPs") && j->text) {
		if (nrow_new == NRULE) { over = 1; return; } memset(w, 0, sizeof *w); w->rule = i; if (!strcmp(j->v, "*")) { nrow_new++; return; } a = dotted(j->v, &e); if (!a && strncmp(j->v, "0.0.0.0", 7)) return; w->net = a; w->mask = ~0u; if (*e == '/') { int b = atoi(e + 1); u8 m[4]; be32(m, b ? ~0u << (32 - b) : 0); w->mask = get32(m); w->net &= w->mask; nrow_new++; }
		else if (*e == '-') { u32 x, y, z, s; u8 t[4]; le32(t, a); x = getbe(t); le32(t, dotted(e + 1, NULL)); y = getbe(t); while (x <= y && nrow_new < NRULE) { for (z = 1; !(x & z) && x + (z * 2 - 1) <= y && z < 0x80000000; z *= 2) ; w = &row_new[nrow_new++]; memset(w, 0, sizeof *w); w->rule = i; be32(t, x); w->net = get32(t); s = ~(z - 1); be32(t, s); w->mask = get32(t); if (x + z < x) break; x += z; } if (x <= y) over = 1; } else nrow_new++; return; }
	if (j->deep == base + 3 && at(j, base + 1, "IPProto")) { int p = atoi(j->v); (void)proto; if (nrow_new < NRULE) { memset(w, 0, sizeof *w); w->rule = i; w->dst = 2; w->proto = p; nrow_new++; } return; }	/* 2: a note about the whole rule, used by rules_done() */
	if (at(j, base + 1, "DstPorts") && nrow_new < NRULE) {
		static u32 net, mask; static int good; static u16 lo; if (at(j, base + 3, "IP") && j->deep == base + 4) { good = 1; if (!strcmp(j->v, "*")) net = mask = 0; else { net = dotted(j->v, &e); if (!net && strncmp(j->v, "0.0.0.0", 7)) good = 0; mask = ~0u; if (good && *e == '/') { int b = atoi(e + 1); u8 m[4]; be32(m, b ? ~0u << (32 - b) : 0); mask = get32(m); net &= mask; } else if (good && *e == '-') good = 0; } }
		else if (at(j, base + 4, "First")) lo = atoi(j->v); else if (at(j, base + 4, "Last") && good) { memset(w, 0, sizeof *w); w->rule = i; w->dst = 1; w->net = net; w->mask = mask; w->lo = lo; w->hi = atoi(j->v); nrow_new++; }
	} else if (at(j, base + 1, "DstPorts")) over = 1;
}
static void rules_done(void)	/* all of them at once. Protocols of a rule go into its rows; with more rules than there is room, what did not fit is not allowed */
{
	int i, k, n = 0; for (i = 0; i < nrow_new; i++) { struct row *w = &row_new[i]; int any = 0; if (w->dst == 2) continue; if (!w->dst) { if (n < NRULE) row[n++] = *w; continue; } for (k = 0; k < nrow_new; k++) if (row_new[k].dst == 2 && row_new[k].rule == w->rule) { any = 1; if (n < NRULE) row[n] = *w, row[n++].proto = row_new[k].proto; } if (!any && n < NRULE) row[n++] = *w; }
	nrow = n; if (over) note("there are more access rules than fit here; what is missing is not allowed"); note("%d lines of access rules", n); free(row_new); row_new = NULL; nrow_new = 0; ruled = over = 0;
}
static void node_value(struct json *j, int b)	/* a node; its fields are at level b */
{
	const char *k = j->key[b]; if (j->deep <= b) return; pn_has = 1; if (j->deep == b + 1) {
		if (!strcmp(k, "ID") || !strcmp(k, "NodeID")) pn.id = strtoul(j->v, NULL, 10); else if (!strcmp(k, "Key")) key_of(pn.key, j->v); else if (!strcmp(k, "DiscoKey")) key_of(pn.disco, j->v); else if (!strcmp(k, "Name")) snprintf(pn.name, sizeof pn.name, "%.*s", (int)strcspn(j->v, "."), j->v), strcmp(j->key[0], "Node") ? 0 : snprintf(my_name, sizeof my_name, "%.*s", (int)strlen(j->v) - (j->v[0] && j->v[strlen(j->v) - 1] == '.'), j->v);
		else if (!strcmp(k, "HomeDERP") || !strcmp(k, "DERPRegion")) pn.derp = atoi(j->v); else if (!strcmp(k, "DERP")) { const char *p = strrchr(j->v, ':'); if (p && !pn.derp) pn.derp = atoi(p + 1); } else if (!strcmp(k, "Online")) pn.online = j->v[0] == 't', pn.ask_at = 1; return; }
	if (!strcmp(k, "Addresses") && !pn.ip) pn.ip = dotted(j->v, NULL); else if (!strcmp(k, "Endpoints") && j->v[0] != '[') { const char *e; u32 a = dotted(j->v, &e); int i; if (a && *e == ':') for (i = 0; i < 4; i++) if (!pn.cip[i]) { pn.cip[i] = a; pn.cport[i] = atoi(e + 1); break; } }
}
static int more_peers(void)	/* room for eight more */
{ struct peer *q; if (npeer >= NPEER || !(q = calloc(npeer + 8, sizeof *q))) return -1; if (peer) { memcpy(q, peer, npeer * sizeof *q); crypto_wipe(peer, npeer * sizeof *q); free(peer); } peer = q; npeer += 8; return 0; }
static void node_done(int patch)
{
	struct peer *p; int i; static const u8 z[32]; if (!pn_has) return; pn_has = 0; p = by_id(pn.id); if (!p && patch) goto out; if (p && memcmp(pn.key, z, 32) && memcmp(pn.key, p->key, 32)) { u32 id = pn.id; forget(p); p = NULL; if (patch) { (void)id; goto out; } }
	if (!p) { if (!pn.ip || !memcmp(pn.key, z, 32)) goto out; for (i = 0; i < npeer && peer[i].used; i++) ; if (i == npeer && more_peers()) { note("no room for %s", pn.name); goto out; } p = &peer[i]; memset(p, 0, sizeof *p); p->id = pn.id; memcpy(p->key, pn.key, 32); p->used = 1; }
	if (pn.ip) p->ip = pn.ip; if (pn.name[0]) memcpy(p->name, pn.name, sizeof p->name); if (memcmp(pn.disco, z, 32) && memcmp(pn.disco, p->disco, 32)) memcpy(p->disco, pn.disco, 32), p->has_box = 0, p->dip = 0; if (pn.derp) p->derp = pn.derp; if (pn.ask_at) p->online = pn.online; for (i = 3; i >= 0; i--) candidate(p, pn.cip[i], pn.cport[i]);
	p->used = listing && !patch ? 2 : p->used; changed = 1;
out:	memset(&pn, 0, sizeof pn);
}
static void value(struct json *j)
{
	struct peer *p; if (ctl.j.deep < 1) return;
	if (at(j, 0, "Peers") || at(j, 0, "PeersChanged")) { if (at(j, 0, "Peers")) listing = 1; if (j->deep > 2) node_value(j, 2); }
	else if (at(j, 0, "PeersChangedPatch")) { if (j->deep > 2) node_value(j, 2); } else if (at(j, 0, "Node")) node_value(j, 1);
	else if (at(j, 0, "PeersRemoved")) { if ((p = by_id(strtoul(j->v, NULL, 10)))) forget(p); }
	else if (at(j, 0, "OnlineChange") || at(j, 0, "PeerSeenChange")) { if (at(j, 0, "OnlineChange") && (p = by_id(strtoul(j->key[1], NULL, 10)))) p->online = j->v[0] == 't', changed = 1; }
	else if (at(j, 0, "PacketFilter")) rule(j, 1); else if (at(j, 0, "PacketFilters") && j->deep > 2) rule(j, 2);
	else if (at(j, 0, "DERPMap") && at(j, 1, "Regions")) { derp_new = 1; if (at(j, 3, "RegionID")) rn.id = atoi(j->v); else if (at(j, 3, "Nodes") && !j->index[4]) { if (at(j, 5, "HostName")) snprintf(rn.host, sizeof rn.host, "%s", j->v); else if (at(j, 5, "IPv4")) rn.ip = dotted(j->v, NULL); else if (at(j, 5, "DERPPort")) rn.port = atoi(j->v); else if (at(j, 5, "STUNPort")) rn.stun = atoi(j->v); } }
}
static void closed(struct json *j)
{
	int i; if (j->deep == 2 && (at(j, 0, "Peers") || at(j, 0, "PeersChanged"))) node_done(0); else if (j->deep == 2 && at(j, 0, "PeersChangedPatch")) node_done(1);
	else if (j->deep == 1 && at(j, 0, "Node")) { if (pn.ip && pn.ip != my_ip) { my_ip = pn.ip; changed = 1; note("we are %s", ips(my_ip)); } memset(&pn, 0, sizeof pn); pn_has = 0; }
	else if (j->deep == 1 && at(j, 0, "Peers")) { for (i = 0; i < npeer; i++) if (peer[i].used == 2) peer[i].used = 1; else if (peer[i].used) forget(&peer[i]); listing = 0; }
	else if (j->deep == 1 && (at(j, 0, "PacketFilter") || at(j, 0, "PacketFilters"))) rules_done();
	else if (j->deep == 3 && at(j, 0, "DERPMap") && at(j, 1, "Regions")) { if (rn.host[0] && rn.id && nreg_new < NREG && (regs_new || (regs_new = malloc(NREG * sizeof *regs_new)))) { if (!rn.port) rn.port = 443; if (!rn.stun) rn.stun = 3478; if (rn.stun == 65535) rn.stun = 0; regs_new[nreg_new++] = rn; } memset(&rn, 0, sizeof rn); }
	else if (j->deep == 1 && at(j, 0, "DERPMap")) { struct region *q; if (nreg_new && (q = malloc(nreg_new * sizeof *q))) memcpy(q, regs_new, nreg_new * sizeof *q), free(reg), reg = q, nreg = nreg_new, note("%d relays", nreg); free(regs_new); regs_new = NULL; nreg_new = 0; }
}
/* ---- HTTP/2, as much of it as this needs ---- */
static void registered(void)	/* the answer to /machine/register is complete */
{
	char *b = (char *)ctl.body, *p, *e; b[ctl.bn] = 0; if (!ctl.ok && b[0] != '{') { note("register: %s", b); if (authkey[0]) authkey[0] = 0, ctl_wait = 30; ctl_end(b[0] ? b : "the server refuses this board"); return; }
	if ((p = strstr(b, "\"Error\":\"")) && p[9] != '"') { p[9 + strcspn(p + 9, "\"")] = 0; ctl_wait = 60; ctl_end(p + 9); return; }
	if ((p = strstr(b, "\"AuthURL\":\"")) && p[11] != '"') { e = p + 11; e[strcspn(e, "\"")] = 0; if (strncmp(e, "https://", 8) && strncmp(e, "http://", 7)) { ctl_end("the server sends no address for the login"); return; } for (p = e; *p; p++) if (*p <= ' ' || *p > 126) *p = '?'; snprintf(url, sizeof url, "%s", e); say_why("waiting for the login"); ctl_register(); return; }	/* and ask again: the answer comes when somebody has opened it */
	if (strstr(b, "\"NodeKeyExpired\":true")) { u8 k[96]; note("the key has expired, a new one"); noise(me_s, 32); crypto_x25519_public_key(me_p, me_s); memcpy(k, mach_s, 32); memcpy(k + 32, me_s, 32); memcpy(k + 64, disco_s, 32); keep("keys", k, 96); ctl_register(); return; }
	if (!strstr(b, "\"MachineAuthorized\":true")) say_why("waiting: an admin has to approve this board"); else approved |= 1; url[0] = 0; changed = 1; ctl_map(1);
}
static void ctl_body(const u8 *d, u32 n)
{
	if (ctl.sid == ctl.reg_ && !ctl.map) { if (ctl.bn + n < sizeof ctl.body) memcpy(ctl.body + ctl.bn, d, n), ctl.bn += n; return; } if (ctl.sid != ctl.map) return; 
	while (n) { u32 k; if (ctl.have < 4) { ctl.lh[ctl.have++] = *d++; n--; if (ctl.have == 4) { if (ctl.lh[3]) { note("map: %.4s%.*s", ctl.lh, (int)n, d); ctl_end("the server refuses this board"); return; } ctl.want = get32(ctl.lh), json_start(&ctl.j); } if (ctl.have == 4 && !ctl.want) ctl.have = 0; continue; }
		k = ctl.want < n ? ctl.want : n; json_add(&ctl.j, d, k); d += k; n -= k; ctl.want -= k; if (!ctl.want) { ctl.have = 0; ctl_wait = 2; if (my_ip && approved & 1) say_why("running"); } }
}
static int status_ok(const u8 *d, u32 n)	/* is it 200? First the sizes of the table of names, if the server sets one; Tailscale's own does */
{
	while (n && (*d & 0xe0) == 0x20) { int more = (*d & 31) == 31; d++; n--; while (more && n) more = *d++ & 128, n--; }
	return n && (*d == 0x88 || ((*d == 0x08 || *d == 0x18 || *d == 0x48) && ((n > 4 && !memcmp(d + 1, "\3" "200", 4)) || (n > 3 && !memcmp(d + 1, "\x82\x10\1", 3)))));
}
static void ctl_plain(const u8 *d, u32 n)	/* what came out of Noise: first perhaps a greeting, then frames */
{
	u32 k; while (n && ctl_fd >= 0) {
		if (ctl.early < 0) { if (ctl.hn < 9) { ctl.h[ctl.hn++] = *d++; n--; if (ctl.hn < 9) continue; } if (!memcmp(ctl.h, "\xff\xff\xffTS", 5)) { ctl.early = getbe(ctl.h + 5); ctl.hn = 0; } else ctl.early = 0; continue; }
		if (ctl.early) { k = (u32)ctl.early < n ? (u32)ctl.early : n; ctl.early -= k; d += k; n -= k; continue; }
		if (ctl.hn < 9) { ctl.h[ctl.hn++] = *d++; n--; if (ctl.hn < 9) continue; }
		if (ctl.hn == 9) { ctl.hn = 10; ctl.left = ctl.h[0] << 16 | ctl.h[1] << 8 | ctl.h[2]; ctl.type = ctl.h[3]; ctl.flags = ctl.h[4]; ctl.sid = getbe(ctl.h + 5) & 0x7fffffff; ctl.got = 0;
			if (ctl.type == 0 && ctl.left) { u8 w[26]; frame_head(w, 4, 8, 0, 0); be32(w + 9, ctl.left); frame_head(w + 13, 4, 8, 0, ctl.sid); be32(w + 22, ctl.left); if (ctl_say(w, ctl.flags & 1 ? 13 : 26)) { ctl_end("the server ended the connection"); return; } } }
		k = ctl.left < n ? ctl.left : n; if (ctl.type == 0) ctl_body(d, k); else if (ctl.type == 1 && !ctl.got && k) { int ok = status_ok(d + !!(ctl.flags & 8), k - !!(ctl.flags & 8)); if (ctl.sid == ctl.reg_ || ctl.sid == ctl.map) ctl.ok = ok; } else if (ctl.type == 6 && k == 8 && !(ctl.flags & 1)) { u8 w[17]; frame_head(w, 8, 6, 1, 0); memcpy(w + 9, d, 8); ctl_say(w, 17); } else if (ctl.type == 7) { ctl_end("the server ended the connection"); return; }
		if (ctl_fd < 0) return; ctl.got += k; ctl.left -= k; d += k; n -= k; if (ctl.left) continue; ctl.hn = 0;
		if (ctl.type == 4 && !(ctl.flags & 1)) { u8 w[9]; frame_head(w, 0, 4, 1, 0); ctl_say(w, 9); }
		if ((ctl.type < 2 && ctl.flags & 1) || ctl.type == 3) { if (ctl.sid == ctl.map) { ctl_end("the server ended the list"); return; } if (ctl.sid == ctl.reg_ && !ctl.map) registered(); }
	}
}
static void control_read(void)
{
	int n = read(ctl_fd, ctl.r + ctl.n, sizeof ctl.r - ctl.n); u32 at = 0, l; u8 x[12]; if (n <= 0) { ctl_end("the connection to the server was lost"); return; } ctl.n += n; ctl_heard = now();
	while (ctl.n - at >= 3 && ctl_fd >= 0) { u8 *b = ctl.r + at; l = b[1] << 8 | b[2]; if (b[0] != 4 || l < 16 || l > 4093) { ctl_end("the server says something unexpected"); return; } if (ctl.n - at < 3 + l) break; count_be(x, ctl.nrx++); if (unseal(b + 3, ctl.rx, x, "", 0, b + 3, l)) { ctl_end("data was changed on the way"); return; } at += 3 + l; ctl_plain(b + 3, l - 16); }
	if (ctl_fd >= 0) memmove(ctl.r, ctl.r + at, ctl.n - at), ctl.n -= at;
}
static void control_timer(void)
{
	u32 t = now(); if (ctl_fd < 0) { if (t >= ctl_try) ctl_connect(); return; } if (t - ctl_heard > (url[0] ? 1000 : 150)) { ctl_end("the server is silent"); return; }	/* it sends a sign of life every minute */
	if (ctl.map && home && !(approved & 2)) approved |= 2, ctl_map(0);
}
