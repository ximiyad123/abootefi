/* SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 * abootefi: menu-driven Android boot image v4 loader for AArch64 UEFI.
 * Copyright (c) 2026 Ximi <ximiyadka124@proton.me>
 *
 * Direct kernel handoff, slot selection, partition loading, bootconfig
 * defaults and the Qualcomm SCM step are adapted from
 * param0/Android-UEFI-BootMenu (commit 697b85f), Copyright (c) param0,
 * BSD-2-Clause-Patent: https://github.com/param0/Android-UEFI-BootMenu
 */
#include <stdint.h>
#include <stddef.h>

typedef uint8_t u8; typedef uint16_t u16, c16; typedef uint32_t u32; typedef uint64_t u64;
typedef u64 ST; typedef void *HANDLE;
typedef struct { u32 a; u16 b, c; u8 d[8]; } GUID;

typedef struct {
    u8 hdr[24]; void *a[2];
    ST (*AllocatePages)(int, int, u64, u64 *);
    ST (*FreePages)(u64, u64);
    ST (*GetMemoryMap)(u64 *, void *, u64 *, u64 *, u32 *);
    ST (*AllocatePool)(int, u64, void **);
    ST (*FreePool)(void *);
    void *b[2];
    ST (*WaitForEvent)(u64, void **, u64 *);
    void *c[3];
    ST (*InstallProtocol)(HANDLE *, GUID *, int, void *);
    void *r;
    ST (*UninstallProtocol)(HANDLE, GUID *, void *);
    ST (*HandleProtocol)(HANDLE, GUID *, void **);
    void *d[4];
    ST (*InstallConfigTable)(GUID *, void *);
    ST (*LoadImage)(u8, HANDLE, void *, void *, u64, HANDLE *);
    ST (*StartImage)(HANDLE, u64 *, c16 **);
    void *e0[2];
    ST (*ExitBootServices)(HANDLE, u64);
    void *e1;
    ST (*Stall)(u64);
    ST (*SetWatchdog)(u64, u64, u64, c16 *);
    void *f[6];
    ST (*LocateHandleBuffer)(int, GUID *, void *, u64 *, HANDLE **);
    ST (*LocateProtocol)(GUID *, void *, void **);
} BS;

typedef struct { u16 scan; c16 ch; } KEY;
typedef struct { void *Reset; ST (*Read)(void *, KEY *); void *Wait; } CONIN;
typedef struct {
    void *Reset;
    ST (*Output)(void *, c16 *);
    void *t[3];
    ST (*SetAttr)(void *, u64);
    ST (*Clear)(void *);
} CONOUT;
typedef struct {
    u8 hdr[24]; c16 *vendor; u32 rev; HANDLE inh; CONIN *in; HANDLE outh; CONOUT *out;
    HANDLE errh; CONOUT *err; void *rt; BS *bs;
    u64 ntables; struct { GUID g; void *p; } *tables;
} SYSTAB;
typedef struct {
    u32 rev; HANDLE parent; SYSTAB *st; HANDLE device; void *path, *res;
    u32 optsize; void *opts;
} LOADED;
typedef struct FILE_ {
    u64 rev;
    ST (*Open)(struct FILE_ *, struct FILE_ **, c16 *, u64, u64);
    ST (*Close)(struct FILE_ *);
    void *del;
    ST (*Read)(struct FILE_ *, u64 *, void *);
    void *wr;
    ST (*GetPos)(struct FILE_ *, u64 *);
    ST (*SetPos)(struct FILE_ *, u64);
} FH;
typedef struct SFS_ { u64 rev; ST (*OpenVolume)(struct SFS_ *, FH **); } SFS;
typedef struct { u32 id; u8 flags[5]; u32 block; } MEDIA;
typedef struct BIO_ { u64 rev; MEDIA *media; void *reset; ST (*Read)(struct BIO_ *, u32, u64, u64, void *); } BIO;

static GUID LOADED_G = {0x5b1b31a1,0x9562,0x11d2,{0x8e,0x3f,0,0xa0,0xc9,0x69,0x72,0x3b}};
static GUID SFS_G = {0x964e5b22,0x6459,0x11d2,{0x8e,0x39,0,0xa0,0xc9,0x69,0x72,0x3b}};
static GUID BIO_G = {0x964e5b21,0x6459,0x11d2,{0x8e,0x39,0,0xa0,0xc9,0x69,0x72,0x3b}};
static GUID PART_G = {0x8cf2f62c,0xbc9b,0x4821,{0x80,0x8d,0xec,0x9e,0xc4,0x21,0xa1,0xa0}};
static GUID SCM_G = {0x77ed108d,0x8524,0x4b8b,{0x9d,0x2e,0x34,0x98,0x7a,0xec,0xb9,0xc1}};
static GUID DTB_G = {0xb1b621d5,0xf19c,0x41a5,{0x83,0x0b,0xd9,0x15,0x2c,0x69,0xaa,0xe0}};

static SYSTAB *st; static BS *bs; static HANDLE self; static FH *root;
static const char *slot = ""; /* "", "_a" or "_b" */

void *memcpy(void *d, const void *s, size_t n) { u8 *a = d; const u8 *b = s; while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, size_t n) { u8 *a = d; while (n--) *a++ = (u8)c; return d; }
static int memeq(const void *a, const void *b, u64 n) { const u8 *x = a, *y = b; while (n--) if (*x++ != *y++) return 0; return 1; }
static u64 slen(const char *s) { u64 n = 0; while (s[n]) n++; return n; }

/* ---- console ---- */
static int lines, paging;
static void key_wait(KEY *k) { u64 i; do bs->WaitForEvent(1, &st->in->Wait, &i); while (st->in->Read(st->in, k)); }
static void putc_(char c) {
    c16 b[3] = {(u8)c, 0, 0};
    if (c == '\n') { b[0] = '\r'; b[1] = '\n'; }
    st->out->Output(st->out, b);
    if (c == '\n' && paging && ++lines >= 20) {
        KEY k; st->out->Output(st->out, (c16 *)u"-- enter for more --\r\n");
        do key_wait(&k); while (k.ch != 13);
        lines = 0;
    }
}
static void print(const char *s) { while (*s) putc_(*s++); }
static void printn(const char *s, u64 n) { while (n-- && *s) putc_(*s++); }
static void num(u64 v) { char b[24]; int i = 23; b[i] = 0; do b[--i] = '0' + v % 10; while (v /= 10); print(b + i); }
static void field(const char *name, u64 v) { print(name); num(v); print("\n"); }

/* ---- memory and files ---- */
static void *alloc(u64 n) { void *p = 0; return bs->AllocatePool(2, n ? n : 1, &p) ? 0 : p; }

typedef struct { u8 *p; u64 n; } BUF;
static BUF load(const c16 *name) {
    BUF b = {0, 0}; FH *f; u64 n = 0, got;
    if (root->Open(root, &f, (c16 *)name, 1, 0)) return b;
    f->SetPos(f, ~0ULL); f->GetPos(f, &n); f->SetPos(f, 0);
    b.p = alloc(n + 1); got = n;
    if (b.p && !f->Read(f, &got, b.p) && got == n) { b.n = n; b.p[n] = 0; }
    else if (b.p) { bs->FreePool(b.p); b.p = 0; }
    f->Close(f);
    return b;
}

/* ---- partitions ---- */
static BIO *find_part(const char *name, const char *suffix, u64 *attr) {
    HANDLE *h = 0; u64 n = 0; BIO *found = 0;
    char want[40]; int len = 0;
    while (*name && len < 36) want[len++] = *name++;
    while (*suffix && len < 36) want[len++] = *suffix++;
    want[len] = 0;
    if (bs->LocateHandleBuffer(2, &PART_G, 0, &n, &h)) return 0;
    for (u64 i = 0; i < n && !found; i++) {
        u8 *pi; BIO *b;
        if (bs->HandleProtocol(h[i], &PART_G, (void **)&pi) || pi[4] != 2) continue; /* GPT only */
        const u8 *nm = pi + 72; /* packed: 16-byte header + GPT entry name at 56 */
        int k = 0;
        while (k <= len && nm[2 * k] == (u8)want[k] && !nm[2 * k + 1]) k++;
        if (k <= len || bs->HandleProtocol(h[i], &BIO_G, (void **)&b)) continue;
        if (attr) memcpy(attr, pi + 64, 8);
        found = b;
    }
    bs->FreePool(h);
    return found;
}

static void find_slot(void) {
    u64 a = 0, b = 0;
    int ha = find_part("boot", "_a", &a) != 0, hb = find_part("boot", "_b", &b) != 0;
    if (!ha && !hb) return; /* not A/B */
    int aa = a >> 50 & 1, ab = b >> 50 & 1;
    if (ab != aa) slot = ab ? "_b" : "_a";
    else slot = (b >> 48 & 3) > (a >> 48 & 3) ? "_b" : "_a";
}

static int part_read(BIO *b, u64 len, u8 *d) { /* from offset 0 */
    u64 bsz = b->media->block, whole = len / bsz * bsz;
    if (whole && b->Read(b, b->media->id, 0, whole, d)) return 0;
    if (len > whole) {
        u64 pg = 0; /* page aligned bounce buffer */
        if (bs->AllocatePages(0, 2, (bsz + 4095) / 4096, &pg)) return 0;
        ST e = b->Read(b, b->media->id, whole / bsz, bsz, (void *)pg);
        if (!e) memcpy(d + whole, (void *)pg, len - whole);
        bs->FreePages(pg, (bsz + 4095) / 4096);
        if (e) return 0;
    }
    return 1;
}

/* ---- images ---- */
static u32 le32(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
static u32 be32(const u8 *p) { return __builtin_bswap32(le32(p)); }
static u64 up(u64 v, u64 a) { return (v + a - 1) / a * a; }

static BUF boot, vboot, initb, recb, rram, extdtb, extbc, extcmd;
static BUF kern, gram, vram, vdtb, vtab, vbc;
static const char *vcmd, *bcmd;
static u32 tab_num, tab_size, osver;
#define MAXDTB 32
static BUF dtbs[MAXDTB]; static int ndtb, dtbsel;

/* Read just the used part of an Android image from a partition. */
static BUF load_part(const char *name, const char *suffix) {
    BUF r = {0, 0}; static u8 h[4096];
    BIO *b = find_part(name, suffix, 0);
    if (!b || !part_read(b, 4096, h)) return r;
    u64 n;
    if (memeq(h, "ANDROID!", 8) && le32(h + 40) == 4) {
        n = 4096 + up(le32(h + 8), 4096) + up(le32(h + 12), 4096);
    } else if (memeq(h, "VNDRBOOT", 8) && le32(h + 8) == 4) {
        u64 pg = le32(h + 12);
        if (pg < 2048 || pg > 65536) return r;
        n = up(le32(h + 2096), pg) + up(le32(h + 24), pg) + up(le32(h + 2100), pg)
          + up(le32(h + 2112), pg) + up(le32(h + 2124), pg);
    } else return r;
    if (n > (256ULL << 20) || !(r.p = alloc(n))) { r.p = 0; return r; }
    if (part_read(b, n, r.p)) r.n = n; else { bs->FreePool(r.p); r.p = 0; }
    return r;
}

static int slice(BUF src, u64 off, u64 len, BUF *out) {
    if (off > src.n || len > src.n - off) return 0;
    out->p = src.p + off; out->n = len; return 1;
}

static const char *parse(void) {
    if (boot.n < 4096 || !memeq(boot.p, "ANDROID!", 8)) return "boot.img missing or bad magic";
    if (le32(boot.p + 40) != 4) return "boot.img is not header v4";
    u64 ks = le32(boot.p + 8), rs = le32(boot.p + 12);
    osver = le32(boot.p + 16); bcmd = (char *)boot.p + 44;
    if (!ks || !slice(boot, 4096, ks, &kern) || !slice(boot, 4096 + up(ks, 4096), rs, &gram))
        return "boot.img truncated or has no kernel";

    if (initb.p) { /* Android 13+ keeps the generic ramdisk in init_boot */
        if (initb.n < 4096 || !memeq(initb.p, "ANDROID!", 8) || le32(initb.p + 40) != 4) return "bad init_boot.img";
        u64 ik = le32(initb.p + 8), ir = le32(initb.p + 12);
        if (!slice(initb, 4096 + up(ik, 4096), ir, &gram)) return "init_boot.img truncated";
    }

    if (recb.p) { /* dedicated recovery partition: ramdisk only */
        if (recb.n < 4096 || !memeq(recb.p, "ANDROID!", 8) || le32(recb.p + 40) != 4) return "bad recovery.img";
        u64 rk = le32(recb.p + 8), rr = le32(recb.p + 12);
        if (!slice(recb, 4096 + up(rk, 4096), rr, &rram)) return "recovery.img truncated";
    }

    u8 *v = vboot.p;
    if (vboot.n < 2128 || !memeq(v, "VNDRBOOT", 8)) return "vendor_boot.img missing or bad magic";
    if (le32(v + 8) != 4) return "vendor_boot.img is not header v4";
    u64 pg = le32(v + 12), rsz = le32(v + 24), hs = le32(v + 2096), ds = le32(v + 2100);
    u64 ts = le32(v + 2112), bs_ = le32(v + 2124);
    tab_num = le32(v + 2116); tab_size = le32(v + 2120); vcmd = (char *)v + 28;
    if (pg < 2048 || pg > 65536) return "bad vendor_boot page size";
    u64 o = up(hs, pg);
    if (!slice(vboot, o, rsz, &vram)) return "vendor ramdisk truncated"; o += up(rsz, pg);
    if (!slice(vboot, o, ds, &vdtb)) return "vendor dtb truncated"; o += up(ds, pg);
    if (!slice(vboot, o, ts, &vtab)) return "ramdisk table truncated"; o += up(ts, pg);
    if (!slice(vboot, o, bs_, &vbc)) return "bootconfig truncated";
    if (tab_size < 108 || (u64)tab_num * tab_size > ts) tab_num = 0;
    return 0;
}

/* A dtb blob may be several FDTs back to back. */
static void add_dtbs(BUF b) {
    u64 o = 0;
    while (ndtb < MAXDTB && o + 40 <= b.n && be32(b.p + o) == 0xd00dfeed) {
        u64 n = be32(b.p + o + 4);
        if (n < 40 || n > b.n - o) break;
        dtbs[ndtb].p = b.p + o; dtbs[ndtb++].n = n; o += n;
    }
}

/* ---- decompression ---- */
#define KMAX (128ULL << 20)

static u64 unlz4(const u8 *s, u64 n, u8 *d) { /* legacy frame */
    u64 i = 4, o = 0;
    while (i + 4 <= n) {
        u32 cs = le32(s + i); i += 4;
        if (cs == 0x184C2102) continue;
        if (!cs || cs > n - i) break;
        u64 end = i + cs;
        while (i < end) {
            u8 t = s[i++], x; u64 l = t >> 4;
            if (l == 15) do { if (i >= end) return 0; x = s[i++]; l += x; } while (x == 255);
            if (l > end - i || l > KMAX - o) return 0;
            memcpy(d + o, s + i, l); o += l; i += l;
            if (i >= end) break;
            if (end - i < 2) return 0;
            u64 off = s[i] | s[i + 1] << 8; i += 2; l = t & 15;
            if (l == 15) do { if (i >= end) return 0; x = s[i++]; l += x; } while (x == 255);
            l += 4;
            if (!off || off > o || l > KMAX - o) return 0;
            for (; l; l--, o++) d[o] = d[o - off];
        }
    }
    return o;
}

typedef struct { const u8 *s; u64 n, i; u32 bits, cnt; int err; } Z;
typedef struct { u16 count[16], sym[288]; } H;
static u32 bits(Z *z, int need) {
    u32 v = z->bits;
    while (z->cnt < need) {
        if (z->i >= z->n) { z->err = 1; return 0; }
        v |= (u32)z->s[z->i++] << z->cnt; z->cnt += 8;
    }
    z->bits = v >> need; z->cnt -= need;
    return v & ((1u << need) - 1);
}
static void build(H *h, const u8 *len, int n) {
    u16 off[16]; int i;
    memset(h->count, 0, sizeof h->count);
    for (i = 0; i < n; i++) h->count[len[i]]++;
    off[1] = 0;
    for (i = 1; i < 15; i++) off[i + 1] = off[i] + h->count[i];
    for (i = 0; i < n; i++) if (len[i]) h->sym[off[len[i]]++] = i;
}
static int decode(Z *z, const H *h) {
    int code = 0, first = 0, idx = 0;
    for (int l = 1; l < 16; l++) {
        code |= bits(z, 1);
        int c = h->count[l];
        if (code - first < c) return h->sym[idx + code - first];
        idx += c; first = (first + c) << 1; code <<= 1;
    }
    z->err = 1; return 256;
}
static u64 gunzip(const u8 *s, u64 n, u8 *d) {
    static const u16 lb[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const u8 le[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const u16 db[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const u8 de[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    static const u8 ord[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    static H lh, dh; static u8 len[320];
    if (n < 18 || s[2] != 8) return 0;
    u8 fl = s[3]; u64 i = 10, o = 0;
    if (fl & 4) i += 2 + (s[10] | s[11] << 8);
    if (fl & 8) { while (i < n && s[i]) i++; i++; }
    if (fl & 16) { while (i < n && s[i]) i++; i++; }
    if (fl & 2) i += 2;
    Z z = {s, n, i, 0, 0, 0};
    u32 last;
    do {
        last = bits(&z, 1); u32 type = bits(&z, 2);
        if (type == 0) {
            z.bits = z.cnt = 0;
            if (z.i + 4 > n) return 0;
            u64 l = s[z.i] | s[z.i + 1] << 8; z.i += 4;
            if (l > n - z.i || l > KMAX - o) return 0;
            memcpy(d + o, s + z.i, l); o += l; z.i += l;
            continue;
        }
        if (type == 3) return 0;
        if (type == 1) {
            for (int k = 0; k < 288; k++) len[k] = k < 144 ? 8 : k < 256 ? 9 : k < 280 ? 7 : 8;
            build(&lh, len, 288);
            memset(len, 5, 30); build(&dh, len, 30);
        } else {
            int nl = bits(&z, 5) + 257, nd = bits(&z, 5) + 1, nc = bits(&z, 4) + 4, k;
            u8 cl[19] = {0};
            for (k = 0; k < nc; k++) cl[ord[k]] = bits(&z, 3);
            build(&lh, cl, 19);
            for (k = 0; k < nl + nd && !z.err;) {
                int sym = decode(&z, &lh), rep = 1, val = sym;
                if (sym == 16) { if (!k) return 0; val = len[k - 1]; rep = 3 + bits(&z, 2); }
                else if (sym == 17) { val = 0; rep = 3 + bits(&z, 3); }
                else if (sym == 18) { val = 0; rep = 11 + bits(&z, 7); }
                if (k + rep > nl + nd) return 0;
                while (rep--) len[k++] = val;
            }
            build(&lh, len, nl); build(&dh, len + nl, nd);
        }
        for (;;) {
            int sym = decode(&z, &lh);
            if (z.err) return 0;
            if (sym < 256) { if (o >= KMAX) return 0; d[o++] = sym; continue; }
            if (sym == 256) break;
            sym -= 257; if (sym >= 29) return 0;
            u64 l = lb[sym] + bits(&z, le[sym]);
            int ds = decode(&z, &dh); if (ds >= 30) return 0;
            u64 off = db[ds] + bits(&z, de[ds]);
            if (off > o || l > KMAX - o) return 0;
            for (; l; l--, o++) d[o] = d[o - off];
        }
    } while (!last && !z.err);
    return z.err ? 0 : o;
}

/* ---- initrd and bootconfig ---- */
static BUF initrd;
#define BCMAX 32768
static char bc[BCMAX]; static u64 bclen;

static u64 keylen(const u8 *p, u64 n) {
    u64 i = 0;
    while (i < n && p[i] != '=' && p[i] != ':' && p[i] != '+' && p[i] != ' ' && p[i] != '\t') i++;
    return i;
}
static int has_key(const u8 *key, u64 n) {
    for (u64 i = 0; i < bclen;) {
        if (keylen((u8 *)bc + i, bclen - i) == n && memeq(bc + i, key, n)) return 1;
        while (i < bclen && bc[i++] != '\n') {}
    }
    return 0;
}
/* First definition of a key wins: the kernel rejects the whole bootconfig on redefinition.
 * Only flat "key = value" lines are supported (no { } blocks). */
static void bc_add(const u8 *p, u64 n, int recovery) {
    static const char force[] = "androidboot.force_normal_boot";
    u64 i = 0;
    while (i < n) {
        while (i < n && (p[i] == ' ' || p[i] == '\t' || p[i] == '\r' || p[i] == '\n' || !p[i])) i++;
        u64 s = i;
        while (i < n && p[i] != '\n' && p[i]) i++;
        u64 l = i - s;
        while (l && p[s + l - 1] == '\r') l--;
        if (!l || p[s] == '#') continue;
        u64 k = keylen(p + s, l);
        if (recovery && k == sizeof force - 1 && memeq(p + s, force, k)) continue;
        if (has_key(p + s, k) || bclen + l + 1 > BCMAX) continue;
        memcpy(bc + bclen, p + s, l); bclen += l; bc[bclen++] = '\n';
    }
}
static void bc_str(const char *s, int recovery) { bc_add((const u8 *)s, slen(s), recovery); }

static void append(u8 *d, u64 *o, const void *s, u64 n) { memcpy(d + *o, s, n); *o += n; }

/* vendor ramdisk + (recovery or generic ramdisk) + bootconfig + trailer */
static int make_initrd(int recovery) {
    void *scm;
    bclen = 0;
    if (!recovery) bc_str("androidboot.force_normal_boot=1", 0);
    bc_add(extbc.p, extbc.n, recovery);
    bc_add(vbc.p, vbc.n, recovery);
    if (slot[0]) bc_str(slot[1] == 'a' ? "androidboot.slot_suffix=_a" : "androidboot.slot_suffix=_b", recovery);
    bc_str("androidboot.verifiedbootstate=orange", recovery);
    if (!bs->LocateProtocol(&SCM_G, 0, &scm)) { /* Qualcomm defaults; override in bootconfig.txt */
        bc_str("androidboot.hardware=qcom\n"
               "androidboot.bootdevice=1d84000.ufshc\n"
               "androidboot.boot_devices=soc/1d84000.ufshc\n"
               "androidboot.usbcontroller=a600000.dwc3", recovery);
    }

    BUF rd = recovery && rram.n ? rram : gram;
    u64 cap = vram.n + rd.n + bclen + 32, o = 0;
    u8 *d = alloc(cap);
    if (!d) return 0;
    append(d, &o, vram.p, vram.n);
    append(d, &o, rd.p, rd.n);
    u64 start = o;
    append(d, &o, bc, bclen);
    do d[o++] = 0; while ((o - start) & 3);
    u32 size = o - start, sum = 0;
    for (u64 i = start; i < o; i++) sum += d[i];
    append(d, &o, &size, 4); append(d, &o, &sum, 4); append(d, &o, "#BOOTCONFIG\n", 12);
    initrd.p = d; initrd.n = o;
    return 1;
}

/* ---- device tree ---- */
static void put32(u8 *p, u32 v) { v = __builtin_bswap32(v); memcpy(p, &v, 4); }
static void emit32(u8 *d, u64 *o, u32 v) { put32(d + *o, v); *o += 4; }
static void emit_prop(u8 *d, u64 *o, u32 nameoff, const void *v, u32 n) {
    emit32(d, o, 3); emit32(d, o, n); emit32(d, o, nameoff);
    memcpy(d + *o, v, n); *o += n;
    while (*o & 3) d[(*o)++] = 0;
}

static const char PNAMES[] = "linux,initrd-start\0linux,initrd-end\0bootargs";
#define N_START 0
#define N_END 19
#define N_ARGS 36

/* Copy the FDT into d, replacing the three /chosen properties. Returns size or 0. */
static u64 fdt_rebuild(const u8 *s, u64 n, u8 *d, const char *args, u32 arglen) {
    if (n < 40 || be32(s) != 0xd00dfeed) return 0;
    u64 tot = be32(s + 4), so = be32(s + 8), sto = be32(s + 12), rs = be32(s + 16);
    u64 stn = be32(s + 32), sn = be32(s + 36);
    if (tot > n || so > tot || sn > tot - so || sto > tot || stn > tot - sto || rs > tot) return 0;
    u64 o = 40, r = rs;
    for (;;) { /* reservation map */
        if (r + 16 > tot) return 0;
        int last = 1;
        for (int i = 0; i < 16; i++) if (s[r + i]) last = 0;
        memcpy(d + o, s + r, 16); o += 16; r += 16;
        if (last) break;
    }
    u64 body = o, i = so, end = so + sn;
    int depth = 0, chosen = 0, done = 0;
    u8 st_be[8], en_be[8];
    u64 a = (u64)initrd.p, b = a + initrd.n;
    put32(st_be, a >> 32); put32(st_be + 4, a); put32(en_be, b >> 32); put32(en_be + 4, b);
#define PROPS() do { \
        emit_prop(d, &o, stn + N_START, st_be, 8); emit_prop(d, &o, stn + N_END, en_be, 8); \
        emit_prop(d, &o, stn + N_ARGS, args, arglen); done = 1; } while (0)
    while (i + 4 <= end) {
        u32 t = be32(s + i); u64 from = i; i += 4;
        if (t == 1) {
            const u8 *name = s + i;
            while (i < end && s[i]) i++;
            i = up(i + 1, 4);
            if (i > end) return 0;
            depth++;
            memcpy(d + o, s + from, i - from); o += i - from;
            if (depth == 2 && memeq(name, "chosen", 7)) { chosen = 1; PROPS(); }
        } else if (t == 3) {
            if (i + 8 > end) return 0;
            u64 l = be32(s + i), no = be32(s + i + 4);
            i = up(i + 8 + l, 4);
            if (i > end || no >= stn) return 0;
            const char *pn = (const char *)s + sto + no;
            if (chosen && depth == 2 && (memeq(pn, "bootargs", 9) ||
                memeq(pn, "linux,initrd-start", 19) || memeq(pn, "linux,initrd-end", 17))) continue;
            memcpy(d + o, s + from, i - from); o += i - from;
        } else if (t == 2) {
            if (depth == 1 && !done) {
                emit32(d, &o, 1); memcpy(d + o, "chosen\0\0", 8); o += 8;
                PROPS(); emit32(d, &o, 2);
            }
            if (depth == 2) chosen = 0;
            depth--; emit32(d, &o, 2);
        } else if (t == 4) emit32(d, &o, 4);
        else if (t == 9) { emit32(d, &o, 9); break; }
        else return 0;
    }
#undef PROPS
    if (!done) return 0;
    u64 strs = o;
    memcpy(d + o, s + sto, stn); o += stn;
    memcpy(d + o, PNAMES, sizeof PNAMES); o += sizeof PNAMES;
    memset(d, 0, 40);
    put32(d, 0xd00dfeed); put32(d + 4, o); put32(d + 8, body); put32(d + 12, strs); put32(d + 16, 40);
    put32(d + 20, 17); put32(d + 24, 16); put32(d + 28, be32(s + 28));
    put32(d + 32, stn + sizeof PNAMES); put32(d + 36, strs - body);
    return o;
}

/* Existing /chosen/bootargs of a DTB, or "". */
static const char *fdt_args(const u8 *s) {
    u64 i = be32(s + 8), end = i + be32(s + 36), sto = be32(s + 12);
    int depth = 0, chosen = 0;
    while (i + 4 <= end && end <= be32(s + 4)) {
        u32 t = be32(s + i); i += 4;
        if (t == 1) {
            depth++;
            if (depth == 2) chosen = memeq(s + i, "chosen", 7);
            while (i < end && s[i]) i++;
            i = up(i + 1, 4);
        } else if (t == 2) { if (depth-- == 2) chosen = 0; }
        else if (t == 3) {
            u32 l = be32(s + i), no = be32(s + i + 4);
            if (chosen && depth == 2 && l && memeq(s + sto + no, "bootargs", 9)) return (const char *)s + i + 8;
            i = up(i + 8 + l, 4);
        } else if (t != 4) break;
    }
    return "";
}

/* ---- boot ---- */
static void add_cmd(char *d, u64 *o, const char *s, u64 n) {
    if (!n || !*s) return;
    if (*o) d[(*o)++] = ' ';
    while (n-- && *s && *o < 8000) {
        d[(*o)++] = (*s == '\n' || *s == '\r') ? ' ' : *s; s++;
    }
}
static void drop_arg(char *d, const char *arg) {
    u64 n = slen(arg), l = slen(d);
    for (u64 i = 0; i + n <= l; i++)
        if (memeq(d + i, arg, n)) memset(d + i, ' ', n);
}

static void flush(const void *p, u64 n) { /* clean+invalidate to PoC */
    u64 ctr; __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
    u64 line = 4ULL << (ctr >> 16 & 15);
    for (u64 a = (u64)p & ~(line - 1); a < (u64)p + n; a += line)
        __asm__ volatile("dc civac, %0" : : "r"(a) : "memory");
    __asm__ volatile("dsb sy" : : : "memory");
}

__attribute__((noreturn)) static void jump(u64 dtb, u64 entry) {
    __asm__ volatile(
        "mov x19, %0\n" "mov x20, %1\n" "msr daifset, #0xf\n"
        "mrs x2, CurrentEL\n" "mov x3, #5\n" "cmp x2, #0x8\n" "b.eq 2f\n"
        "mrs x2, sctlr_el1\n" "bic x2, x2, x3\n" "msr sctlr_el1, x2\n" "isb\n" "tlbi vmalle1\n" "b 3f\n"
        "2:\n" "mrs x2, sctlr_el2\n" "bic x2, x2, x3\n" "msr sctlr_el2, x2\n" "isb\n" "tlbi alle2\n"
        "3:\n" "dsb sy\n" "isb\n" "ic iallu\n" "dsb sy\n" "isb\n"
        "mov x0, x19\n" "mov x1, xzr\n" "mov x2, xzr\n" "mov x3, xzr\n" "br x20\n"
        : : "r"(dtb), "r"(entry) : "x0", "x1", "x2", "x3", "x19", "x20", "memory");
    __builtin_unreachable();
}

typedef struct SCM_ { u64 rev; void *fn[5]; ST (*ExitBS)(struct SCM_ *); } SCM;

static const char *do_boot(int recovery) {
    print("Preparing kernel...\n");
    BUF k = kern; u8 *unpacked = 0;
    int gz = k.n > 2 && k.p[0] == 0x1f && k.p[1] == 0x8b;
    int lz = k.n > 4 && le32(k.p) == 0x184C2102;
    if (gz || lz) {
        if (!(unpacked = alloc(KMAX))) return "out of memory";
        k.n = gz ? gunzip(k.p, k.n, unpacked) : unlz4(k.p, k.n, unpacked);
        k.p = unpacked;
        if (!k.n) return "kernel decompression failed";
    }
    if (k.n < 64 || le32(k.p + 56) != 0x644d5241) return "not an arm64 Image";

    u64 text = le32(k.p + 8) | (u64)le32(k.p + 12) << 32;
    u64 isz = le32(k.p + 16) | (u64)le32(k.p + 20) << 32;
    if (isz < k.n) isz = k.n;
    if (isz > (256ULL << 20) || text >= 0x200000) return "bad kernel header";
    u64 kpages = (isz + text + 0x200000 + 4095) / 4096, kaddr = 0;
    if (bs->AllocatePages(0, 2, kpages, &kaddr)) return "kernel allocation failed";
    u64 entry = up(kaddr, 0x200000) + text;
    memset((void *)entry, 0, isz);
    memcpy((void *)entry, k.p, k.n);

    BUF dt = {0, 0};
    if (ndtb) dt = dtbs[dtbsel];
    else for (u64 i = 0; i < st->ntables; i++)
        if (memeq(&st->tables[i].g, &DTB_G, 16)) {
            dt.p = st->tables[i].p;
            if (be32(dt.p) == 0xd00dfeed) dt.n = be32(dt.p + 4);
        }
    if (dt.n < 40) return "no usable DTB (put a merged \\dtb on the ESP)";
    if (!make_initrd(recovery)) return "initrd allocation failed";

    static char args[8192]; u64 o = 0;
    memset(args, 0, sizeof args);
    add_cmd(args, &o, fdt_args(dt.p), 4096);
    add_cmd(args, &o, vcmd, 2048);
    add_cmd(args, &o, bcmd, 1536);
    if (extcmd.n) add_cmd(args, &o, (char *)extcmd.p, extcmd.n);
    add_cmd(args, &o, "bootconfig", 10);
    if (!recovery) drop_arg(args, "kmparam.mode=recovery");

    u64 dpages = (dt.n + sizeof args + 65536) / 4096 + 1, daddr = 0;
    if (bs->AllocatePages(0, 2, dpages, &daddr)) return "DTB allocation failed";
    u64 dsize = fdt_rebuild(dt.p, dt.n, (u8 *)daddr, args, slen(args) + 1);
    if (!dsize) return "DTB patching failed";

    static u8 map[262144]; /* static: no allocations around ExitBootServices */
    print("Starting kernel...\n");
    bs->SetWatchdog(0, 0, 0, 0);

    SCM *scm = 0; /* release UFSDxe's RPMB listener so Android can decrypt /data */
    if (!bs->LocateProtocol(&SCM_G, 0, (void **)&scm) && scm && scm->ExitBS) scm->ExitBS(scm);

    ST e = 1;
    for (int t = 0; t < 10 && e; t++) {
        u64 sz = sizeof map, key = 0, desc = 0; u32 ver = 0;
        if (bs->GetMemoryMap(&sz, map, &key, &desc, &ver)) continue;
        e = bs->ExitBootServices(self, key);
    }
    /* Boot services may be partly torn down now: do not return to the menu. */
    if (e) for (;;) __asm__ volatile("wfi");

    flush((void *)entry, isz);
    flush(initrd.p, initrd.n);
    flush((void *)daddr, dsize);
    jump(daddr, entry);
}

/* ---- UI ---- */
static void info(void) {
    st->out->Clear(st->out); paging = 1; lines = 0;
    field("kernel bytes: ", kern.n);
    field("generic ramdisk: ", gram.n);
    print(initb.p ? "  (from init_boot.img)\n" : "  (from boot.img)\n");
    field("vendor ramdisk: ", vram.n);
    for (u32 i = 0; i < tab_num; i++) {
        u8 *e = vtab.p + (u64)i * tab_size;
        print("  "); if (e[12]) printn((char *)e + 12, 32); else print("(unnamed)");
        print(" type="); num(le32(e + 8)); field(" size=", le32(e));
    }
    if (osver) {
        print("os: "); num(osver >> 25); print("."); num(osver >> 18 & 127); print("."); num(osver >> 11 & 127);
        print("  patch: "); num(2000 + (osver >> 4 & 127)); print("-"); num(osver & 15); print("\n");
    }
    field("dtbs found: ", ndtb);
    print("vendor cmdline: "); printn(vcmd, 2048);
    print("\nboot cmdline: "); printn(bcmd, 1536);
    print("\nbootconfig:\n"); printn((char *)vbc.p, vbc.n);
    print("\n-- enter to go back --\n"); paging = 0;
    KEY k; do key_wait(&k); while (k.ch != 13);
}

static void halt_msg(const char *m) {
    print(m); print("\nPress enter.\n");
    KEY k; do key_wait(&k); while (k.ch != 13);
}

ST efi_main(HANDLE image, SYSTAB *systab) {
    st = systab; bs = st->bs; self = image;
    bs->SetWatchdog(0, 0, 0, 0);
    LOADED *li; SFS *fs;
    if (bs->HandleProtocol(image, &LOADED_G, (void **)&li) ||
        bs->HandleProtocol(li->device, &SFS_G, (void **)&fs) || fs->OpenVolume(fs, &root)) {
        halt_msg("cannot open ESP"); return 1;
    }
    st->out->Clear(st->out); print("Loading images...\n");
    find_slot();
    boot = load(u"\\boot.img"); vboot = load(u"\\vendor_boot.img");
    initb = load(u"\\init_boot.img"); recb = load(u"\\recovery.img");
    /* ESP files take precedence; otherwise read the active slot's partitions. */
    if (!boot.p) boot = load_part("boot", slot);
    if (!vboot.p) vboot = load_part("vendor_boot", slot);
    if (!initb.p) initb = load_part("init_boot", slot);
    if (!recb.p) recb = load_part("recovery", slot);
    extdtb = load(u"\\dtb");
    extbc = load(u"\\bootconfig.txt"); extcmd = load(u"\\cmdline.txt");

    const char *err = parse();
    if (err) { halt_msg(err); return 1; }
    add_dtbs(extdtb);

    int sel = 0;
    for (;;) {
        st->out->Clear(st->out);
        print("abootefi - Android v4 boot\n\n");
        for (int i = 0; i < 5; i++) {
            st->out->SetAttr(st->out, i == sel ? 0x70 : 0x07);
            print(i == sel ? "> " : "  ");
            if (i == 0) print("Boot Android");
            if (i == 1) print("Boot recovery");
            if (i == 2) {
                print("DTB: ");
                if (ndtb) { num(dtbsel + 1); print("/"); num(ndtb); } else print("firmware");
            }
            if (i == 3) print("View info");
            if (i == 4) print("Exit to firmware");
            st->out->SetAttr(st->out, 0x07); print("\n");
        }
        KEY k; key_wait(&k);
        if (k.scan == 1) sel = (sel + 4) % 5;
        else if (k.scan == 2) sel = (sel + 1) % 5;
        else if (k.ch == 13) {
            if (sel < 2) halt_msg(do_boot(sel));
            else if (sel == 2 && ndtb) dtbsel = (dtbsel + 1) % ndtb;
            else if (sel == 3) info();
            else if (sel == 4) return 0;
        }
    }
}
