/*
 * d3d_reflect.c - Clean-room DXBC shader reflection (D3DCOMPILER_43.dll!D3DReflect)
 * Parses standard DXBC RDEF / ISGN / OSGN / OSG5 / ISG1 / OSG1 / PCSG chunks and
 * exposes ID3D11ShaderReflection, ID3D11ShaderReflectionConstantBuffer,
 * ID3D11ShaderReflectionVariable, and ID3D11ShaderReflectionType to 32-bit guest code.
 */
#include "tmrt.h"
#include "tmcom.h"
#include <stdlib.h>
#include <string.h>

extern uint32_t tm_heap_process(void);
extern uint32_t tm_heap_alloc(uint32_t h, uint32_t flags, uint32_t size);
extern int      tm_heap_free(uint32_t h, uint32_t flags, uint32_t p);

static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint16_t le16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

typedef struct ReflObj ReflObj;
typedef struct ReflCB  ReflCB;
typedef struct ReflVar ReflVar;

struct ReflVar {
    ReflCB  *cb;
    uint32_t name_va;
    uint32_t start_offset;
    uint32_t size;
    uint32_t flags;
    uint32_t default_val_va;
    uint32_t start_tex, tex_size;
    uint32_t start_smp, smp_size;
    uint16_t var_class, var_type, rows, cols, elements, members;
    uint32_t type_name_va;
    uint32_t g_var_obj;
    uint32_t g_type_obj;
};

struct ReflCB {
    ReflObj *refl;
    uint32_t name_va;
    uint32_t cb_type;
    uint32_t var_count;
    uint32_t size;
    uint32_t flags;
    ReflVar *vars;
    uint32_t g_cb_obj;
};

typedef struct {
    uint32_t name_va;
    uint32_t type;
    uint32_t bind_point;
    uint32_t bind_count;
    uint32_t flags;
    uint32_t return_type;
    uint32_t dimension;
    uint32_t num_samples;
} ReflBind;

typedef struct {
    uint32_t sem_name_va;
    uint32_t sem_index;
    uint32_t reg;
    uint32_t sys_val;
    uint32_t comp_type;
    uint8_t  mask;
    uint8_t  rw_mask;
    uint32_t stream;
} ReflSigParam;

struct ReflObj {
    uint32_t g_dxbc;
    uint32_t dxbc_size;
    uint32_t version;
    uint32_t creator_va;
    uint32_t flags;
    uint32_t cb_count;
    ReflCB  *cbs;
    uint32_t bind_count;
    ReflBind *binds;
    uint32_t in_count;
    ReflSigParam *in_params;
    uint32_t out_count;
    ReflSigParam *out_params;
    uint32_t patch_count;
    ReflSigParam *patch_params;
    uint32_t g_invalid_cb;
    uint32_t g_invalid_var;
    uint32_t g_invalid_type;
};

/* Forward COM classes */
static tm_com_class g_cls_refl, g_cls_cb, g_cls_var, g_cls_type;
static int g_refl_init = 0;

/* ---------------------------------------------------------------- Type */
static void rt_GetDesc(void) {
    ReflVar *v = (ReflVar *)tm_com_host(ARG(0));
    uint32_t out = ARG(1);
    if (!v || !out) { RET(E_FAIL, 2); }
    memset(G2H(out), 0, 32);
    wr32(out + 0x00, v->var_class);
    wr32(out + 0x04, v->var_type);
    wr32(out + 0x08, v->rows);
    wr32(out + 0x0C, v->cols);
    wr32(out + 0x10, v->elements);
    wr32(out + 0x14, v->members);
    wr32(out + 0x18, 0);
    wr32(out + 0x1C, v->type_name_va);
    RET(S_OK, 2);
}
static void rt_null_1(void) { RET(0, 1); }
static void rt_null_2(void) { RET(0, 2); }
static void rt_fail_2(void) { RET(E_FAIL, 2); }

/* ---------------------------------------------------------------- Variable */
static void rv_GetDesc(void) {
    ReflVar *v = (ReflVar *)tm_com_host(ARG(0));
    uint32_t out = ARG(1);
    if (!v || !out) { RET(E_FAIL, 2); }
    memset(G2H(out), 0, 36);
    wr32(out + 0x00, v->name_va);
    wr32(out + 0x04, v->start_offset);
    wr32(out + 0x08, v->size);
    wr32(out + 0x0C, v->flags);
    wr32(out + 0x10, v->default_val_va);
    wr32(out + 0x14, v->start_tex);
    wr32(out + 0x18, v->tex_size);
    wr32(out + 0x1C, v->start_smp);
    wr32(out + 0x20, v->smp_size);
    RET(S_OK, 2);
}
static void rv_GetType(void) {
    ReflVar *v = (ReflVar *)tm_com_host(ARG(0));
    RET(v ? v->g_type_obj : 0, 1);
}
static void rv_GetBuffer(void) {
    ReflVar *v = (ReflVar *)tm_com_host(ARG(0));
    RET((v && v->cb) ? v->cb->g_cb_obj : 0, 1);
}
static void rv_GetInterfaceSlot(void) { RET(0xFFFFFFFFu, 2); }

/* ---------------------------------------------------------------- ConstantBuffer */
static void rcb_GetDesc(void) {
    ReflCB *cb = (ReflCB *)tm_com_host(ARG(0));
    uint32_t out = ARG(1);
    if (!cb || !out) { RET(E_FAIL, 2); }
    memset(G2H(out), 0, 20);
    wr32(out + 0x00, cb->name_va);
    wr32(out + 0x04, cb->cb_type);
    wr32(out + 0x08, cb->var_count);
    wr32(out + 0x0C, cb->size);
    wr32(out + 0x10, cb->flags);
    RET(S_OK, 2);
}
static void rcb_GetVariableByIndex(void) {
    ReflCB *cb = (ReflCB *)tm_com_host(ARG(0));
    uint32_t idx = ARG(1);
    if (!cb || idx >= cb->var_count) {
        RET(cb && cb->refl ? cb->refl->g_invalid_var : 0, 2);
    }
    RET(cb->vars[idx].g_var_obj, 2);
}
static void rcb_GetVariableByName(void) {
    ReflCB *cb = (ReflCB *)tm_com_host(ARG(0));
    const char *nm = ARGS(1);
    if (cb && nm) {
        for (uint32_t i = 0; i < cb->var_count; i++) {
            const char *vn = cb->vars[i].name_va ? (const char *)G2H(cb->vars[i].name_va) : "";
            if (strcmp(vn, nm) == 0) { RET(cb->vars[i].g_var_obj, 2); }
        }
    }
    RET(cb && cb->refl ? cb->refl->g_invalid_var : 0, 2);
}

/* ---------------------------------------------------------------- ShaderReflection */
static void refl_destroy(void *host) {
    ReflObj *r = (ReflObj *)host;
    if (!r) return;
    for (uint32_t i = 0; i < r->cb_count; i++) {
        for (uint32_t j = 0; j < r->cbs[i].var_count; j++) {
            if (r->cbs[i].vars[j].g_type_obj) tm_com_release(r->cbs[i].vars[j].g_type_obj, NULL);
            if (r->cbs[i].vars[j].g_var_obj)  tm_com_release(r->cbs[i].vars[j].g_var_obj, NULL);
        }
        free(r->cbs[i].vars);
        if (r->cbs[i].g_cb_obj) tm_com_release(r->cbs[i].g_cb_obj, NULL);
    }
    free(r->cbs);
    free(r->binds);
    free(r->in_params);
    free(r->out_params);
    free(r->patch_params);
    if (r->g_invalid_type) tm_com_release(r->g_invalid_type, NULL);
    if (r->g_invalid_var)  tm_com_release(r->g_invalid_var, NULL);
    if (r->g_invalid_cb)   tm_com_release(r->g_invalid_cb, NULL);
    if (r->g_dxbc) tm_heap_free(tm_heap_process(), 0, r->g_dxbc);
    free(r);
}

static void rf_QI(void) {
    uint32_t pp = ARG(2);
    if (pp) { tm_com_addref(ARG(0)); wr32(pp, ARG(0)); }
    RET(S_OK, 3);
}
static void rf_AddRef(void)  { RET(tm_com_addref(ARG(0)), 1); }
static void rf_Release(void) { RET(tm_com_release(ARG(0), refl_destroy), 1); }

static void rf_GetDesc(void) {
    ReflObj *r = (ReflObj *)tm_com_host(ARG(0));
    uint32_t out = ARG(1);
    if (!r || !out) { RET(E_INVALIDARG, 2); }
    memset(G2H(out), 0, 152);
    wr32(out + 0x00, r->version);
    wr32(out + 0x04, r->creator_va);
    wr32(out + 0x08, r->flags);
    wr32(out + 0x0C, r->cb_count);
    wr32(out + 0x10, r->bind_count);
    wr32(out + 0x14, r->in_count);
    wr32(out + 0x18, r->out_count);
    wr32(out + 0x74, r->patch_count);
    RET(S_OK, 2);
}
static void rf_GetCBByIndex(void) {
    ReflObj *r = (ReflObj *)tm_com_host(ARG(0));
    uint32_t idx = ARG(1);
    if (!r || idx >= r->cb_count) { RET(r ? r->g_invalid_cb : 0, 2); }
    RET(r->cbs[idx].g_cb_obj, 2);
}
static void rf_GetCBByName(void) {
    ReflObj *r = (ReflObj *)tm_com_host(ARG(0));
    const char *nm = ARGS(1);
    if (r && nm) {
        for (uint32_t i = 0; i < r->cb_count; i++) {
            const char *cn = r->cbs[i].name_va ? (const char *)G2H(r->cbs[i].name_va) : "";
            if (strcmp(cn, nm) == 0) { RET(r->cbs[i].g_cb_obj, 2); }
        }
    }
    RET(r ? r->g_invalid_cb : 0, 2);
}
static void write_bind(uint32_t out, const ReflBind *b) {
    wr32(out + 0x00, b->name_va);
    wr32(out + 0x04, b->type);
    wr32(out + 0x08, b->bind_point);
    wr32(out + 0x0C, b->bind_count);
    wr32(out + 0x10, b->flags);
    wr32(out + 0x14, b->return_type);
    wr32(out + 0x18, b->dimension);
    wr32(out + 0x1C, b->num_samples);
}
static void rf_GetBindDesc(void) {
    ReflObj *r = (ReflObj *)tm_com_host(ARG(0));
    uint32_t idx = ARG(1), out = ARG(2);
    if (!r || !out || idx >= r->bind_count) { RET(E_INVALIDARG, 3); }
    write_bind(out, &r->binds[idx]);
    RET(S_OK, 3);
}
static void rf_GetBindDescByName(void) {
    ReflObj *r = (ReflObj *)tm_com_host(ARG(0));
    const char *nm = ARGS(1);
    uint32_t out = ARG(2);
    if (r && nm && out) {
        for (uint32_t i = 0; i < r->bind_count; i++) {
            const char *bn = r->binds[i].name_va ? (const char *)G2H(r->binds[i].name_va) : "";
            if (strcmp(bn, nm) == 0) { write_bind(out, &r->binds[i]); RET(S_OK, 3); }
        }
    }
    RET(E_INVALIDARG, 3);
}
static void write_sig(uint32_t out, const ReflSigParam *p) {
    memset(G2H(out), 0, 28);
    wr32(out + 0x00, p->sem_name_va);
    wr32(out + 0x04, p->sem_index);
    wr32(out + 0x08, p->reg);
    wr32(out + 0x0C, p->sys_val);
    wr32(out + 0x10, p->comp_type);
    wr8 (out + 0x14, p->mask);
    wr8 (out + 0x15, p->rw_mask);
    wr32(out + 0x18, p->stream);
}
static void rf_GetInParam(void) {
    ReflObj *r = (ReflObj *)tm_com_host(ARG(0));
    uint32_t idx = ARG(1), out = ARG(2);
    if (!r || !out || idx >= r->in_count) { RET(E_INVALIDARG, 3); }
    write_sig(out, &r->in_params[idx]);
    RET(S_OK, 3);
}
static void rf_GetOutParam(void) {
    ReflObj *r = (ReflObj *)tm_com_host(ARG(0));
    uint32_t idx = ARG(1), out = ARG(2);
    if (!r || !out || idx >= r->out_count) { RET(E_INVALIDARG, 3); }
    write_sig(out, &r->out_params[idx]);
    RET(S_OK, 3);
}
static void rf_GetPatchParam(void) {
    ReflObj *r = (ReflObj *)tm_com_host(ARG(0));
    uint32_t idx = ARG(1), out = ARG(2);
    if (!r || !out || idx >= r->patch_count) { RET(E_INVALIDARG, 3); }
    write_sig(out, &r->patch_params[idx]);
    RET(S_OK, 3);
}
static void rf_GetVarByName(void) {
    ReflObj *r = (ReflObj *)tm_com_host(ARG(0));
    const char *nm = ARGS(1);
    if (r && nm) {
        for (uint32_t i = 0; i < r->cb_count; i++) {
            for (uint32_t j = 0; j < r->cbs[i].var_count; j++) {
                const char *vn = r->cbs[i].vars[j].name_va ? (const char *)G2H(r->cbs[i].vars[j].name_va) : "";
                if (strcmp(vn, nm) == 0) { RET(r->cbs[i].vars[j].g_var_obj, 2); }
            }
        }
    }
    RET(r ? r->g_invalid_var : 0, 2);
}
static void rf_ret0_1(void) { RET(0, 1); }
static void rf_GetMinFeatureLevel(void) { if (ARG(1)) wr32(ARG(1), 0xB000u); RET(S_OK, 2); }
static void rf_GetThreadGroupSize(void) {
    if (ARG(1)) wr32(ARG(1), 1);
    if (ARG(2)) wr32(ARG(2), 1);
    if (ARG(3)) wr32(ARG(3), 1);
    RET(1, 4);
}
static void rf_GetRequiresFlags(void) { g_eax = 0; g_edx = 0; g_esp += 8u; }

static void init_classes(void) {
    if (g_refl_init) return;
    g_refl_init = 1;
    static tm_shim_fn m_type[11] = {
        rt_GetDesc, rt_null_2, rt_null_2, rt_null_2, rt_fail_2,
        rt_null_1, rt_null_1, rt_null_1, rt_null_2, rt_null_2, rt_fail_2
    };
    static tm_shim_fn m_var[4] = { rv_GetDesc, rv_GetType, rv_GetBuffer, rv_GetInterfaceSlot };
    static tm_shim_fn m_cb[3]  = { rcb_GetDesc, rcb_GetVariableByIndex, rcb_GetVariableByName };
    static tm_shim_fn m_rf[22] = {
        rf_QI, rf_AddRef, rf_Release,
        rf_GetDesc, rf_GetCBByIndex, rf_GetCBByName, rf_GetBindDesc,
        rf_GetInParam, rf_GetOutParam, rf_GetPatchParam, rf_GetVarByName, rf_GetBindDescByName,
        rf_ret0_1, rf_ret0_1, rf_ret0_1, rf_ret0_1, rf_ret0_1, rf_ret0_1, rf_ret0_1,
        rf_GetMinFeatureLevel, rf_GetThreadGroupSize, rf_GetRequiresFlags
    };
    g_cls_type = (tm_com_class){ "ID3D11ShaderReflectionType", 11, m_type, NULL, 0, 0, 0 };
    g_cls_var  = (tm_com_class){ "ID3D11ShaderReflectionVariable", 4, m_var, NULL, 0, 0, 0 };
    g_cls_cb   = (tm_com_class){ "ID3D11ShaderReflectionConstantBuffer", 3, m_cb, NULL, 0, 0, 0 };
    g_cls_refl = (tm_com_class){ "ID3D11ShaderReflection", 22, m_rf, NULL, 0, 0, 0 };
}

/* Parse ISGN/OSGN/OSG5/ISG1/OSG1/PCSG chunk */
static void parse_sig(const uint8_t *chunk, uint32_t csz, uint32_t chunk_va, int mode,
                      ReflSigParam **out_arr, uint32_t *out_cnt) {
    /* mode: 0 = 24B (ISGN/OSGN/PCSG), 1 = 28B (OSG5), 2 = 32B (ISG1/OSG1) */
    if (csz < 8) return;
    uint32_t cnt = le32(chunk + 0);
    uint32_t stride = (mode == 2) ? 32u : (mode == 1 ? 28u : 24u);
    if (cnt == 0 || 8u + cnt * stride > csz) return;
    ReflSigParam *arr = (ReflSigParam *)calloc(cnt, sizeof(ReflSigParam));
    if (!arr) return;
    for (uint32_t i = 0; i < cnt; i++) {
        const uint8_t *e = chunk + 8u + i * stride;
        uint32_t stream = 0;
        if (mode >= 1) { stream = le32(e); e += 4; }
        uint32_t noff = le32(e + 0);
        arr[i].sem_name_va = (noff < csz) ? (chunk_va + noff) : 0;
        arr[i].sem_index   = le32(e + 4);
        arr[i].sys_val     = le32(e + 8);
        arr[i].comp_type   = le32(e + 12);
        arr[i].reg         = le32(e + 16);
        arr[i].mask        = e[20];
        arr[i].rw_mask     = e[21];
        arr[i].stream      = stream;
    }
    *out_arr = arr;
    *out_cnt = cnt;
}

static void parse_rdef(ReflObj *r, const uint8_t *chunk, uint32_t csz, uint32_t chunk_va) {
    if (csz < 28) return;
    uint32_t cb_cnt   = le32(chunk + 0x00);
    uint32_t cb_off   = le32(chunk + 0x04);
    uint32_t bind_cnt = le32(chunk + 0x08);
    uint32_t bind_off = le32(chunk + 0x0C);
    uint8_t  minor    = chunk[0x10];
    uint8_t  major    = chunk[0x11];
    uint16_t ptype    = le16(chunk + 0x12);
    r->version        = ((uint32_t)ptype << 16) | ((uint32_t)major << 8) | minor;
    r->flags          = le32(chunk + 0x14);
    uint32_t cr_off   = le32(chunk + 0x18);
    r->creator_va     = (cr_off && cr_off < csz) ? (chunk_va + cr_off) : 0;

    int is_rd11 = (csz >= 60 && memcmp(chunk + 0x1C, "RD11", 4) == 0);
    uint32_t cb_stride   = is_rd11 ? le32(chunk + 0x24) : 24u;
    uint32_t bind_stride = is_rd11 ? le32(chunk + 0x28) : 32u;
    uint32_t var_stride  = is_rd11 ? le32(chunk + 0x2C) : 24u;
    if (cb_stride < 24u) cb_stride = 24u;
    if (bind_stride < 32u) bind_stride = 32u;
    if (var_stride < 24u) var_stride = 24u;

    if (bind_cnt > 0 && bind_off + bind_cnt * bind_stride <= csz) {
        r->binds = (ReflBind *)calloc(bind_cnt, sizeof(ReflBind));
        if (r->binds) {
            r->bind_count = bind_cnt;
            for (uint32_t i = 0; i < bind_cnt; i++) {
                const uint8_t *b = chunk + bind_off + i * bind_stride;
                uint32_t noff = le32(b + 0x00);
                r->binds[i].name_va     = (noff < csz) ? (chunk_va + noff) : 0;
                r->binds[i].type        = le32(b + 0x04);
                r->binds[i].return_type = le32(b + 0x08);
                r->binds[i].dimension   = le32(b + 0x0C);
                r->binds[i].num_samples = le32(b + 0x10);
                r->binds[i].bind_point  = le32(b + 0x14);
                r->binds[i].bind_count  = le32(b + 0x18);
                r->binds[i].flags       = le32(b + 0x1C);
            }
        }
    }

    if (cb_cnt > 0 && cb_off + cb_cnt * cb_stride <= csz) {
        r->cbs = (ReflCB *)calloc(cb_cnt, sizeof(ReflCB));
        if (r->cbs) {
            r->cb_count = cb_cnt;
            for (uint32_t i = 0; i < cb_cnt; i++) {
                const uint8_t *c = chunk + cb_off + i * cb_stride;
                ReflCB *cb = &r->cbs[i];
                cb->refl = r;
                uint32_t noff = le32(c + 0x00);
                cb->name_va   = (noff < csz) ? (chunk_va + noff) : 0;
                uint32_t vcnt = le32(c + 0x04);
                uint32_t voff = le32(c + 0x08);
                cb->size      = le32(c + 0x0C);
                cb->flags     = le32(c + 0x10);
                cb->cb_type   = le32(c + 0x14);
                cb->g_cb_obj  = tm_com_new(&g_cls_cb, cb);
                if (vcnt > 0 && voff + vcnt * var_stride <= csz) {
                    cb->vars = (ReflVar *)calloc(vcnt, sizeof(ReflVar));
                    if (cb->vars) {
                        cb->var_count = vcnt;
                        for (uint32_t j = 0; j < vcnt; j++) {
                            const uint8_t *v = chunk + voff + j * var_stride;
                            ReflVar *rv = &cb->vars[j];
                            rv->cb = cb;
                            uint32_t vnoff = le32(v + 0x00);
                            rv->name_va      = (vnoff < csz) ? (chunk_va + vnoff) : 0;
                            rv->start_offset = le32(v + 0x04);
                            rv->size         = le32(v + 0x08);
                            rv->flags        = le32(v + 0x0C);
                            uint32_t toff    = le32(v + 0x10);
                            uint32_t doff    = le32(v + 0x14);
                            rv->default_val_va = (doff && doff < csz) ? (chunk_va + doff) : 0;
                            if (is_rd11) {
                                rv->start_tex = le32(v + 0x18);
                                rv->tex_size  = le32(v + 0x1C);
                                rv->start_smp = le32(v + 0x20);
                                rv->smp_size  = le32(v + 0x24);
                            } else {
                                rv->start_tex = 0xFFFFFFFFu;
                                rv->start_smp = 0xFFFFFFFFu;
                            }
                            if (toff && toff + 16u <= csz) {
                                const uint8_t *t = chunk + toff;
                                rv->var_class = le16(t + 0);
                                rv->var_type  = le16(t + 2);
                                rv->rows      = le16(t + 4);
                                rv->cols      = le16(t + 6);
                                rv->elements  = le16(t + 8);
                                rv->members   = le16(t + 10);
                                if (is_rd11 && toff + 36u <= csz) {
                                    uint32_t tnoff = le32(t + 32);
                                    rv->type_name_va = (tnoff && tnoff < csz) ? (chunk_va + tnoff) : 0;
                                }
                            }
                            rv->g_type_obj = tm_com_new(&g_cls_type, rv);
                            rv->g_var_obj  = tm_com_new(&g_cls_var, rv);
                        }
                    }
                }
            }
        }
    }
}

void shim_D3DReflect(void) {
    /* HRESULT D3DReflect(LPCVOID pSrcData, SIZE_T SrcDataSize, REFIID pInterface, void **ppReflector) */
    uint32_t src_va = ARG(0), src_sz = ARG(1), pp_out = ARG(3);
    if (pp_out) wr32(pp_out, 0);
    if (!src_va || src_sz < 32 || !pp_out) { RET(E_INVALIDARG, 4); }

    const uint8_t *src = (const uint8_t *)G2H(src_va);
    if (memcmp(src, "DXBC", 4) != 0) {
        TM_WARN("D3DReflect: non-DXBC blob (size=%u)", src_sz);
        RET(E_FAIL, 4);
    }

    init_classes();

    ReflObj *r = (ReflObj *)calloc(1, sizeof(ReflObj));
    if (!r) { RET(E_FAIL, 4); }

    /* Copy DXBC into guest heap so all string pointers live safely for the reflector's lifetime */
    r->g_dxbc = tm_heap_alloc(tm_heap_process(), 0, src_sz);
    r->dxbc_size = src_sz;
    if (!r->g_dxbc) { free(r); RET(E_FAIL, 4); }
    uint8_t *buf = (uint8_t *)G2H(r->g_dxbc);
    memcpy(buf, src, src_sz);

    r->g_invalid_type = tm_com_new(&g_cls_type, NULL);
    r->g_invalid_var  = tm_com_new(&g_cls_var, NULL);
    r->g_invalid_cb   = tm_com_new(&g_cls_cb, NULL);

    uint32_t nchunks = le32(buf + 0x1C);
    if (0x20u + nchunks * 4u <= src_sz) {
        for (uint32_t i = 0; i < nchunks; i++) {
            uint32_t coff = le32(buf + 0x20u + i * 4u);
            if (coff + 8u > src_sz) continue;
            const uint8_t *hdr = buf + coff;
            uint32_t csz = le32(hdr + 4);
            if (coff + 8u + csz > src_sz) continue;
            const uint8_t *cdata = hdr + 8;
            uint32_t cva = r->g_dxbc + coff + 8u;
            if (memcmp(hdr, "RDEF", 4) == 0) {
                parse_rdef(r, cdata, csz, cva);
            } else if (memcmp(hdr, "ISGN", 4) == 0) {
                parse_sig(cdata, csz, cva, 0, &r->in_params, &r->in_count);
            } else if (memcmp(hdr, "ISG1", 4) == 0) {
                parse_sig(cdata, csz, cva, 2, &r->in_params, &r->in_count);
            } else if (memcmp(hdr, "OSGN", 4) == 0) {
                parse_sig(cdata, csz, cva, 0, &r->out_params, &r->out_count);
            } else if (memcmp(hdr, "OSG5", 4) == 0) {
                parse_sig(cdata, csz, cva, 1, &r->out_params, &r->out_count);
            } else if (memcmp(hdr, "OSG1", 4) == 0) {
                parse_sig(cdata, csz, cva, 2, &r->out_params, &r->out_count);
            } else if (memcmp(hdr, "PCSG", 4) == 0) {
                parse_sig(cdata, csz, cva, 0, &r->patch_params, &r->patch_count);
            }
        }
    }

    uint32_t obj = tm_com_new(&g_cls_refl, r);
    wr32(pp_out, obj);
    static int s_logged = 0;
    if (s_logged < 8) {
        s_logged++;
        TM_INFO("D3DReflect(sz=%u) -> %08X (ver=%08X cbs=%u binds=%u in=%u out=%u)",
                src_sz, obj, r->version, r->cb_count, r->bind_count, r->in_count, r->out_count);
    }
    RET(S_OK, 4);
}
