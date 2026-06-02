#include "KineticsPanel.h"

#ifdef REACTOR_DEBUG

#include "imgui.h"
#include "implot.h"
#include "../Reactor/IReactor.h"
#include "../Reactor/SimTunables.h"
#include <array>
#include <cstddef>
#include <cstdio>

namespace {
    // ImPlot's canonical ring buffer (mirrors the implot_demo ScrollingBuffer):
    // a fixed-capacity ImVec2 store plus a wrap offset PlotLine reads directly.
    // ~20 s of history at 60 fps.
    constexpr int   kMaxSamples = 1200;
    constexpr float kWindowSec  = 20.0f;
    // If sampling pauses longer than this (F3 re-toggle, reactor restart), the
    // trace is stale — wipe it so we start a clean curve instead of drawing a
    // straight line across the gap.
    constexpr double kStaleGapSec = 0.5;

    struct ScrollingBuffer {
        int Offset = 0;
        ImVector<ImVec2> Data;
        void AddPoint(float x, float y) {
            if (Data.size() < kMaxSamples) {
                Data.push_back(ImVec2(x, y));
            } else {
                Data[Offset] = ImVec2(x, y);
                Offset = (Offset + 1) % kMaxSamples;
            }
        }
        void Clear() { Data.clear(); Offset = 0; }
    };

    // One buffer per plotted series: neutron pop, 6 precursor groups, rod, rho/beta.
    ScrollingBuffer nBuf_;
    ScrollingBuffer precBuf_[6];
    ScrollingBuffer rodBuf_;
    ScrollingBuffer rhoBetaBuf_;
    double lastSampleTime_ = -1.0;

    constexpr ImVec4 kNeutronCol{1.00f, 1.00f, 1.00f, 1.00f};
    constexpr ImVec4 kRodCol    {0.63f, 0.63f, 0.63f, 1.00f};
    constexpr ImVec4 kRhoBetaCol{0.00f, 0.86f, 0.86f, 1.00f};
    // Slowest group (G0, ~56 s) red → fastest (G5, ~0.23 s) purple.
    constexpr ImVec4 kGroupCol[6] = {
        {1.00f, 0.31f, 0.31f, 1.0f}, // G0 red
        {1.00f, 0.65f, 0.00f, 1.0f}, // G1 orange
        {1.00f, 0.92f, 0.24f, 1.0f}, // G2 yellow
        {0.31f, 0.90f, 0.31f, 1.0f}, // G3 green
        {0.31f, 0.71f, 1.00f, 1.0f}, // G4 blue
        {0.78f, 0.47f, 1.00f, 1.0f}, // G5 purple
    };

    void PlotSeries(const char* label, ScrollingBuffer& b, ImVec4 col, float weight) {
        if (b.Data.empty()) return;
        ImPlot::SetNextLineStyle(col, weight);
        ImPlot::PlotLine(label, &b.Data[0].x, &b.Data[0].y,
                         b.Data.size(), 0, b.Offset, 2 * sizeof(float));
    }

    void Swatch(ImVec4 col) {
        ImGui::ColorButton("##sw", col,
            ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoPicker |
            ImGuiColorEditFlags_NoDragDrop,
            ImVec2(12, 12));
        ImGui::SameLine();
    }
}

void KineticsPanel::Draw(const IReactor& reactor, SimTunables& tun) {
    const float n   = reactor.GetNeutronPopulation();
    const float rho = reactor.GetReactivity();
    const float rod = reactor.GetControlRodPosition();
    const std::array<float, 6> precursors = reactor.GetPrecursors();
    const float fuelTemp = reactor.GetFuelTemp();
    const float rhoDopp  = reactor.GetDopplerReactivity();

    const float rhoBeta = (tun.beta_total != 0.0f) ? rho / tun.beta_total : 0.0f;
    float sumLambdaC = 0.0f;
    for (std::size_t i = 0; i < precursors.size(); ++i) {
        sumLambdaC += tun.delayed[i].lambda_i * precursors[i];
    }

    // --- Sample into the ring buffers (drop stale history first) ---
    const double now = ImGui::GetTime();
    if (lastSampleTime_ < 0.0 || now - lastSampleTime_ > kStaleGapSec) {
        nBuf_.Clear();
        rodBuf_.Clear();
        rhoBetaBuf_.Clear();
        for (auto& b : precBuf_) b.Clear();
    }
    lastSampleTime_ = now;

    const float t = static_cast<float>(now);
    nBuf_.AddPoint(t, n);
    rodBuf_.AddPoint(t, rod);
    rhoBetaBuf_.AddPoint(t, rhoBeta);
    for (std::size_t i = 0; i < precursors.size(); ++i) {
        precBuf_[i].AddPoint(t, precursors[i]);
    }

    ImGui::SetNextWindowSize(ImVec2(660, 760), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Reactor Kinetics")) {
        ImGui::End();
        return;
    }

    // --- Time-series plot ---
    if (ImPlot::BeginPlot("##kinetics", ImVec2(-1, 300))) {
        ImPlot::SetupAxis(ImAxis_X1, "t (s)");
        ImPlot::SetupAxis(ImAxis_Y1, "n / precursors (log)");
        ImPlot::SetupAxisScale(ImAxis_Y1, ImPlotScale_Log10);
        ImPlot::SetupAxis(ImAxis_Y2, "rod / rho/beta", ImPlotAxisFlags_AuxDefault);
        ImPlot::SetupAxisLimits(ImAxis_X1, now - kWindowSec, now, ImPlotCond_Always);
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Outside);

        // Populations on the log axis.
        ImPlot::SetAxes(ImAxis_X1, ImAxis_Y1);
        PlotSeries("n", nBuf_, kNeutronCol, 2.0f);
        for (int i = 0; i < 6; ++i) {
            char lbl[8];
            std::snprintf(lbl, sizeof(lbl), "G%d", i);
            PlotSeries(lbl, precBuf_[i], kGroupCol[i], 1.0f);
        }

        // Rod + rho/beta on the linear right axis.
        ImPlot::SetAxes(ImAxis_X1, ImAxis_Y2);
        PlotSeries("rod", rodBuf_, kRodCol, 1.5f);
        PlotSeries("rho/beta", rhoBetaBuf_, kRhoBetaCol, 1.5f);

        ImPlot::EndPlot();
    }

    // --- Scalar readouts ---
    ImGui::SeparatorText("State");
    ImGui::Text("rho       = %+.6f   (beta = %.6f)", rho, tun.beta_total);
    // rho/beta: 1.0 == prompt-critical. Warn as it approaches the cliff.
    const ImVec4 marginCol = (rhoBeta > 0.8f) ? ImVec4(1, 0.4f, 0.4f, 1)
                                              : ImVec4(0.8f, 0.8f, 0.8f, 1);
    ImGui::TextColored(marginCol, "rho/beta  = %+.3f   (1.0 = prompt-critical)", rhoBeta);
    ImGui::Text("n         = %.4e", n);
    ImGui::Text("rod pos   = %.4f", rod);
    ImGui::Text("fuel temp = %.2f    rho_doppler = %+.6f", fuelTemp, rhoDopp);
    ImGui::Text("src S     = %.2e    sum lambda*C = %.4e", tun.sourceNeutrons, sumLambdaC);

    // --- Per-group precursor breakdown ---
    ImGui::SeparatorText("Precursors (Keepin 6-group)");
    constexpr ImGuiTableFlags tblFlags = ImGuiTableFlags_Borders |
        ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp;
    if (ImGui::BeginTable("precursors", 6, tblFlags)) {
        ImGui::TableSetupColumn("");
        ImGui::TableSetupColumn("grp");
        ImGui::TableSetupColumn("half-life");
        ImGui::TableSetupColumn("beta_i");
        ImGui::TableSetupColumn("C_i");
        ImGui::TableSetupColumn("lambda*C");
        ImGui::TableHeadersRow();
        for (std::size_t i = 0; i < precursors.size(); ++i) {
            const float lambda   = tun.delayed[i].lambda_i;
            const float halfLife = 0.69314718f / lambda;
            const float contrib  = lambda * precursors[i];
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); Swatch(kGroupCol[i]);
            ImGui::TableNextColumn(); ImGui::Text("G%zu", i);
            ImGui::TableNextColumn(); ImGui::Text("%.2f s", halfLife);
            ImGui::TableNextColumn(); ImGui::Text("%.6f", tun.delayed[i].beta_i);
            ImGui::TableNextColumn(); ImGui::Text("%.4e", precursors[i]);
            ImGui::TableNextColumn(); ImGui::Text("%.4e", contrib);
        }
        ImGui::EndTable();
    }

    // --- Live tunable sliders (mutate the reactor's tunables by reference) ---
    if (ImGui::CollapsingHeader("Tunables", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderFloat("kineticsTimeScale", &tun.kineticsTimeScale, 0.1f, 10.0f,
                           "%.2f", ImGuiSliderFlags_Logarithmic);
        ImGui::SliderFloat("rodWorth", &tun.rodWorth, 0.001f, 0.05f, "%.4f");
        ImGui::SliderFloat("rodSpeed", &tun.rodSpeed, 0.01f, 2.0f, "%.3f");
        ImGui::SliderFloat("Lambda", &tun.Lambda, 1.0e-6f, 1.0e-3f,
                           "%.2e", ImGuiSliderFlags_Logarithmic);

        ImGui::SeparatorText("Doppler (Phase 2 calibration)");
        ImGui::SliderFloat("alphaFuelDoppler", &tun.alphaFuelDoppler, -1.0e-4f, 0.0f, "%.2e");
        ImGui::SliderFloat("fuelHeatRate", &tun.fuelHeatRate, 0.0f, 500.0f, "%.1f");
        ImGui::SliderFloat("fuelToBulkCoolRate", &tun.fuelToBulkCoolRate, 0.01f, 5.0f, "%.3f");
        ImGui::TextDisabled("Note: fuel T_ref is anchored at startup; restart the");
        ImGui::TextDisabled("reactor to re-baseline rho_doppler after big heat-rate edits.");
    }

    ImGui::End();
}

#endif // REACTOR_DEBUG
