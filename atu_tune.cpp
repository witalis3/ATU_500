/*
 * atu_tune.cpp
 *
 *  Implementacja algorytmu strojenia ATU wg K6JCA z rozszerzeniem:
 *    - Faza 1 (ory):    szybki skan linii L, potem square + rect
 *    - Faza 2 (ory):    j.w. dla drugiej konfiguracji (CpLs)
 *    - Faza 3 (2D):     fallback — pełny skan siatki w obu konfiguracjach
 *
 *  Faza 2 i 3 uruchamiane są tylko wtedy, gdy wynik poprzedzającego etapu
 *  jest słabszy niż ATU_RL_DONE (SWR ≈ 1,5). Dodatkowo faza 2 jest pomijana,
 *  gdy faza 1 wylądowała w głębokim dołku (< ATU_RL_WARM_MIN), a faza 2D
 *  w drugiej konfiguracji — gdy 2D w pierwszej osiągnęło próg. Fallback 2D
 *  to "bezpiecznik" na przypadki, w których skan ory trafi w fałszywy szczyt
 *  — nie może chodzić bezwarunkowo, bo dwukrotnie wydłuża pełne strojenie.
 *
 *  Strojenie wymuszone (force = true, długie TUNE) idzie inną drogą:
 *  oba configi przechodzą etap ory ZAWSZE (żadnej bramki WARM_MIN/DONE),
 *  a fallback 2D jest bramkowany ostrzejszym progiem ATU_RL_BEST
 *  (SWR ≈ 1,1) zamiast ATU_RL_DONE. Powód (2026-11-18, 3566 kHz):
 *  przy krótkim TUNE etap LsCp osiągał SWR 1,5 i CpLs nie był w ogóle
 *  próbowany, choć w drugiej topologii da się zejść poniżej 1,1.
 *
 *  Start "na ciepło" (P3a): gdy wywołujący poda zapisaną konfigurację,
 *  etap o zgodnym configu zaczyna od niej zamiast od 0,0 — jeden pomiar
 *  zamiast skanu zgrubnego (K6JCA sam pisze, że to szybsze).
 *
 *  Plik nie zależy od Arduino.h — komunikacja ze sprzętem przez atu_hw_t.
 */

#include "atu_tune.h"
#include <string.h>

/* ---------------------- Stałe wewnętrzne ------------------------------- */

/* ATU_SETTLE_MS (czas ustalenia przekaźników) jest w atu_tune.h —
 * wspólny dla algorytmu i ścieżek w ATU_500.ino. */

#define ATU_START_MULT    8     /* krok startowy = 8 × min_step           */

/* Próg "gotowe": metryka to rl_db * 100, więc 1400 = 14 dB = SWR 1,5.
 * Gdy wynik jest nie gorszy, nie ma sensu próbować drugiej konfiguracji
 * ani fallbacku 2D — to one odpowiadają za większość czasu pełnego
 * strojenia. Poniżej progu: najpierw tania ścieżka ory w CpLs, a skan
 * 2D dopiero wtedy, gdy i ona nie osiągnie progu. */
#define ATU_RL_DONE   1400

/* Próg dla startu "na ciepło" (P3a). Zapisana konfiguracja daje zwykle SWR
 * tuż powyżej 1,5 (inaczej nie byłoby pełnego strojenia) — jeśli jednak
 * jest lepsza niż ~SWR 3 (600 = 6 dB), optimum jest blisko i square+rect
 * dociągną wynik bez 256-punktowego skanu zgrubnego. Gorszy punkt znaczy,
 * że antena się zmieniła — wtedy pełny skan zgrubny jak w oryginale. */
#define ATU_RL_WARM_MIN  600

/* Próg jakości strojenia WYMUSZONEGO (długie TUNE): 2500 = 25 dB ≈ SWR 1,12.
 * W tym trybie fallback 2D chodzi dopóki najlepszy wynik jest poniżej tego
 * progu — sam ATU_RL_DONE (SWR 1,5) jest dla operatora za słaby, gdy
 * świadomie zażądał pełnego przeszukania obu topologii. */
#define ATU_RL_BEST   2500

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

    /* Próbkę trzeba odświeżyć tylko wtedy, gdy power_ok() faktycznie czekał
     * na moc — wtedy pomiar z narastania nośnej ma fwd < 50 i read_rl()
     * zwróciłoby błąd. Gdy moc była w zakresie od razu, druga porcja
     * 32 analogRead na punkt była zbędna (pomiar jest świeży). */
    if (fwd < 50)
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
 * *start (może NULL) to zapisana konfiguracja z EEPROM — brana pod uwagę
 * tylko wtedy, gdy dotyczy tego samego configu. Tryb wykonania (ory / warm /
 * hit) idzie do *mode i służy wyłącznie do logu. */
static int atu_full_pipe_ory(atu_ctx_t *c, uint8_t cfg, const atu_point_t *start,
                             atu_point_t *out, uint8_t *mode)
{
    *mode = ATU_STAGE_ORY;
    bool warm = false;

    if (start && start->config == cfg
            && start->ls <= c->p->max_ls && start->cp <= c->p->max_cp) {
        uint16_t rl;
        int rc = atu_measure(c, cfg, start->ls, start->cp, &rl);
        if (rc != ATU_M_OK) return rc;

        out->ls     = start->ls;
        out->cp     = start->cp;
        out->config = cfg;
        out->rl     = rl;

        /* Zapisana konfiguracja wciąż wystarcza — koniec strojenia po
         * jednym pomiarze. */
        if (rl >= ATU_RL_DONE) {
            *mode = ATU_STAGE_HIT;
            return ATU_M_OK;
        }
        /* Blisko optimum — dogranie square+rect bez skanu zgrubnego. */
        if (rl >= ATU_RL_WARM_MIN) {
            *mode = ATU_STAGE_WARM;
            warm  = true;
        }
        /* Punkt bardzo zły (zmieniona antena) — pełny skan zgrubny. */
    }

    if (!warm) {
        int rc = atu_coarse_scan(c, cfg, out);
        if (rc != ATU_M_OK) return rc;
    }

    int rc = atu_square_search(c, out);
    if (rc != ATU_M_OK) return rc;
    return atu_rect_search(c, out);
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

/* ---------------------- Log etapów -------------------------------------- */

/* Statyczna tablica przebiegu strojenia (patrz atu_stage_get() w .h).
 * Trzymana tutaj, a nie w atu_result_t: powiększanie struktury zwracanej
 * przez wartość kosztowało flash na kopie przy każdym return, a te dane
 * są potrzebne tylko do logu. */
static atu_stage_t g_stage[ATU_STAGE_MAX];
static uint8_t     g_stages = 0;

uint8_t atu_stage_count(void)
{
    return g_stages;
}

const atu_stage_t *atu_stage_get(uint8_t i)
{
    if (i >= g_stages) return NULL;
    return &g_stage[i];
}

/* Dopisz etap (cfg/mode + rl i liczba pomiarów od n0 do total). */
static void atu_stage_save(uint8_t cfg, uint8_t mode, const atu_point_t *pt,
                           uint32_t n0, uint32_t total)
{
    if (g_stages >= ATU_STAGE_MAX) return;
    atu_stage_t *s = &g_stage[g_stages++];
    s->rl      = pt->rl;
    s->pomiary = total - n0;
    s->cfg     = cfg;
    s->mode    = mode;
}

atu_result_t atu_tune(const atu_band_params_t *p, const atu_point_t *start,
                      bool force, const atu_hw_t *hw_in)
{
    atu_result_t result;
    memset(&result, 0, sizeof(result));
    result.status = ATU_NO_MATCH;
    g_stages = 0;

    atu_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.p   = p;
    ctx.hw  = hw_in;
    ctx.res = &result;

    int rc;
    uint8_t mode = ATU_STAGE_ORY;
    atu_point_t best = { 0, 0, 0, 0 };

    /* Strojenie wymuszone = pełne przeszukanie od zera: start "na ciepło"
     * nie obowiązuje (jego rolę przejmuje pełny skan obu topologii). */
    const atu_point_t *start_eff = force ? NULL : start;

    /* Próg, poniżej którego uruchamiany jest fallback 2D. Wymuszone
     * strojenie ma ostrzejszy cel (SWR ~1,1), zwykłe kończy na SWR 1,5. */
    const uint16_t target = force ? ATU_RL_BEST : ATU_RL_DONE;

    /* ---------- Etap 1: pipeline ory w LsCp ---------- */
    {
        atu_point_t cand = { 0, 0, CONFIG_LSCP, 0 };
        uint32_t n0 = result.measurements;
        rc = atu_full_pipe_ory(&ctx, CONFIG_LSCP, start_eff, &cand, &mode);

        if (rc == ATU_M_POWER) { result.status = ATU_POWER_TOO_HIGH; return result; }
        if (rc == ATU_M_ABORT) { result.status = ATU_ABORTED;        return result; }
        atu_stage_save(CONFIG_LSCP, mode, &cand, n0, result.measurements);
        best = cand;
    }

    /* ---------- Etap 2: pipeline ory w CpLs ----------
     * Wymuszone strojenie: ZAWSZE — operator chce porównać obie topologie,
     * nawet gdy LsCp dał już SWR <= 1,5 (2026-11-18: 3566 kHz dawał się
     * zestroić dopiero w CpLs, a krótkie TUNE kończyło na LsCp).
     * Zwykłe strojenie: tylko gdy etap 1 jest blisko optimum
     * (>= ATU_RL_WARM_MIN), a jeszcze nie osiągnął ATU_RL_DONE. Gdy etap 1
     * wylądował w głębokim dołku (< 600 = SWR 3), druga topologia w tym
     * samym dołku prawie nigdy nie wygrywa — taniej przejść od razu do
     * skanu 2D (pomiar 2026-11-16: etap 2 kosztował 57 pomiarów i dał 424
     * przy 367 z etapu 1). */
    if (force || (best.rl < ATU_RL_DONE && best.rl >= ATU_RL_WARM_MIN)) {
        atu_point_t cand = { 0, 0, CONFIG_CPLS, 0 };
        uint32_t n0 = result.measurements;
        rc = atu_full_pipe_ory(&ctx, CONFIG_CPLS, start_eff, &cand, &mode);

        if (rc == ATU_M_POWER) { result.status = ATU_POWER_TOO_HIGH; return result; }
        if (rc == ATU_M_ABORT) { result.status = ATU_ABORTED;        return result; }
        atu_stage_save(CONFIG_CPLS, mode, &cand, n0, result.measurements);
        if (cand.rl > best.rl) best = cand;
    }

    /* ---------- Etap 3: fallback 2D w obu konfiguracjach (gdy wciąż < target) ----------
     * Bezpiecznik na "false peak" skanu ory. Wcześniej chodził bezwarunkowo
     * (flaga `done` nigdy nie była ustawiana) i podwajał czas strojenia.
     * target = ATU_RL_DONE (SWR 1,5), a przy wymuszonym ATU_RL_BEST. */
    if (best.rl < target) {
        /* 2D LsCp */
        atu_point_t cand = { 0, 0, CONFIG_LSCP, 0 };
        uint32_t n0 = result.measurements;
        rc = atu_full_pipe_2d(&ctx, CONFIG_LSCP, &cand);

        if (rc == ATU_M_POWER) { result.status = ATU_POWER_TOO_HIGH; return result; }
        if (rc == ATU_M_ABORT) { result.status = ATU_ABORTED;        return result; }
        atu_stage_save(CONFIG_LSCP, ATU_STAGE_2D, &cand, n0, result.measurements);
        if (cand.rl > best.rl) best = cand;

        /* 2D CpLs — gdy najlepszy wynik nadal poniżej target. Ta sama zasada
         * co dla etapu 2: druga topologia nie ma sensu, gdy pierwsza dała
         * już wystarczająco dobry wynik. W pomiarze 2026-11-16 etap ten
         * kosztował 102 pomiary (~2,7 s) i dał 441 przy 2033 z 2D LsCp. */
        if (best.rl < target) {
            cand.ls = 0; cand.cp = 0; cand.config = CONFIG_CPLS; cand.rl = 0;
            n0 = result.measurements;
            rc = atu_full_pipe_2d(&ctx, CONFIG_CPLS, &cand);

            if (rc == ATU_M_POWER) { result.status = ATU_POWER_TOO_HIGH; return result; }
            if (rc == ATU_M_ABORT) { result.status = ATU_ABORTED;        return result; }
            atu_stage_save(CONFIG_CPLS, ATU_STAGE_2D, &cand, n0, result.measurements);
            if (cand.rl > best.rl) best = cand;
        }
    }

    /* ---------- Zastosuj wynik ---------- */
    hw_in->set_relays(best.ls, best.cp, best.config);

    result.best   = best;
    result.status = ATU_OK;
    return result;
}
