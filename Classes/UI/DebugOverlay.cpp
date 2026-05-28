#include "DebugOverlay.h"

#ifdef REACTOR_DEBUG

#include "VirtualScreen.h"
#include "Theme.h"
#include "../Reactor/IReactor.h"
#include "../Reactor/SimTunables.h"
#include <cstdio>

namespace {
    bool enabled_ = false;
    constexpr Color kHitboxColor{255, 0, 0, 255};
    constexpr Color kCrosshairColor{0, 220, 220, 255};

    // Ring buffer for the kinetics time-series graph. Each enabled-frame pushes
    // one sample; ~10s window at 60fps. History only accumulates while the
    // overlay is on, which is fine — when you toggle F3 it starts a fresh trace.
    constexpr int kHistoryCap = 600;
    struct KineticsSample {
        float n;
        float precursors[6];
        float rod;
    };
    KineticsSample history_[kHistoryCap]{};
    int historyHead_ = 0;   // next write slot
    int historyCount_ = 0;  // valid samples (<= kHistoryCap)

    constexpr Color kNeutronColor{255, 255, 255, 255};
    constexpr Color kRodColor{160, 160, 160, 220};
    constexpr Color kGroupColors[6] = {
        {255,  80,  80, 255}, // G0 red    (slowest, ~56s)
        {255, 165,   0, 255}, // G1 orange (~23s)
        {255, 235,  60, 255}, // G2 yellow (~6.2s)
        { 80, 230,  80, 255}, // G3 green  (~2.3s)
        { 80, 180, 255, 255}, // G4 blue   (~0.6s)
        {200, 120, 255, 255}, // G5 purple (~0.23s, fastest)
    };
}

void DebugOverlay::Update() {
    if (IsKeyPressed(KEY_F3)) enabled_ = !enabled_;
}

bool DebugOverlay::IsEnabled() { return enabled_; }

void DebugOverlay::DrawHitbox(Rectangle r) {
    if (!enabled_) return;
    DrawRectangleLinesEx(r, 1.5f, kHitboxColor);
}

void DebugOverlay::DrawHitboxRing(Vector2 center, float rInner, float rOuter) {
    if (!enabled_) return;
    DrawCircleLinesV(center, rInner, kHitboxColor);
    DrawCircleLinesV(center, rOuter, kHitboxColor);
}

void DebugOverlay::DrawHUD() {
    if (!enabled_) return;

    const Vector2 vm     = VirtualScreen::GetMouse();
    const Vector2 raw    = GetMousePosition();
    const Vector2 dpi    = GetWindowScaleDPI();
    const float   sw     = static_cast<float>(GetScreenWidth());
    const float   sh     = static_cast<float>(GetScreenHeight());
    const auto    layout = VirtualScreen::GetLayout();
    const float   scale  = layout.scale;
    const float   offX   = layout.offsetX;
    const float   offY   = layout.offsetY;

    DrawLineEx({vm.x - 10.0f, vm.y}, {vm.x + 10.0f, vm.y}, 1.5f, kCrosshairColor);
    DrawLineEx({vm.x, vm.y - 10.0f}, {vm.x, vm.y + 10.0f}, 1.5f, kCrosshairColor);
    DrawCircleV(vm, 2.0f, kCrosshairColor);

    char buf[512];
    snprintf(buf, sizeof(buf),
             "raw    %.1f, %.1f\n"
             "dpi    %.3f, %.3f\n"
             "screen %.0f x %.0f\n"
             "scale  %.4f\n"
             "offset %.1f, %.1f\n"
             "vmouse %.1f, %.1f",
             raw.x, raw.y, dpi.x, dpi.y, sw, sh, scale, offX, offY, vm.x, vm.y);

    const Font& f = Theme::OcrFont();
    constexpr float fs = 14.0f;
    const Vector2 pos{20.0f, 120.0f};
    const Vector2 sz = MeasureTextEx(f, buf, fs, 0.5f);
    DrawRectangle(static_cast<int>(pos.x - 6.0f),
                  static_cast<int>(pos.y - 4.0f),
                  static_cast<int>(sz.x + 12.0f),
                  static_cast<int>(sz.y + 8.0f),
                  {0, 0, 0, 180});
    DrawTextEx(f, buf, pos, fs, 0.5f, {255, 255, 255, 255});
}

void DebugOverlay::DrawKinetics(const IReactor& reactor, const SimTunables& t) {
    if (!enabled_) return;

    const float n = reactor.GetNeutronPopulation();
    const float rho = reactor.GetReactivity();
    const auto precursors = reactor.GetPrecursors();
    const float rod = reactor.GetControlRodPosition();

    // --- Push the current sample into the ring buffer ---
    KineticsSample& slot = history_[historyHead_];
    slot.n = n;
    for (int i = 0; i < 6; ++i) slot.precursors[i] = precursors[i];
    slot.rod = rod;
    historyHead_ = (historyHead_ + 1) % kHistoryCap;
    if (historyCount_ < kHistoryCap) ++historyCount_;

    float sumLambdaC = 0.0f;
    for (std::size_t i = 0; i < precursors.size(); ++i) {
        sumLambdaC += t.delayed[i].lambda_i * precursors[i];
    }

    // --- Layout ---
    constexpr float panelW = 540.0f;
    constexpr float panelX = 20.0f; // distance from right edge subtracted below
    const float panelRight = static_cast<float>(VirtualScreen::Width()) - panelX;
    const float panelLeft = panelRight - panelW;
    constexpr float panelTop = 110.0f;

    constexpr float graphPadX = 10.0f;
    constexpr float graphPadY = 10.0f;
    constexpr float graphH = 180.0f;
    const Rectangle graphRect{
        panelLeft + graphPadX,
        panelTop + graphPadY,
        panelW - 2.0f * graphPadX,
        graphH
    };
    const float tableY = graphRect.y + graphRect.height + 14.0f;

    // --- Build the text block (table) so we know its height for the panel bg ---
    char buf[1400];
    int off = snprintf(buf, sizeof(buf),
        "KINETICS  (per-series normalized graph above)\n"
        "rho        = %+.6f   (beta = %.6f)\n"
        "rho/beta   = %+.3f\n"
        "n          = %.4e\n"
        "rod pos    = %.4f\n"
        "src S      = %.2e   sum lambda*C = %.4e\n"
        "\n"
        "PRECURSORS\n"
        "    grp  half-life    beta_i     C_i          lambda*C\n",
        rho, t.beta_total,
        (t.beta_total != 0.0f ? rho / t.beta_total : 0.0f),
        n, rod,
        t.sourceNeutrons, sumLambdaC);

    for (std::size_t i = 0; i < precursors.size(); ++i) {
        const float lambda = t.delayed[i].lambda_i;
        const float beta_i = t.delayed[i].beta_i;
        const float halfLife = 0.69314718f / lambda;
        const float contrib = lambda * precursors[i];
        off += snprintf(buf + off, sizeof(buf) - off,
            "    G%zu  %7.2fs   %.6f  %.4e  %.4e\n",
            i, halfLife, beta_i, precursors[i], contrib);
    }

    const Font& f = Theme::OcrFont();
    constexpr float fs = 13.0f;
    const Vector2 textSize = MeasureTextEx(f, buf, fs, 0.5f);
    const float panelBottom = tableY + textSize.y + 10.0f;

    // --- Panel background ---
    DrawRectangle(
        static_cast<int>(panelLeft - 4.0f),
        static_cast<int>(panelTop - 4.0f),
        static_cast<int>(panelW + 8.0f),
        static_cast<int>(panelBottom - panelTop + 4.0f),
        {0, 0, 0, 200});

    // --- Graph background + border ---
    DrawRectangleRec(graphRect, {15, 15, 20, 255});
    DrawRectangleLinesEx(graphRect, 1.0f, {80, 80, 90, 255});

    // --- Plot each series, per-series normalized ---
    auto plotSeries = [&](auto sampleAccessor, Color color, float thickness) {
        if (historyCount_ < 2) return;
        // Find min/max across the live window
        const int start = (historyCount_ < kHistoryCap) ? 0 : historyHead_;
        float lo = sampleAccessor(history_[start]);
        float hi = lo;
        for (int k = 0; k < historyCount_; ++k) {
            const int idx = (start + k) % kHistoryCap;
            const float v = sampleAccessor(history_[idx]);
            if (v < lo) lo = v;
            if (v > hi) hi = v;
        }
        const float range = hi - lo;
        const float xStep = graphRect.width / static_cast<float>(historyCount_ - 1);
        // Use bottom 6px padding so lines at min/max don't touch the border
        const float yTop = graphRect.y + 4.0f;
        const float yBot = graphRect.y + graphRect.height - 4.0f;
        const float yH = yBot - yTop;

        Vector2 prev{0, 0};
        for (int k = 0; k < historyCount_; ++k) {
            const int idx = (start + k) % kHistoryCap;
            const float v = sampleAccessor(history_[idx]);
            const float norm = (range > 0.0f) ? (v - lo) / range : 0.5f;
            const float x = graphRect.x + xStep * k;
            const float y = yBot - norm * yH;
            const Vector2 cur{x, y};
            if (k > 0) DrawLineEx(prev, cur, thickness, color);
            prev = cur;
        }
    };

    // Order matters: draw rod first (background-ish), then precursors fastest→slowest,
    // then n on top so it's never obscured.
    plotSeries([](const KineticsSample& s) { return s.rod; }, kRodColor, 1.0f);
    for (int i = 5; i >= 0; --i) {
        plotSeries([i](const KineticsSample& s) { return s.precursors[i]; },
                   kGroupColors[i], 1.0f);
    }
    plotSeries([](const KineticsSample& s) { return s.n; }, kNeutronColor, 1.5f);

    // --- Color swatches in front of each table row ---
    DrawTextEx(f, buf, {panelLeft + graphPadX, tableY}, fs, 0.5f, {255, 255, 255, 255});

    // Overdraw color swatches in the leading blank space of each precursor row.
    // We computed text rows top-down; find the line height once.
    const float lineH = MeasureTextEx(f, "Ag", fs, 0.5f).y;
    // The "PRECURSORS" block starts after: 7 header lines + 1 column-header line = 8 lines down.
    // (Lines: kinetics-header, rho, rho/beta, n, rod, src, blank, PRECURSORS, columns)
    const float precRowsTop = tableY + lineH * 9.0f;
    for (int i = 0; i < 6; ++i) {
        const float y = precRowsTop + lineH * static_cast<float>(i);
        DrawRectangle(
            static_cast<int>(panelLeft + graphPadX),
            static_cast<int>(y + 2.0f),
            10, 10,
            kGroupColors[i]);
    }
    // n + rod swatches (next to those rows in the top block).
    // Top block rows: header(0), rho(1), rho/beta(2), n(3), rod(4), src(5)
    DrawRectangle(
        static_cast<int>(panelLeft + graphPadX + 220.0f),
        static_cast<int>(tableY + lineH * 3.0f + 2.0f),
        10, 10, kNeutronColor);
    DrawRectangle(
        static_cast<int>(panelLeft + graphPadX + 220.0f),
        static_cast<int>(tableY + lineH * 4.0f + 2.0f),
        10, 10, kRodColor);
}

#endif // REACTOR_DEBUG
