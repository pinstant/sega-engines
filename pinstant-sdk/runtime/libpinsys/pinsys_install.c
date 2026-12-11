// pinsys_install.c - libpinsys: install full packages and apply chained
// deltas (PLATFORM_PLAN.md sections 3, 5 and 5.1), swap atomically.
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The Pinstant SDK authors

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pinstant/pin.h>
#include <pinstant/pinsys.h>
#include "pinsys_int.h"
#define ZSTD_STATIC_LINKING_ONLY
#include "zstd.h"

#define A (__pin_abi)

int pinsys_path_ok(const char *p)
{
    if (!*p || *p == '/' || strlen(p) > 240) return 0;
    for (const char *s = p; *s; s++)
        if (*s == '\\' || *s == ':' || (unsigned char)*s < 32) return 0;
    const char *c = p;
    while (*c) {
        const char *e = strchr(c, '/');
        size_t n = e ? (size_t)(e - c) : strlen(c);
        if (n == 0 || (n == 1 && c[0] == '.') || (n == 2 && c[0] == '.' && c[1] == '.')) return 0;
        c += n + (e ? 1 : 0);
    }
    return 1;
}

static int get_sha(const char *js, const json_tok_t *t, int n, int obj, const char *key, char *out, size_t cap)
{
    if (json_get_str(js, t, n, obj, key, out, cap) < 0) return -1;
    return (int)strlen(out);
}

static int id_ok(const char *id)
{
    size_t n = strlen(id);
    if (!n || n > 64) return 0;
    for (size_t i = 0; i < n; i++) {
        char c = id[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-')) return 0;
    }
    return strchr(id, '.') != 0;
}

// ------------------------------------------------------------ manifests
struct mfile { char *path; uint64_t size; char sha[65]; int seen; };
struct manifest {
    char *raw; size_t raw_len;
    char id[65];
    int version;
    struct mfile *files;
    int nfiles;
};

static void manifest_free(struct manifest *m)
{
    for (int i = 0; i < m->nfiles; i++) free(m->files[i].path);
    free(m->files);
    free(m->raw);
    memset(m, 0, sizeof *m);
}

// Parse id, version, files[]. Takes ownership of raw.
static int manifest_parse(struct manifest *m, char *raw, size_t len)
{
    memset(m, 0, sizeof *m);
    m->raw = raw; m->raw_len = len;
    int max = (int)(len / 2) + 64;
    json_tok_t *t = malloc(sizeof *t * (size_t)max);
    if (!t) return PIN_E_NOMEM;
    int n = json_parse(raw, len, t, max), r = PINSYS_E_FORMAT;
    int64_t v = 0;
    if (n <= 0 || json_get_str(raw, t, n, 0, "id", m->id, sizeof m->id) < 0 || !id_ok(m->id) ||
        json_get_int(raw, t, n, 0, "version", &v) < 0 || v < 1)
        goto out;
    m->version = (int)v;
    int fa = json_obj_get(raw, t, n, 0, "files");
    if (fa < 0) goto out;
    int cnt = t[fa].size;
    m->files = calloc((size_t)(cnt ? cnt : 1), sizeof *m->files);
    if (!m->files) { r = PIN_E_NOMEM; goto out; }
    for (int i = 0; i < cnt; i++) {
        int o = json_arr_get(t, n, fa, i);
        char path[256];
        int64_t size;
        struct mfile *f = &m->files[m->nfiles];
        if (o < 0 || json_get_str(raw, t, n, o, "path", path, sizeof path) < 0 || !pinsys_path_ok(path) ||
            json_get_int(raw, t, n, o, "size", &size) < 0 || size < 0 ||
            get_sha(raw, t, n, o, "sha256", f->sha, sizeof f->sha) != 64 || !strcmp(path, "manifest.json"))
            goto out;
        f->path = strdup(path);
        f->size = (uint64_t)size;
        m->nfiles++;
    }
    r = 0;
out:
    free(t);
    return r;
}

static struct mfile *manifest_find(struct manifest *m, const char *path)
{
    for (int i = 0; i < m->nfiles; i++)
        if (!strcmp(m->files[i].path, path)) return &m->files[i];
    return 0;
}

static int manifest_load(const char *dir, struct manifest *m)
{
    char p[160];
    snprintf(p, sizeof p, "%s/manifest.json", dir);
    size_t len;
    char *raw = pinsys_read_file(PIN_ROOT_CARD, p, &len);
    if (!raw) return PIN_E_NOENT;
    int r = manifest_parse(m, raw, len);
    if (r) manifest_free(m);
    return r;
}

int pinsys_installed_version(const char *id)
{
    char d[100];
    struct manifest m;
    snprintf(d, sizeof d, PINSYS_GAMES "/%s", id);
    if (manifest_load(d, &m)) return 0;
    int v = m.version;
    manifest_free(&m);
    return v;
}

// ------------------------------------------------------------ zstd -> tar stream
struct unpack {
    tar_reader tar;
    int err;
    volatile int *progress;
    uint64_t in_total, in_done;
};

static int unpack_file(const char *pkg, struct unpack *u)
{
    struct pin_stat st;
    if (A->fs_stat(PIN_ROOT_CARD, pkg, &st) < 0) return pinsys_fail(PIN_E_NOENT, "%s not found", pkg);
    u->in_total = st.size;
    int fd = A->fs_open(PIN_ROOT_CARD, pkg, PIN_O_READ);
    if (fd < 0) return pinsys_fail(fd, "cannot open %s", pkg);
    ZSTD_DStream *z = ZSTD_createDStream();
    if (!z) { A->fs_close(fd); return PIN_E_NOMEM; }
    ZSTD_DCtx_setParameter(z, ZSTD_d_windowLogMax, 31);
    size_t inc = ZSTD_DStreamInSize(), outc = ZSTD_DStreamOutSize();
    uint8_t *in = malloc(inc), *out = malloc(outc);
    int r = 0, tr = TAR_OK;
    if (!in || !out) { r = PIN_E_NOMEM; goto done; }
    tar_init(&u->tar);
    for (;;) {
        int64_t k = A->fs_read(fd, in, inc);
        if (k < 0) { r = pinsys_fail((int)k, "read error in %s", pkg); goto done; }
        if (k == 0) break;
        u->in_done += (uint64_t)k;
        if (u->progress && u->in_total) *u->progress = (int)(u->in_done * 1000 / u->in_total);
        ZSTD_inBuffer ib = { in, (size_t)k, 0 };
        while (ib.pos < ib.size) {
            ZSTD_outBuffer ob = { out, outc, 0 };
            size_t zr = ZSTD_decompressStream(z, &ob, &ib);
            if (ZSTD_isError(zr)) { r = pinsys_fail(PINSYS_E_FORMAT, "%s: zstd: %s", pkg, ZSTD_getErrorName(zr)); goto done; }
            if (ob.pos && tr == TAR_OK) {
                tr = tar_feed(&u->tar, out, ob.pos);
                if (tr < 0) { r = u->err ? u->err : pinsys_fail(PINSYS_E_FORMAT, "%s: bad tar (%d)", pkg, tr); goto done; }
            }
            pinsys_busy();
        }
    }
    if (tr != TAR_END && tar_finish(&u->tar) != TAR_OK) r = pinsys_fail(PINSYS_E_FORMAT, "%s: truncated", pkg);
done:
    free(in); free(out);
    ZSTD_freeDStream(z);
    A->fs_close(fd);
    return r;
}

// ------------------------------------------------------------ file writer with sha
struct wfile { int fd; sha256_ctx sha; uint64_t n; };

static int wopen(struct wfile *w, const char *path)
{
    pinsys_card_mkdirs(path);
    w->fd = A->fs_open(PIN_ROOT_CARD, path, PIN_O_WRITE | PIN_O_CREATE | PIN_O_TRUNC);
    sha256_init(&w->sha);
    w->n = 0;
    return w->fd < 0 ? w->fd : 0;
}
static int wwrite(struct wfile *w, const void *p, size_t n)
{
    sha256_update(&w->sha, p, n);
    w->n += n;
    size_t done = 0;
    while (done < n) {
        int64_t k = A->fs_write(w->fd, (const uint8_t *)p + done, n - done);
        if (k <= 0) return k < 0 ? (int)k : PIN_E_IO;
        done += (size_t)k;
    }
    return 0;
}
static void wclose(struct wfile *w, char hex[65])
{
    uint8_t d[32];
    sha256_final(&w->sha, d);
    sha256_hex(d, hex);
    if (w->fd >= 0) { A->fs_sync(w->fd); A->fs_close(w->fd); }
    w->fd = -1;
}

// Swap stage -> games/<id> (old version removed afterwards).
static int swap_in(const char *id, const char *stage)
{
    char cur[100], old[100];
    snprintf(cur, sizeof cur, PINSYS_GAMES "/%s", id);
    snprintf(old, sizeof old, PINSYS_GAMES "/%s.old", id);
    pinsys_rmtree(PIN_ROOT_CARD, old);
    struct pin_stat st;
    int had = A->fs_stat(PIN_ROOT_CARD, cur, &st) >= 0;
    if (had) {
        int r = A->fs_rename(PIN_ROOT_CARD, cur, old);
        if (r < 0) return pinsys_fail(r, "cannot move %s aside", cur);
    }
    int r = A->fs_rename(PIN_ROOT_CARD, stage, cur);
    if (r < 0) {
        if (had) A->fs_rename(PIN_ROOT_CARD, old, cur);
        return pinsys_fail(r, "cannot swap in %s", stage);
    }
    pinsys_rmtree(PIN_ROOT_CARD, old);
    pinsys_apps_changed++;                   // engines/formats registry rescans
    return 0;
}

// ------------------------------------------------------------ full packages
struct full {
    struct unpack u;
    struct manifest m;
    int have_manifest;
    char *mbuf; size_t mlen;
    char stage[100];
    struct mfile *cur;
    struct wfile w;
    uint32_t flags;
};

static int full_entry(void *ctx, const char *path, uint64_t size, int type)
{
    struct full *f = ctx;
    if (type == TAR_DIR) { f->cur = 0; return 0; }
    if (type != TAR_FILE) { f->u.err = pinsys_fail(PINSYS_E_FORMAT, "package: unsupported entry %s", path); return -1; }
    if (!f->have_manifest) {
        if (strcmp(path, "manifest.json") || size > (4u << 20)) {
            f->u.err = pinsys_fail(PINSYS_E_FORMAT, "package: manifest.json must come first");
            return -1;
        }
        f->mbuf = malloc((size_t)size + 1);
        f->mlen = 0;
        return f->mbuf ? 0 : -1;
    }
    f->cur = manifest_find(&f->m, path);
    if (!f->cur || f->cur->seen || f->cur->size != size) {
        f->u.err = pinsys_fail(PINSYS_E_FORMAT, "package: %s is not in the manifest (or size differs)", path);
        return -1;
    }
    char p[400];
    snprintf(p, sizeof p, "%s/%s", f->stage, path);
    if (wopen(&f->w, p) < 0) { f->u.err = pinsys_fail(f->w.fd, "cannot write %s", p); return -1; }
    return 0;
}

static int full_data(void *ctx, const void *d, size_t n)
{
    struct full *f = ctx;
    if (!f->have_manifest) { memcpy(f->mbuf + f->mlen, d, n); f->mlen += n; return 0; }
    if (!f->cur) return 0;
    int r = wwrite(&f->w, d, n);
    if (r) { f->u.err = pinsys_fail(r, "write error (card full?)"); return -1; }
    return 0;
}

static int full_end(void *ctx)
{
    struct full *f = ctx;
    if (!f->have_manifest) {
        f->mbuf[f->mlen] = 0;
        int r = manifest_parse(&f->m, f->mbuf, f->mlen);
        f->mbuf = 0;
        if (r) { f->u.err = pinsys_fail(PINSYS_E_FORMAT, "package: bad manifest.json"); return -1; }
        f->have_manifest = 1;
        int inst = pinsys_installed_version(f->m.id);
        if (inst >= f->m.version && !(f->flags & PINSYS_INSTALL_FORCE)) {
            f->u.err = pinsys_fail(PINSYS_E_OLDER, "%s v%d is installed; package is v%d", f->m.id, inst, f->m.version);
            return -1;
        }
        snprintf(f->stage, sizeof f->stage, PINSYS_GAMES "/%s.new", f->m.id);
        pinsys_rmtree(PIN_ROOT_CARD, f->stage);
        return 0;
    }
    if (!f->cur) return 0;
    char hex[65];
    wclose(&f->w, hex);
    if (f->w.n != f->cur->size || strcmp(hex, f->cur->sha)) {
        f->u.err = pinsys_fail(PINSYS_E_VERIFY, "package: %s fails its sha256", f->cur->path);
        return -1;
    }
    f->cur->seen = 1;
    f->cur = 0;
    return 0;
}

int pinsys_install_package(const char *pkg, uint32_t flags, char *id_out, volatile int *progress)
{
    struct full *f = calloc(1, sizeof *f);
    if (!f) return PIN_E_NOMEM;
    f->flags = flags;
    f->w.fd = -1;
    f->u.progress = progress;
    f->u.tar.on_entry = full_entry;
    f->u.tar.on_data = full_data;
    f->u.tar.on_end = full_end;
    f->u.tar.u = f;
    int r = unpack_file(pkg, &f->u);
    if (f->w.fd >= 0) { char h[65]; wclose(&f->w, h); }
    if (!r && !f->have_manifest) r = pinsys_fail(PINSYS_E_FORMAT, "package: empty");
    for (int i = 0; !r && i < f->m.nfiles; i++)
        if (!f->m.files[i].seen) r = pinsys_fail(PINSYS_E_FORMAT, "package: %s missing", f->m.files[i].path);
    if (!r) {
        char p[120];
        snprintf(p, sizeof p, "%s/manifest.json", f->stage);
        r = pinsys_write_file(PIN_ROOT_CARD, p, f->m.raw, f->m.raw_len);
        if (!r) r = swap_in(f->m.id, f->stage);
        if (!r) {
            char sd[100];
            snprintf(sd, sizeof sd, PINSYS_SAVES "/%s/x", f->m.id);
            pinsys_card_mkdirs(sd);          // the save folder exists from install on
            if (id_out) snprintf(id_out, 65, "%s", f->m.id);
            pin_log("pinsys: installed %s v%d", f->m.id, f->m.version);
        }
    }
    if (r && f->stage[0]) pinsys_rmtree(PIN_ROOT_CARD, f->stage);
    free(f->mbuf);
    manifest_free(&f->m);
    free(f);
    if (progress) *progress = 1000;
    return r;
}

// ------------------------------------------------------------ deltas (5.1)
struct dpath { char *path; char from_sha[65], to_sha[65]; uint64_t to_size; int window_log; int seen; };
struct delta {
    struct unpack u;
    const char *id;
    const char *base;            // folder with the version we patch from
    char out[100];               // stage folder being written
    struct manifest basem, newm;
    int from, to, member;        // member index in the tar
    char *buf; size_t blen, bcap;
    struct dpath *added, *patched;
    int nadded, npatched;
    char **unchanged; int nunch;
    // current member
    int kind;                    // 0 none, 1 json buffer, 2 added file, 3 patch
    struct dpath *cur;
    struct wfile w;
    uint8_t *old; size_t old_len;
    ZSTD_DCtx *dz;
    uint8_t *zout;
};

static void dpaths_free(struct dpath *p, int n) { for (int i = 0; i < n; i++) free(p[i].path); free(p); }

static int parse_delta_json(struct delta *d, char *js, size_t len)
{
    int max = (int)(len / 2) + 64, r = PINSYS_E_FORMAT;
    json_tok_t *t = malloc(sizeof *t * (size_t)max);
    if (!t) return PIN_E_NOMEM;
    int n = json_parse(js, len, t, max);
    char id[65];
    int64_t fmt = 0, from = 0, to = 0;
    if (n <= 0 || json_get_int(js, t, n, 0, "format", &fmt) < 0 || fmt != 1 ||
        json_get_str(js, t, n, 0, "id", id, sizeof id) < 0 || strcmp(id, d->id) ||
        json_get_int(js, t, n, 0, "from", &from) < 0 || json_get_int(js, t, n, 0, "to", &to) < 0)
        goto out;
    d->from = (int)from; d->to = (int)to;
    const char *lists[3] = { "added", "unchanged", "patched" };
    for (int L = 0; L < 3; L++) {
        int a = json_obj_get(js, t, n, 0, lists[L]);
        if (a < 0) goto out;
        int cnt = t[a].size;
        if (L == 1) { d->unchanged = calloc((size_t)cnt + 1, sizeof(char *)); if (!d->unchanged) goto out; }
        else {
            struct dpath *p = calloc((size_t)cnt + 1, sizeof *p);
            if (!p) goto out;
            if (L == 0) d->added = p; else d->patched = p;
        }
        for (int i = 0; i < cnt; i++) {
            int e = json_arr_get(t, n, a, i);
            char path[256];
            if (L < 2) {
                if (e < 0 || json_str(js, &t[e], path, sizeof path) < 0 || !pinsys_path_ok(path)) goto out;
                if (L == 0) d->added[d->nadded++].path = strdup(path);
                else d->unchanged[d->nunch++] = strdup(path);
            } else {
                struct dpath *p = &d->patched[d->npatched];
                int64_t sz, wl = 27;
                if (e < 0 || json_get_str(js, t, n, e, "path", path, sizeof path) < 0 || !pinsys_path_ok(path) ||
                    get_sha(js, t, n, e, "from_sha256", p->from_sha, sizeof p->from_sha) != 64 ||
                    get_sha(js, t, n, e, "to_sha256", p->to_sha, sizeof p->to_sha) != 64 ||
                    json_get_int(js, t, n, e, "to_size", &sz) < 0)
                    goto out;
                json_get_int(js, t, n, e, "window_log", &wl);
                p->to_size = (uint64_t)sz;
                p->window_log = wl < 10 ? 10 : wl > 31 ? 31 : (int)wl;
                p->path = strdup(path);
                d->npatched++;
            }
        }
    }
    r = 0;
out:
    free(t);
    return r;
}

static struct dpath *dfind(struct dpath *p, int n, const char *path)
{
    for (int i = 0; i < n; i++) if (!strcmp(p[i].path, path)) return &p[i];
    return 0;
}

static int d_entry(void *ctx, const char *path, uint64_t size, int type)
{
    struct delta *d = ctx;
    d->member++;
    d->kind = 0;
    if (type == TAR_DIR) return 0;
    if (type != TAR_FILE) goto bad;
    if (d->member <= 2) {
        if (strcmp(path, d->member == 1 ? "delta.json" : "manifest.json") || size > (4u << 20)) goto bad;
        free(d->buf);
        d->buf = malloc((size_t)size + 1);
        d->blen = 0;
        d->kind = 1;
        return d->buf ? 0 : -1;
    }
    char p[400];
    if (!strncmp(path, "files/", 6)) {
        d->cur = dfind(d->added, d->nadded, path + 6);
        if (!d->cur || d->cur->seen) goto bad;
        snprintf(p, sizeof p, "%s/%s", d->out, d->cur->path);
        if (wopen(&d->w, p) < 0) { d->u.err = pinsys_fail(d->w.fd, "cannot write %s", p); return -1; }
        d->kind = 2;
        return 0;
    }
    size_t n = strlen(path);
    if (!strncmp(path, "patches/", 8) && n > 12 && !strcmp(path + n - 4, ".zst")) {
        char rel[256];
        snprintf(rel, sizeof rel, "%.*s", (int)(n - 12), path + 8);
        d->cur = dfind(d->patched, d->npatched, rel);
        if (!d->cur || d->cur->seen) goto bad;
        // the old file fully in RAM, checked against from_sha256
        snprintf(p, sizeof p, "%s/%s", d->base, rel);
        free(d->old);
        d->old = pinsys_read_file(PIN_ROOT_CARD, p, &d->old_len);
        if (!d->old) { d->old = malloc(1); d->old_len = 0; struct pin_stat st;
                       if (A->fs_stat(PIN_ROOT_CARD, p, &st) < 0 || st.size) goto bad; }
        uint8_t h[32]; char hex[65];
        sha256(d->old, d->old_len, h);
        sha256_hex(h, hex);
        if (strcmp(hex, d->cur->from_sha)) { d->u.err = pinsys_fail(PINSYS_E_VERIFY, "delta: installed %s differs", rel); return -1; }
        if (!d->dz) d->dz = ZSTD_createDCtx();
        if (!d->zout) d->zout = malloc(ZSTD_DStreamOutSize());
        if (!d->dz || !d->zout) return -1;
        ZSTD_DCtx_reset(d->dz, ZSTD_reset_session_and_parameters);
        ZSTD_DCtx_setParameter(d->dz, ZSTD_d_windowLogMax, d->cur->window_log);
        ZSTD_DCtx_refPrefix(d->dz, d->old, d->old_len);
        snprintf(p, sizeof p, "%s/%s", d->out, rel);
        if (wopen(&d->w, p) < 0) { d->u.err = pinsys_fail(d->w.fd, "cannot write %s", p); return -1; }
        d->kind = 3;
        return 0;
    }
bad:
    d->u.err = pinsys_fail(PINSYS_E_FORMAT, "delta: unexpected member %s", path);
    return -1;
}

static int d_data(void *ctx, const void *p, size_t n)
{
    struct delta *d = ctx;
    if (d->kind == 1) { memcpy(d->buf + d->blen, p, n); d->blen += n; return 0; }
    if (d->kind == 2) return wwrite(&d->w, p, n) ? -1 : 0;
    if (d->kind == 3) {
        ZSTD_inBuffer ib = { p, n, 0 };
        while (ib.pos < ib.size) {
            ZSTD_outBuffer ob = { d->zout, ZSTD_DStreamOutSize(), 0 };
            size_t zr = ZSTD_decompressStream(d->dz, &ob, &ib);
            if (ZSTD_isError(zr)) { d->u.err = pinsys_fail(PINSYS_E_FORMAT, "delta patch %s: %s", d->cur->path, ZSTD_getErrorName(zr)); return -1; }
            if (ob.pos && wwrite(&d->w, d->zout, ob.pos)) return -1;
        }
    }
    return 0;
}

static int d_end(void *ctx)
{
    struct delta *d = ctx;
    if (d->kind == 1) {
        d->buf[d->blen] = 0;
        if (d->member == 1) {
            if (parse_delta_json(d, d->buf, d->blen)) { d->u.err = pinsys_fail(PINSYS_E_FORMAT, "delta: bad delta.json"); return -1; }
            if (d->from != d->basem.version) {
                d->u.err = pinsys_fail(PINSYS_E_FORMAT, "delta %d->%d does not apply to v%d", d->from, d->to, d->basem.version);
                return -1;
            }
        } else {
            if (manifest_parse(&d->newm, d->buf, d->blen) || d->newm.version != d->to || strcmp(d->newm.id, d->id)) {
                d->buf = 0;
                d->u.err = pinsys_fail(PINSYS_E_FORMAT, "delta: bad manifest.json");
                return -1;
            }
        }
        d->buf = 0;                  // owned by the manifest now (or freed by parse_delta_json's caller)
        return 0;
    }
    if (d->kind == 2 || d->kind == 3) {
        char hex[65];
        wclose(&d->w, hex);
        if (d->kind == 3) {
            if (d->w.n != d->cur->to_size || strcmp(hex, d->cur->to_sha)) {
                d->u.err = pinsys_fail(PINSYS_E_VERIFY, "delta: patched %s fails its sha256", d->cur->path);
                return -1;
            }
            free(d->old); d->old = 0;
        } else {
            struct mfile *mf = manifest_find(&d->newm, d->cur->path);
            if (!mf || mf->size != d->w.n || strcmp(mf->sha, hex)) {
                d->u.err = pinsys_fail(PINSYS_E_VERIFY, "delta: added %s fails its sha256", d->cur->path);
                return -1;
            }
        }
        d->cur->seen = 1;
    }
    d->kind = 0;
    return 0;
}

static int copy_verified(const char *from, const char *to, const struct mfile *mf)
{
    int in = A->fs_open(PIN_ROOT_CARD, from, PIN_O_READ);
    if (in < 0) return in;
    struct wfile w;
    if (wopen(&w, to) < 0) { A->fs_close(in); return w.fd; }
    static uint8_t buf[65536];
    int64_t k;
    int r = 0;
    while ((k = A->fs_read(in, buf, sizeof buf)) > 0) {
        if ((r = wwrite(&w, buf, (size_t)k))) break;
        pinsys_busy();
    }
    A->fs_close(in);
    char hex[65];
    wclose(&w, hex);
    if (k < 0) return (int)k;
    if (r) return r;
    if (w.n != mf->size || strcmp(hex, mf->sha)) return PINSYS_E_VERIFY;
    return 0;
}

static int apply_one(const char *id, const char *base, const char *out, const char *delta_path, volatile int *progress)
{
    struct delta *d = calloc(1, sizeof *d);
    if (!d) return PIN_E_NOMEM;
    d->id = id;
    d->base = base;
    d->w.fd = -1;
    snprintf(d->out, sizeof d->out, "%s", out);
    int r = manifest_load(base, &d->basem);
    if (r) { r = pinsys_fail(r, "no installed manifest in %s", base); goto done; }
    pinsys_rmtree(PIN_ROOT_CARD, out);
    d->u.progress = progress;
    d->u.tar.on_entry = d_entry;
    d->u.tar.on_data = d_data;
    d->u.tar.on_end = d_end;
    d->u.tar.u = d;
    r = unpack_file(delta_path, &d->u);
    if (d->w.fd >= 0) { char h[65]; wclose(&d->w, h); }
    if (r) goto done;
    if (d->member < 2 || !d->newm.raw) { r = pinsys_fail(PINSYS_E_FORMAT, "delta: incomplete"); goto done; }
    for (int i = 0; i < d->nadded; i++) if (!d->added[i].seen) { r = pinsys_fail(PINSYS_E_FORMAT, "delta: %s missing", d->added[i].path); goto done; }
    for (int i = 0; i < d->npatched; i++) if (!d->patched[i].seen) { r = pinsys_fail(PINSYS_E_FORMAT, "delta: patch %s missing", d->patched[i].path); goto done; }
    // unchanged files: copy, verifying against the new manifest
    for (int i = 0; i < d->nunch; i++) {
        struct mfile *mf = manifest_find(&d->newm, d->unchanged[i]);
        if (!mf) { r = pinsys_fail(PINSYS_E_FORMAT, "delta: unchanged %s not in manifest", d->unchanged[i]); goto done; }
        char a[400], b[400];
        snprintf(a, sizeof a, "%s/%s", base, mf->path);
        snprintf(b, sizeof b, "%s/%s", out, mf->path);
        if ((r = copy_verified(a, b, mf))) { r = pinsys_fail(r, "delta: copying %s failed", mf->path); goto done; }
        mf->seen = 1;
    }
    // every file of the new manifest is accounted for
    for (int i = 0; i < d->newm.nfiles; i++) {
        struct mfile *mf = &d->newm.files[i];
        if (mf->seen || dfind(d->added, d->nadded, mf->path) || dfind(d->patched, d->npatched, mf->path)) continue;
        r = pinsys_fail(PINSYS_E_FORMAT, "delta: %s not provided", mf->path);
        goto done;
    }
    {
        char p[120];
        snprintf(p, sizeof p, "%s/manifest.json", out);
        r = pinsys_write_file(PIN_ROOT_CARD, p, d->newm.raw, d->newm.raw_len);
    }
done:
    if (r) pinsys_rmtree(PIN_ROOT_CARD, out);
    free(d->buf); free(d->old); free(d->zout);
    if (d->dz) ZSTD_freeDCtx(d->dz);
    dpaths_free(d->added, d->nadded);
    dpaths_free(d->patched, d->npatched);
    for (int i = 0; i < d->nunch; i++) free(d->unchanged[i]);
    free(d->unchanged);
    manifest_free(&d->basem);
    manifest_free(&d->newm);
    free(d);
    return r;
}

int pinsys_apply_deltas(const char *id, const char *const *deltas, int count, volatile int *progress)
{
    if (!id_ok(id) || count < 1) return PIN_E_INVAL;
    char inst[100], st[2][100];
    snprintf(inst, sizeof inst, PINSYS_GAMES "/%s", id);
    snprintf(st[0], sizeof st[0], PINSYS_GAMES "/%s.new", id);
    snprintf(st[1], sizeof st[1], PINSYS_GAMES "/%s.new2", id);
    const char *base = inst;
    int r = 0, cur = 0;
    for (int i = 0; i < count; i++) {
        r = apply_one(id, base, st[cur], deltas[i], 0);
        if (r) break;
        if (progress) *progress = (i + 1) * 1000 / count;
        if (base != inst) pinsys_rmtree(PIN_ROOT_CARD, base);
        base = st[cur];
        cur ^= 1;
    }
    if (!r) r = swap_in(id, base);
    pinsys_rmtree(PIN_ROOT_CARD, st[0]);
    pinsys_rmtree(PIN_ROOT_CARD, st[1]);
    if (!r) pin_log("pinsys: %s updated by %d delta(s) to v%d", id, count, pinsys_installed_version(id));
    return r;
}

int pinsys_uninstall(const char *id, int with_saves)
{
    if (!id_ok(id)) return PIN_E_INVAL;
    char p[100];
    snprintf(p, sizeof p, PINSYS_GAMES "/%s", id);
    int r = pinsys_rmtree(PIN_ROOT_CARD, p);
    pinsys_apps_changed++;
    snprintf(p, sizeof p, "pinstant/media/%s", id);
    pinsys_rmtree(PIN_ROOT_CARD, p);
    if (with_saves) { snprintf(p, sizeof p, PINSYS_SAVES "/%s", id); pinsys_rmtree(PIN_ROOT_CARD, p); }
    pinsys_game_clear_origin(id);
    return r;
}

int pinsys_install_inbox(volatile int *progress)
{
    int fd = A->fs_open(PIN_ROOT_CARD, PINSYS_INBOX, PIN_O_READ | PIN_O_DIRECTORY);
    if (fd < 0) return 0;
    char names[32][256];
    int n = 0;
    struct pin_dirent e;
    while (n < 32 && A->fs_readdir(fd, &e) == 1) {
        size_t l = strlen(e.name);
        if (e.type == PIN_FT_FILE && l > 8 && !strcmp(e.name + l - 8, ".tar.zst")) memcpy(names[n++], e.name, 256);
    }
    A->fs_close(fd);
    int ok = 0;
    for (int i = 0; i < n; i++) {
        char p[300];
        snprintf(p, sizeof p, PINSYS_INBOX "/%s", names[i]);
        char id[65] = "";
        int r = pinsys_install_package(p, 0, id, progress);
        if (r == 0 || r == PINSYS_E_OLDER) A->fs_remove(PIN_ROOT_CARD, p);
        if (r == 0) { ok++; pinsys_game_clear_origin(id); }   // sideloaded (7a)
    }
    return ok;
}

// ------------------------------------------------------------ from the marketplace
int pinsys_needs_console_update(const char *js, const json_tok_t *t, int n, int obj)
{
    int v = obj >= 0 ? json_obj_get(js, t, n, obj, "needs_console_update") : -1, b = 0;
    return v >= 0 && !json_bool(js, &t[v], &b) && b;
}

// PINSYS_E_CONSOLE with a readable message when the server says so.
static int console_check(const char *id, const char *js, const json_tok_t *t, int n)
{
    if (!pinsys_needs_console_update(js, t, n, 0)) return 0;
    uint32_t ma, mi;
    int64_t gma = 0, gmi = 0;
    pinsys_console_abi(&ma, &mi);
    int ab = json_obj_get(js, t, n, 0, "abi");
    if (ab >= 0 && t[ab].type == JSON_OBJ) { json_get_int(js, t, n, ab, "major", &gma); json_get_int(js, t, n, ab, "minor", &gmi); }
    if (gma) return pinsys_fail(PINSYS_E_CONSOLE, "%s needs a console system update (game ABI %d.%d, console %u.%u)", id, (int)gma, (int)gmi, (unsigned)ma, (unsigned)mi);
    return pinsys_fail(PINSYS_E_CONSOLE, "%s needs a console system update (console ABI %u.%u)", id, (unsigned)ma, (unsigned)mi);
}

static int get_full(const char *id, const char *js, json_tok_t *t, int n, int obj, volatile int *progress)
{
    char url[300], sha[65], pkg[200];
    int64_t size = 0, ver = 0;
    if (obj < 0 || json_get_str(js, t, n, obj, "url", url, sizeof url) < 0 ||
        json_get_int(js, t, n, obj, "size", &size) < 0 || get_sha(js, t, n, obj, "sha256", sha, sizeof sha) != 64)
        return pinsys_fail(PINSYS_E_FORMAT, "no package for %s", id);
    json_get_int(js, t, n, obj, "version", &ver);
    snprintf(pkg, sizeof pkg, PINSYS_CACHE "/%s-%d.tar.zst", id, (int)ver);
    int r = pinsys_download(url, pkg, (uint64_t)size, sha, 0);
    if (r) return r;
    r = pinsys_install_package(pkg, PINSYS_INSTALL_FORCE, 0, progress);
    A->fs_remove(PIN_ROOT_CARD, pkg);
    return r ? r : (int)ver;
}

int pinsys_get_game(const char *id, volatile int *progress)
{
    char path[160], *js = 0;
    size_t len;
    snprintf(path, sizeof path, "/api/v1/games/%s", id);
    int st = pinsys_api("GET", path, 0, 1, &js, &len);          // signed in: the publisher's own pending version too
    if (st != 200) { free(js); return st < 0 ? st : pinsys_fail(PINSYS_E_STATUS, "game %s: HTTP %d", id, st); }
    json_tok_t *t = malloc(sizeof *t * 4096);
    int n = t ? json_parse(js, len, t, 4096) : -1;
    int pk = n > 0 ? json_obj_get(js, t, n, 0, "package") : -1;
    if (pk < 0 && n > 0) pk = json_obj_get(js, t, n, 0, "full");
    int r = n <= 0 ? pinsys_fail(PINSYS_E_FORMAT, "bad JSON") : console_check(id, js, t, n);
    if (!r) r = get_full(id, js, t, n, pk, progress);
    if (r >= 0) pinsys_game_set_origin(id, pinsys_store_active());   // 7a: updates come from here
    free(t); free(js);
    return r;
}

static int update_game(const char *id, volatile int *progress);

// 7a: updates and deltas only from the game's origin store.
int pinsys_update_game(const char *id, volatile int *progress)
{
    if (!pinsys_installed_version(id)) return pinsys_get_game(id, progress);
    int was = pinsys_enter_origin(id);
    if (was < 0) return was;
    int r = update_game(id, progress);
    pinsys_store_use(was);
    return r;
}

static int update_game(const char *id, volatile int *progress)
{
    int from = pinsys_installed_version(id);
    char path[200], *js = 0;
    size_t len;
    snprintf(path, sizeof path, "/api/v1/games/%s/update?from=%d", id, from);
    int st = pinsys_api("GET", path, 0, 1, &js, &len);
    if (st != 200) { free(js); return st < 0 ? st : pinsys_fail(PINSYS_E_STATUS, "update %s: HTTP %d", id, st); }
    json_tok_t *t = malloc(sizeof *t * 4096);
    int n = t ? json_parse(js, len, t, 4096) : -1, r = 0;
    int64_t latest = 0, dsize = 0, fsize = 0;
    if (n <= 0 || json_get_int(js, t, n, 0, "latest", &latest) < 0) { r = pinsys_fail(PINSYS_E_FORMAT, "bad update plan"); goto out; }
    if (latest <= from) goto out;                     // up to date
    if ((r = console_check(id, js, t, n))) goto out;
    int full = json_obj_get(js, t, n, 0, "full");
    int da = json_obj_get(js, t, n, 0, "deltas");
    json_get_int(js, t, n, 0, "deltas_size", &dsize);
    if (full >= 0) json_get_int(js, t, n, full, "size", &fsize);
    if (da >= 0 && t[da].size > 0 && t[da].size <= 64 && dsize < fsize) {
        int cnt = t[da].size;
        char (*paths)[200] = malloc((size_t)cnt * 200);
        const char **pp = malloc(sizeof(char *) * (size_t)cnt);
        if (!paths || !pp) { free(paths); free(pp); r = PIN_E_NOMEM; goto out; }
        for (int i = 0; i < cnt && !r; i++) {
            int o = json_arr_get(t, n, da, i);
            char url[300], sha[65];
            int64_t sz = 0, f = 0, to = 0;
            if (o < 0 || json_get_str(js, t, n, o, "url", url, sizeof url) < 0 || json_get_int(js, t, n, o, "size", &sz) < 0 ||
                get_sha(js, t, n, o, "sha256", sha, sizeof sha) != 64 || json_get_int(js, t, n, o, "from", &f) < 0 ||
                json_get_int(js, t, n, o, "to", &to) < 0) { r = pinsys_fail(PINSYS_E_FORMAT, "bad delta entry"); break; }
            snprintf(paths[i], 200, PINSYS_CACHE "/%s-%d-%d.delta.tar.zst", id, (int)f, (int)to);
            pp[i] = paths[i];
            r = pinsys_download(url, paths[i], (uint64_t)sz, sha, 0);
        }
        if (!r) r = pinsys_apply_deltas(id, pp, cnt, progress);
        for (int i = 0; i < cnt; i++) A->fs_remove(PIN_ROOT_CARD, paths[i]);
        free(paths); free(pp);
        if (r) {                                       // fall back to the full package
            pin_logl(PIN_LOG_WARN, "pinsys: delta update of %s failed (%s), using the full package", id, pinsys_last_error());
            r = get_full(id, js, t, n, full, progress);
        } else r = (int)latest;
    } else {
        r = get_full(id, js, t, n, full, progress);
    }
out:
    free(t); free(js);
    return r;
}
