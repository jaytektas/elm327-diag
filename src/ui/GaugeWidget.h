#pragma once

#include "../obd/AppConfig.h"
#include "../obd/MonitorConfig.h"
#include "../obd/ObdTypes.h"
#include <j/core/CanvasWidget.h>
#include <j/core/JStyle.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace elm {

// Radial automotive gauge widget built on jf::JCanvasWidget.
// Supports configurable Min/Max range plus BOTH low-side and high-side Warning/Danger zones.
// All colors and corner radii resolve from jf::JStyle::current().
class GaugeWidget : public jf::JCanvasWidget {
public:
    GaugeWidget(jf::JSceneGraph& graph,
                std::string label,
                std::string unit,
                double minVal,
                double maxVal,
                int decimals = 0,
                double highWarn = 0.0,
                double highDanger = 0.0,
                bool hasHighZones = false)
        : jf::JCanvasWidget(graph, "GaugeWidget"),
          m_label(std::move(label)),
          m_unit(std::move(unit)),
          m_min(minVal),
          m_max(maxVal),
          m_decimals(decimals),
          m_highWarn(highWarn),
          m_highDanger(highDanger),
          m_hasHigh(hasHighZones)
    {
        auto& l = m_graph.getLayout(m_nodeId);
        l.minWidth = 140.0f;
        l.minHeight = 135.0f;
        l.boundingBox.width = 175.0f;
        l.boundingBox.height = 152.0f;
        setHSizePolicy(jf::JSizePolicyMode::Expanding, 1);
        setVSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    }

    void configureForPid(const PidDefinition& def,
                         const MonitorRule* rule,
                         const AppConfig& cfg) {
        m_label    = def.name;
        m_unit     = cfg.displayUnit(def.pid);
        m_decimals = cfg.displayDecimals(def.pid);

        const double siMin = rule ? rule->minRange : def.minVal;
        const double siMax = rule ? rule->maxRange : def.maxVal;
        m_min = cfg.toDisplayValue(def.pid, siMin);
        m_max = cfg.toDisplayValue(def.pid, siMax);
        if (m_max <= m_min) m_max = m_min + 1.0;

        if (rule) {
            m_hasLow     = rule->enabled && rule->hasLow;
            m_lowWarn    = cfg.toDisplayValue(def.pid, rule->lowWarn);
            m_lowDanger  = cfg.toDisplayValue(def.pid, rule->lowDanger);
            m_hasHigh    = rule->enabled && rule->hasHigh;
            m_highWarn   = cfg.toDisplayValue(def.pid, rule->highWarn);
            m_highDanger = cfg.toDisplayValue(def.pid, rule->highDanger);
        } else {
            m_hasLow     = false;
            m_hasHigh    = def.hasZones;
            m_highWarn   = cfg.toDisplayValue(def.pid, def.warnVal);
            m_highDanger = cfg.toDisplayValue(def.pid, def.dangerVal);
        }
        invalidate();
    }

    void setValue(double v) {
        if (!m_hasValue || std::abs(m_value - v) > 1e-4) {
            m_value = v;
            m_hasValue = true;
            invalidate();
        }
    }

    void clearValue() {
        if (m_hasValue) {
            m_hasValue = false;
            invalidate();
        }
    }

    void setLabel(std::string label) {
        if (m_label != label) {
            m_label = std::move(label);
            invalidate();
        }
    }

    void draw(jf::JCanvas& c, float w, float h) override {
        const auto& st = jf::JStyle::current();

        // Determine current alert severity for border highlight & arc color
        AlertLevel alert = AlertLevel::Ok;
        if (m_hasValue) {
            if ((m_hasHigh && m_value >= m_highDanger) || (m_hasLow && m_value <= m_lowDanger)) {
                alert = AlertLevel::Danger;
            } else if ((m_hasHigh && m_value >= m_highWarn) || (m_hasLow && m_value <= m_lowWarn)) {
                alert = AlertLevel::Warning;
            }
        }

        const uint8_t* cardBorder = (alert == AlertLevel::Danger)  ? st.Danger
                                  : (alert == AlertLevel::Warning) ? st.Warning
                                  : st.Border;
        const float borderW = (alert != AlertLevel::Ok) ? (st.borderWidth + 1.0f) : st.borderWidth;
        c.rect(0.f, 0.f, w, h, st.Surface1, st.cornerRadius, borderW, cardBorder);

        const float pad = st.fieldPadding;
        const float lh  = jf::JTextHelper::hasAtlas() ? jf::JTextHelper::lineHeight() : 14.0f;

        // Title at top
        c.textCentered(w * 0.5f, pad + lh * 0.5f, m_label, st.LabelText);

        // Dial geometry
        const float topY   = pad + lh + 4.0f;
        const float availH = std::max(40.0f, h - topY - pad);
        const float availW = std::max(40.0f, w - pad * 2.0f);
        const float r      = std::min(availW * 0.43f, availH * 0.47f);
        const float cx     = w * 0.5f;
        const float cy     = topY + availH * 0.55f;
        const float trackW = std::clamp(r * 0.16f, 5.0f, 10.0f);

        constexpr float kStartDeg = 135.0f;
        constexpr float kSweepDeg = 270.0f;

        // Base arc track
        c.arc(cx, cy, r, kStartDeg, kStartDeg + kSweepDeg, st.Surface3, trackW);

        const double span = std::max(1e-6, m_max - m_min);
        const float zoneR = r + trackW * 0.55f;

        // Low-side warning & danger arc highlights
        if (m_hasLow && m_lowWarn > m_min && m_lowWarn < m_max) {
            const float ldPct = static_cast<float>(std::clamp((m_lowDanger - m_min) / span, 0.0, 1.0));
            const float lwPct = static_cast<float>(std::clamp((m_lowWarn   - m_min) / span, 0.0, 1.0));
            if (ldPct > 0.01f) {
                c.arc(cx, cy, zoneR, kStartDeg, kStartDeg + ldPct * kSweepDeg, st.Danger, 2.5f);
            }
            if (lwPct > ldPct) {
                c.arc(cx, cy, zoneR, kStartDeg + ldPct * kSweepDeg, kStartDeg + lwPct * kSweepDeg, st.Warning, 2.5f);
            }
        }

        // High-side warning & danger arc highlights
        if (m_hasHigh && m_highWarn > m_min && m_highWarn < m_max) {
            const float hwPct = static_cast<float>(std::clamp((m_highWarn   - m_min) / span, 0.0, 1.0));
            const float hdPct = static_cast<float>(std::clamp((m_highDanger - m_min) / span, 0.0, 1.0));
            if (hdPct > hwPct) {
                c.arc(cx, cy, zoneR, kStartDeg + hwPct * kSweepDeg, kStartDeg + hdPct * kSweepDeg, st.Warning, 2.5f);
            }
            if (hdPct < 0.99f) {
                c.arc(cx, cy, zoneR, kStartDeg + hdPct * kSweepDeg, kStartDeg + kSweepDeg, st.Danger, 2.5f);
            }
        }

        // Active sweep arc & needle
        const uint8_t* activeCol = (alert == AlertLevel::Danger)  ? st.Danger
                                 : (alert == AlertLevel::Warning) ? st.Warning
                                 : (m_hasLow || m_hasHigh)        ? st.Success
                                 : st.Accent;

        if (m_hasValue) {
            const double pct = std::clamp((m_value - m_min) / span, 0.0, 1.0);
            const float endDeg = kStartDeg + static_cast<float>(pct) * kSweepDeg;
            if (endDeg > kStartDeg + 0.5f) {
                c.arc(cx, cy, r, kStartDeg, endDeg, activeCol, trackW);
            }
            const float rad = endDeg * static_cast<float>(M_PI) / 180.0f;
            const float nx1 = cx + std::cos(rad) * (r * 0.45f);
            const float ny1 = cy + std::sin(rad) * (r * 0.45f);
            const float nx2 = cx + std::cos(rad) * (r - trackW * 0.35f);
            const float ny2 = cy + std::sin(rad) * (r - trackW * 0.35f);
            c.line(nx1, ny1, nx2, ny2, st.TextPrimary, 2.5f);
        }

        // Numeric value & unit readout
        char valBuf[32];
        if (m_hasValue) {
            std::snprintf(valBuf, sizeof(valBuf), "%.*f", m_decimals, m_value);
        } else {
            std::snprintf(valBuf, sizeof(valBuf), "--");
        }
        const uint8_t* valCol = !m_hasValue                 ? st.MutedText
                              : (alert == AlertLevel::Danger)  ? st.Danger
                              : (alert == AlertLevel::Warning) ? st.Warning
                              : st.TextPrimary;
        c.textCentered(cx, cy - lh * 0.1f, valBuf, valCol);
        c.textCentered(cx, cy + lh * 0.95f, m_unit, st.TextSecondary);

        // Min / max scale labels
        char minBuf[20], maxBuf[20];
        if (m_max >= 10000.0) {
            std::snprintf(minBuf, sizeof(minBuf), "%.0fk", m_min / 1000.0);
            std::snprintf(maxBuf, sizeof(maxBuf), "%.0fk", m_max / 1000.0);
        } else {
            std::snprintf(minBuf, sizeof(minBuf), "%.0f", m_min);
            std::snprintf(maxBuf, sizeof(maxBuf), "%.0f", m_max);
        }
        c.text(pad, h - pad - lh, minBuf, st.MutedText);
        float maxW = jf::JTextHelper::hasAtlas() ? jf::JTextHelper::measureWidth(maxBuf) : 24.0f;
        c.text(w - pad - maxW, h - pad - lh, maxBuf, st.MutedText);
    }

private:
    std::string m_label;
    std::string m_unit;
    double      m_min{0.0};
    double      m_max{100.0};
    int         m_decimals{0};
    double      m_lowWarn{0.0};
    double      m_lowDanger{0.0};
    bool        m_hasLow{false};
    double      m_highWarn{0.0};
    double      m_highDanger{0.0};
    bool        m_hasHigh{false};
    double      m_value{0.0};
    bool        m_hasValue{false};
};

} // namespace elm
