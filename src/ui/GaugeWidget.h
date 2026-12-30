#pragma once

#include <j/core/CanvasWidget.h>
#include <j/core/JStyle.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace elm {

// Radial automotive gauge widget built on jf::JCanvasWidget.
// All colors and corner radii resolve from jf::JStyle::current() — zero hardcoded theme values.
class GaugeWidget : public jf::JCanvasWidget {
public:
    GaugeWidget(jf::JSceneGraph& graph,
                std::string label,
                std::string unit,
                double minVal,
                double maxVal,
                int decimals = 0,
                double warnVal = 0.0,
                double dangerVal = 0.0,
                bool hasZones = false)
        : jf::JCanvasWidget(graph, "GaugeWidget"),
          m_label(std::move(label)),
          m_unit(std::move(unit)),
          m_min(minVal),
          m_max(maxVal),
          m_decimals(decimals),
          m_warn(warnVal),
          m_danger(dangerVal),
          m_hasZones(hasZones)
    {
        auto& l = m_graph.getLayout(m_nodeId);
        l.minWidth = 150.0f;
        l.minHeight = 145.0f;
        l.boundingBox.width = 180.0f;
        l.boundingBox.height = 160.0f;
        setHSizePolicy(jf::JSizePolicyMode::Expanding, 1);
        setVSizePolicy(jf::JSizePolicyMode::Expanding, 1);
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
        c.rect(0.f, 0.f, w, h, st.Surface1, st.cornerRadius, st.borderWidth, st.Border);

        const float pad = st.fieldPadding;
        const float lh  = jf::JTextHelper::hasAtlas() ? jf::JTextHelper::lineHeight() : 14.0f;

        // Title at top
        c.textCentered(w * 0.5f, pad + lh * 0.5f, m_label, st.LabelText);

        // Dial geometry
        const float topY   = pad + lh + 6.0f;
        const float availH = std::max(40.0f, h - topY - pad);
        const float availW = std::max(40.0f, w - pad * 2.0f);
        const float r      = std::min(availW * 0.44f, availH * 0.48f);
        const float cx     = w * 0.5f;
        const float cy     = topY + availH * 0.56f;
        const float trackW = std::clamp(r * 0.16f, 5.0f, 11.0f);

        constexpr float kStartDeg = 135.0f;
        constexpr float kSweepDeg = 270.0f;

        // Base arc track
        c.arc(cx, cy, r, kStartDeg, kStartDeg + kSweepDeg, st.Surface3, trackW);

        const double span = std::max(1e-6, m_max - m_min);

        // Optional warning & danger zone highlights along outer edge of track
        if (m_hasZones && m_warn > m_min && m_warn < m_max) {
            const float wPct = static_cast<float>(std::clamp((m_warn - m_min) / span, 0.0, 1.0));
            const float dPct = static_cast<float>(std::clamp((m_danger - m_min) / span, 0.0, 1.0));
            const float zoneR = r + trackW * 0.55f;
            if (dPct > wPct) {
                c.arc(cx, cy, zoneR,
                      kStartDeg + wPct * kSweepDeg,
                      kStartDeg + dPct * kSweepDeg,
                      st.Warning, 2.5f);
            }
            if (dPct < 1.0f) {
                c.arc(cx, cy, zoneR,
                      kStartDeg + dPct * kSweepDeg,
                      kStartDeg + kSweepDeg,
                      st.Danger, 2.5f);
            }
        }

        // Active sweep arc & needle indicator
        const uint8_t* activeCol = st.Accent;
        if (m_hasValue) {
            const double pct = std::clamp((m_value - m_min) / span, 0.0, 1.0);
            if (m_hasZones) {
                if (m_value >= m_danger)      activeCol = st.Danger;
                else if (m_value >= m_warn)   activeCol = st.Warning;
                else                          activeCol = st.Success;
            }
            const float endDeg = kStartDeg + static_cast<float>(pct) * kSweepDeg;
            if (endDeg > kStartDeg + 0.5f) {
                c.arc(cx, cy, r, kStartDeg, endDeg, activeCol, trackW);
            }
            // Needle tip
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
        c.textCentered(cx, cy - lh * 0.1f, valBuf, m_hasValue ? st.TextPrimary : st.MutedText);
        c.textCentered(cx, cy + lh * 0.95f, m_unit, st.TextSecondary);

        // Min / max scale captions near bottom of arc
        char minBuf[16], maxBuf[16];
        std::snprintf(minBuf, sizeof(minBuf), "%.0f", m_min);
        std::snprintf(maxBuf, sizeof(maxBuf), "%.0f", m_max);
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
    double      m_warn{0.0};
    double      m_danger{0.0};
    bool        m_hasZones{false};
    double      m_value{0.0};
    bool        m_hasValue{false};
};

} // namespace elm
