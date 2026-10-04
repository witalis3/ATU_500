/*
 * atu_tune.cpp
 *
 *  Implementacja algorytmu strojenia ATU wg K6JCA:
 *    - faza 1: skan zgrubny linii L
 *    - faza 2: square search z malejącym krokiem
 *    - faza 3: 4 przeszukiwania prostokątne (naprawa "false peak")
 *    - cache 3x3 dla pominięcia powtórnych pomiarów
 *
 *  Plik nie zależy od Arduino.h — komunikacja ze sprzętem przez atu_hw_t.
 */

#include "atu_tune.h"
#include <string.h>

/* ---------------------- Stałe wewnętrzne ------------------------------- */

#define ATU_SETTLE_MS   22
#define ATU_START_MULT  8    /* krok początkowy = 8 × min_step */

/* ---------------------- Typy wewnętrzne -------------------------------- */

typedef struct {
    uint8_t  ls, cp, cfg;
    uint16_t rl;
    bool     valid;
} atu_cell_t;

typedef struct {
    atu_cell_t cell[3][3];
    uint8_t    center_ls, center_cp;
    uint8_t    step;
    bool       initialized;
} atu_cache_t;

typedef struct {
    const atu_band_params_t *p;
    const atu_hw_t          *hw;
    atu_result_t            *res;
    atu_cache_t              cache;
} atu_ctx_t;

/* Kody wewnętrzne */
enum { ATU_M_OK = 0, ATU_M_ABORT = -1, ATU_M_POWER = -2 };

/* ---------------------- Cache 3×3 -------------------------------------- */

static void atu_cache_clear(atu_ctx_t *c)
{
    memset(&c->cache, 0, sizeof(c->cache));
}

static void atu_cache_put(atu_ctx_t *c, uint8_t cfg,
                          uint8_t ls, uint8_t cp, uint16_t rl)
{
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            atu_cell_t *cc = &c->cache.cell[i][j];
            if (cc->valid && cc->ls == ls && cc->cp == cp && cc->cfg == cfg) {
                cc->rl = rl;
                return;
            }
        }
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            atu_cell_t *cc = &c->cache.cell[i][j];
            if (!cc->valid) {
                cc->ls = ls; cc->cp = cp; cc->cfg = cfg;
                cc->rl = rl; cc->valid = true;
                return;
            }
        }
}

static void atu_cache_shift(atu_ctx_t *c, uint8_t new_ls, uint8_t new_cp, uint8_t step)
{
    if (!c->cache.initialized || c->cache.step != step) {
        atu_cache_clear(c);
        c->cache.step         = step;
        c->cache.center_ls    = new_ls;
        c->cache.center_cp    = new_cp;
        c->cache.initialized  = true;
        return;
    }
    int dL = ((int)new_ls - (int)c->cache.center_ls) / (int)step;
    int dC = ((int)new_cp - (int)c->cache.center_cp) / (int)step;
    if (dL < -1 || dL > 1 || dC < -1 || dC > 1) {
        atu_cache_clear(c);
        c->cache.center_ls = new_ls;
        c->cache.center_cp = new_cp;
        return;
    }
    atu_cell_t nc[3][3];
    memset(nc, 0, sizeof(nc));
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            int si = i + dL, sj = j + dC;
            if (si >= 0 && si < 3 && sj >= 0 && sj < 3)
                nc[i][j] = c->cache.cell[si][sj];
        }
    memcpy(c->cache.cell, nc, sizeof(nc));
    c->cache.center_ls = new_ls;
    c->cache.center_cp = new_cp;
}

/* ---------------------- Pojedynczy pomiar ------------------------------ */

static int atu_measure(atu_ctx_t *c, uint8_t cfg,
                       uint8_t ls, uint8_t cp, uint16_t *rl_out)
{
    /* trafienie w cache? */
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            atu_cell_t *cc = &c->cache.cell[i][j];
            if (cc->valid && cc->ls == ls && cc->cp == cp && cc->cfg == cfg) {
                *rl_out = cc->rl;
                return ATU_M_OK;
            }
        }

    if (c->hw->abort_requested())         return ATU_M_ABORT;
    if (!c->hw->set_relays(ls, cp, cfg))  return ATU_M_ABORT;
    c->hw->delay_ms(ATU_SETTLE_MS);

    uint16_t fwd = 0, rev = 0;
    c->hw->sample_fwd_ref(&fwd, &rev);

    if (!c->hw->power_ok())               return ATU_M_POWER;
    if (c->hw->abort_requested())         return ATU_M_ABORT;

    float rl_db_val = 0.0f;
    float swr_val   = 99.9f;
    int16_t r = c->hw->read_rl(fwd, rev, &rl_db_val, &swr_val);
    if (r < 0) return ATU_M_ABORT;

    /* Metryka: rl_db * 100 (0..4000) — większa = lepsze dopasowanie */
    uint16_t metric = (uint16_t)(rl_db_val * 100.0f);
    *rl_out = metric;
    c->res->measurements++;
    return ATU_M_OK;
}

/* ---------------------- Faza 1: skan zgrubny --------------------------- */

/* Faza 1: skan zgrubny metodą K6JCA — pierwszy lokalny pik w wierszu Cp.
 * Szybko, ale wrażliwe na fałszywe szczyty w Cp=0. */
static int atu_coarse_scan(atu_ctx_t *c, uint8_t cfg, atu_point_t *out)
{
    const uint8_t step = c->p->min_step * ATU_START_MULT;

    atu_point_t global_best = { 0, 0, cfg, 0 };
    bool any = false;

    for (int cv = 0; cv <= (int)c->p->max_cp; cv += step) {
        uint16_t rl_prev = 0, rl_prev2 = 0;
        uint8_t  ls_prev = 0;
        bool     have_prev = false, have_prev2 = false;

        for (int lv = 0; lv <= (int)c->p->max_ls; lv += step) {
            uint16_t rl;
            int r = atu_measure(c, cfg, (uint8_t)lv, (uint8_t)cv, &rl);
            if (r == ATU_M_POWER) return ATU_M_POWER;
            if (r == ATU_M_ABORT) return ATU_M_ABORT;

            if (!any || rl > global_best.rl) {
                global_best.ls = (uint8_t)lv;
                global_best.cp = (uint8_t)cv;
                global_best.rl = rl;
                any = true;
            }

            if (have_prev && have_prev2 &&
                rl_prev2 < rl_prev && rl < rl_prev) {
                out->ls     = ls_prev;
                out->cp     = (uint8_t)cv;
                out->rl     = rl_prev;
                out->config = cfg;
                return ATU_M_OK;
            }

            rl_prev2 = rl_prev;   have_prev2 = have_prev;
            rl_prev  = rl;        have_prev  = true;
            ls_prev  = (uint8_t)lv;
        }
    }

    if (any) { *out = global_best; return ATU_M_OK; }
    return ATU_M_ABORT;
}

/* Faza 1 (wariant dokładny): pełny skan 2D siatki (Cp, Ls).
 * Znajduje globalne maksimum RL w całej przestrzeni dopasowania.
 * Koszt: 8×8 = 64 pomiary (dla 40 m) — ok. 1,5 s dłużej niż ory. */
static int atu_coarse_scan_2d(atu_ctx_t *c, uint8_t cfg, atu_point_t *out)
{
    const uint8_t step = c->p->min_step * ATU_START_MULT;

    atu_point_t global_best = { 0, 0, cfg, 0 };
    bool any = false;

    for (int cv = 0; cv <= (int)c->p->max_cp; cv += step) {
        for (int lv = 0; lv <= (int)c->p->max_ls; lv += step) {
            uint16_t rl;
            int r = atu_measure(c, cfg, (uint8_t)lv, (uint8_t)cv, &rl);
            if (r == ATU_M_POWER) return ATU_M_POWER;
            if (r == ATU_M_ABORT) return ATU_M_ABORT;

            if (!any || rl > global_best.rl) {
                global_best.ls = (uint8_t)lv;
                global_best.cp = (uint8_t)cv;
                global_best.rl = rl;
                any = true;
            }
        }
    }

    if (any) { *out = global_best; return ATU_M_OK; }
    return ATU_M_ABORT;
}

/* ---------------------- Faza 2: square search -------------------------- */

static int atu_square_search(atu_ctx_t *c, atu_point_t *best)
{
    const uint8_t min_step = c->p->min_step;
    uint8_t step = min_step * ATU_START_MULT;

    while (1) {
        atu_cache_clear(c);
        c->cache.step        = step;
        c->cache.initialized = true;
        c->cache.center_ls   = best->ls;
        c->cache.center_cp   = best->cp;

        bool improved = true;
        while (improved) {
            improved = false;
            atu_point_t new_best = *best;

            for (int i = 0; i < 3; i++) {
                for (int j = 0; j < 3; j++) {
                    if (i == 1 && j == 1) continue;
                    int lv = (int)best->ls + (i - 1) * (int)step;
                    int cv = (int)best->cp + (j - 1) * (int)step;
                    if (lv < 0 || lv > c->p->max_ls) continue;
                    if (cv < 0 || cv > c->p->max_cp) continue;

                    uint16_t rl;
                    int r = atu_measure(c, best->config,
                                        (uint8_t)lv, (uint8_t)cv, &rl);
                    if (r == ATU_M_POWER) return ATU_M_POWER;
                    if (r == ATU_M_ABORT) return ATU_M_ABORT;

                    atu_cache_put(c, best->config,
                                  (uint8_t)lv, (uint8_t)cv, rl);

                    if (rl > new_best.rl) {
                        new_best.ls     = (uint8_t)lv;
                        new_best.cp     = (uint8_t)cv;
                        new_best.rl     = rl;
                        new_best.config = best->config;
                        improved = true;
                    }
                }
            }
            if (improved) {
                atu_cache_shift(c, new_best.ls, new_best.cp, step);
                *best = new_best;
            }
        }

        if (step == min_step) break;
        step >>= 1;
        if (step < min_step) step = min_step;
    }
    return ATU_M_OK;
}

/* ---------------------- Faza 3: przeszukiwania prostokątne ------------- */

static int atu_rect_search(atu_ctx_t *c, atu_point_t *best)
{
    static const struct { uint8_t dl, dc; } rects[4] = {
        { 4, 1 }, { 2, 1 }, { 1, 4 }, { 1, 2 }
    };
    const uint8_t min_s = c->p->min_step;

    for (int s = 0; s < 4; s++) {
        uint8_t step_l = min_s * rects[s].dl;
        uint8_t step_c = min_s * rects[s].dc;

        bool improved = true;
        while (improved) {
            improved = false;
            atu_point_t new_best = *best;

            for (int i = -1; i <= 1; i++) {
                for (int j = -1; j <= 1; j++) {
                    if (i == 0 && j == 0) continue;
                    int lv = (int)best->ls + i * step_l;
                    int cv = (int)best->cp + j * step_c;
                    if (lv < 0 || lv > c->p->max_ls) continue;
                    if (cv < 0 || cv > c->p->max_cp) continue;

                    uint16_t rl;
                    int r = atu_measure(c, best->config,
                                        (uint8_t)lv, (uint8_t)cv, &rl);
                    if (r == ATU_M_POWER) return ATU_M_POWER;
                    if (r == ATU_M_ABORT) return ATU_M_ABORT;

                    if (rl > new_best.rl) {
                        new_best.ls = (uint8_t)lv;
                        new_best.cp = (uint8_t)cv;
                        new_best.rl = rl;
                        improved = true;
                    }
                }
            }
            if (improved) *best = new_best;
        }
    }
    return ATU_M_OK;
}

/* ---------------------- Główna procedura ------------------------------- */

/* Próg „dobrego" dopasowania: rl_db = 20 dB ≈ SWR 1.22 w dobrze
 * skalibrowanej skali. Poniżej tego progu uruchamiamy fallback 2D. */
#define ATU_RL_HIGH  2000

atu_result_t atu_tune(const atu_band_params_t *p, const atu_hw_t *hw_in)
{
    atu_result_t result;
    memset(&result, 0, sizeof(result));
    result.status = ATU_NO_MATCH;

    atu_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.p   = p;
    ctx.hw  = hw_in;
    ctx.res = &result;

    int rc;
    atu_point_t best = { 0, 0, 0, 0 };

    /* ---------- Etap 1: ory LsCp ---------- */
    {
        atu_point_t c = { 0, 0, 0, 0 };
        rc = atu_coarse_scan(&ctx, 0, &c);
        if (rc == ATU_M_POWER) { result.status = ATU_POWER_TOO_HIGH; return result; }
        if (rc == ATU_M_ABORT) { result.status = ATU_ABORTED;        return result; }
        best = c;
    }

    /* ---------- Etap 2: ory CpLs (tylko jeśli LsCp słabe) ---------- */
    if (best.rl < ATU_RL_HIGH) {
        atu_point_t c = { 0, 0, 1, 0 };
        rc = atu_coarse_scan(&ctx, 1, &c);
        if (rc == ATU_M_POWER) { result.status = ATU_POWER_TOO_HIGH; return result; }
        if (rc == ATU_M_ABORT) { result.status = ATU_ABORTED;        return result; }
        if (c.rl > best.rl) best = c;
    }

    /* ---------- Etap 3: fallback 2D w obu konfiguracjach ---------- */
    if (best.rl < ATU_RL_HIGH) {
        /* 2D LsCp */
        {
            atu_point_t c = { 0, 0, 0, 0 };
            rc = atu_coarse_scan_2d(&ctx, 0, &c);
            if (rc == ATU_M_POWER) { result.status = ATU_POWER_TOO_HIGH; return result; }
            if (rc == ATU_M_ABORT) { result.status = ATU_ABORTED;        return result; }
            if (c.rl > best.rl) best = c;
        }
        /* 2D CpLs */
        {
            atu_point_t c = { 0, 0, 1, 0 };
            rc = atu_coarse_scan_2d(&ctx, 1, &c);
            if (rc == ATU_M_POWER) { result.status = ATU_POWER_TOO_HIGH; return result; }
            if (rc == ATU_M_ABORT) { result.status = ATU_ABORTED;        return result; }
            if (c.rl > best.rl) best = c;
        }
    }

    /* ---------- Faza 2: square search ---------- */
    rc = atu_square_search(&ctx, &best);
    if (rc == ATU_M_POWER) { result.status = ATU_POWER_TOO_HIGH; return result; }
    if (rc == ATU_M_ABORT) { result.status = ATU_ABORTED;        return result; }

    /* ---------- Faza 3: przeszukiwania prostokątne ---------- */
    rc = atu_rect_search(&ctx, &best);
    if (rc == ATU_M_POWER) { result.status = ATU_POWER_TOO_HIGH; return result; }
    if (rc == ATU_M_ABORT) { result.status = ATU_ABORTED;        return result; }

    /* ---------- Zastosuj wynik ---------- */
    hw_in->set_relays(best.ls, best.cp, best.config);

    result.best   = best;
    result.status = ATU_OK;
    return result;
}
