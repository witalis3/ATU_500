/*
 * atu_tune.cpp
 *
 *  Implementacja algorytmu strojenia ATU wg K6JCA z rozszerzeniem:
 *    - Faza 1 (ory):    szybki skan linii L, potem square + rect
 *    - Faza 2 (ory):    j.w. dla drugiej konfiguracji (CpLs)
 *    - Faza 3 (2D):     fallback — pełny skan siatki w obu konfiguracjach
 *
 *  Decyzja o fallbacku 2D oparta na progu ATU_RL_SKIP_2D, sprawdzanym
 *  PO pełnym pipeline (coarse + square + rect) dla danej konfiguracji.
 *
 *  Plik nie zależy od Arduino.h — komunikacja ze sprzętem przez atu_hw_t.
 */

#include "atu_tune.h"
#include <string.h>

/* ---------------------- Stałe wewnętrzne ------------------------------- */

#define ATU_SETTLE_MS     22    /* przekaźniki + Vrl                      */
#define ATU_START_MULT    8     /* krok startowy = 8 × min_step           */

/* Próg "wystarczająco dobry": jeśli po pełnym pipeline danej konfiguracji
 * rl >= ATU_RL_SKIP_2D, uznajemy wynik za satysfakcjonujący i NIE
 * uruchamiamy fallbacku 2D.
 * 1000 odpowiada RL ~20 dB (SWR ~1,22 w dobrze skalibrowanej skali). */
#define ATU_RL_SKIP_2D    650

/* Próg "świetny" — używany wyłącznie do logu / statusu (na przyszłość). */
#define ATU_RL_GOOD       1300
/* Drugi konfiguracji ory (CpLs) NIE pomijamy, chyba że pierwsza dała
 * naprawdę świetny wynik. 2500 odpowiada SWR ~1.10. */
#define ATU_RL_SKIP_SECOND   1050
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
    /* aktualizacja istniejącego wpisu */
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            atu_cell_t *cc = &c->cache.cell[i][j];
            if (cc->valid && cc->ls == ls && cc->cp == cp && cc->cfg == cfg) {
                cc->rl = rl;
                return;
            }
        }
    /* wstawienie w wolny slot */
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            atu_cell_t *cc = &c->cache.cell[i][j];
            if (!cc->valid) {
                cc->ls = ls; cc->cp = cp; cc->cfg = cfg;
                cc->rl = rl; cc->valid = true;
                return;
            }
        }
    /* cache pełen — zignoruj */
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

    /* power_ok() może blokować (czekanie na właściwą moc) i próbkować
     * w pętli. Zwraca false tylko gdy operator nacisnął TUNE. */
    if (!c->hw->power_ok())               return ATU_M_ABORT;

    /* Odśwież fwd/rev — power_ok() mógł próbkować wielokrotnie. */
    c->hw->sample_fwd_ref(&fwd, &rev);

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

/* =========================================================================
 *  Faza zgrubna — dwa warianty
 * ========================================================================= */

/* Wariant 1: ory K6JCA — pierwszy lokalny pik w wierszu Cp.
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

            /* wykrycie piku: rl_prev2 < rl_prev > rl */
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

/* Wariant 2: pełny skan 2D siatki (Cp, Ls) — znajduje globalne maksimum.
 * Wolniej, ale odporne na fałszywe szczyty. Używane jako fallback. */
static int atu_coarse_scan_2d(atu_ctx_t *c, uint8_t cfg, atu_point_t *out)
{
	/* Gęstszy krok 2D powoduje lawinowy wzrost liczby pomiarów
	 * (na 80 m: 16×16=256). Z krokiem 16× min_step mamy 8×8=64 —
	 * square+rect i tak zagęszczą wokół znalezionego maksimum. */
	const uint8_t step = c->p->min_step * 16;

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

/* =========================================================================
 *  Główna procedura — hybryda ory + 2D fallback
 * ========================================================================= */

/* Pomocnicza: pełny pipeline (coarse ory + square + rect) dla konfiguracji.
 * Zwraca kod wewnętrzny. Wynik w *out. */
static int atu_full_pipe_ory(atu_ctx_t *c, uint8_t cfg, atu_point_t *out)
{
    int rc = atu_coarse_scan(c, cfg, out);
    if (rc != ATU_M_OK) return rc;
    rc = atu_square_search(c, out);
    if (rc != ATU_M_OK) return rc;
    rc = atu_rect_search(c, out);
    return rc;
}

/* Pomocnicza: pełny pipeline (coarse 2D + square + rect) dla konfiguracji. */
static int atu_full_pipe_2d(atu_ctx_t *c, uint8_t cfg, atu_point_t *out)
{
    int rc = atu_coarse_scan_2d(c, cfg, out);
    if (rc != ATU_M_OK) return rc;
    rc = atu_square_search(c, out);
    if (rc != ATU_M_OK) return rc;
    rc = atu_rect_search(c, out);
    return rc;
}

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
    bool done = false;

    /* ---------- Etap 1: pełny pipeline ory w LsCp ---------- */
    {
    	atu_point_t cand = { 0, 0, CONFIG_LSCP, 0 };
    	rc = atu_full_pipe_ory(&ctx, CONFIG_LSCP, &cand);

        if (rc == ATU_M_POWER) { result.status = ATU_POWER_TOO_HIGH; return result; }
        if (rc == ATU_M_ABORT) { result.status = ATU_ABORTED;        return result; }
        best = cand;
    }

    /* ---------- Etap 2: pełny pipeline ory w CpLs (chyba że etap 1 świetny) ---------- */
    if (best.rl < ATU_RL_SKIP_SECOND) {
    	atu_point_t cand = { 0, 0, CONFIG_CPLS, 0 };
    	        rc = atu_full_pipe_ory(&ctx, CONFIG_CPLS, &cand);

        if (rc == ATU_M_POWER) { result.status = ATU_POWER_TOO_HIGH; return result; }
        if (rc == ATU_M_ABORT) { result.status = ATU_ABORTED;        return result; }
        if (cand.rl > best.rl) best = cand;
    }


    /* ---------- Etap 3: fallback — pełny pipeline 2D w obu konfiguracjach ---------- */
    if (!done) {
        /* 2D LsCp */
    	atu_point_t cand = { 0, 0, CONFIG_LSCP, 0 };
    	        rc = atu_full_pipe_2d(&ctx, CONFIG_LSCP, &cand);

        if (rc == ATU_M_POWER) { result.status = ATU_POWER_TOO_HIGH; return result; }
        if (rc == ATU_M_ABORT) { result.status = ATU_ABORTED;        return result; }
        if (cand.rl > best.rl) best = cand;

        /* 2D CpLs */
        cand.ls = 0; cand.cp = 0; cand.config = CONFIG_CPLS; cand.rl = 0;
                rc = atu_full_pipe_2d(&ctx, CONFIG_CPLS, &cand);

        if (rc == ATU_M_POWER) { result.status = ATU_POWER_TOO_HIGH; return result; }
        if (rc == ATU_M_ABORT) { result.status = ATU_ABORTED;        return result; }
        if (cand.rl > best.rl) best = cand;
    }

    /* ---------- Zastosuj wynik ---------- */
    hw_in->set_relays(best.ls, best.cp, best.config);

    result.best   = best;
    result.status = ATU_OK;
    return result;
}
