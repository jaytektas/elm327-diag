#pragma once

#include <j/core/CanvasWidget.h>
#include <j/core/JStyle.h>

#include <algorithm>
#include <string>

namespace elm {

// Full-width, theme-styled status & guidance banner pinned above the diagnostic tabs.
// Shows a colored left accent bar, bold-style headline, and actionable guidance line.
class StatusBannerWidget : public jf::JCanvasWidget {
public:
    enum class Severity : uint8_t {
        Info,
        Success,
        Warning,
        Danger
    };

    explicit StatusBannerWidget(jf::JSceneGraph& graph)
        : jf::JCanvasWidget(graph, "StatusBannerWidget")
    {
        auto& l = m_graph.getLayout(m_nodeId);
        l.boundingBox.width = 900.0f;
        l.boundingBox.height = 54.0f;
        l.minWidth = 300.0f;
        l.minHeight = 52.0f;
        setHSizePolicy(jf::JSizePolicyMode::Expanding, 1);
        setVSizePolicy(jf::JSizePolicyMode::Fixed, 0);
    }

    void setBanner(Severity sev, std::string headline, std::string detail) {
        if (m_sev == sev && m_headline == headline && m_detail == detail) return;
        m_sev = sev;
        m_headline = std::move(headline);
        m_detail = std::move(detail);
        invalidate();
    }

    void draw(jf::JCanvas& c, float w, float h) override {
        const auto& st = jf::JStyle::current();
        const uint8_t* accent = st.Accent;
        switch (m_sev) {
            case Severity::Info:    accent = st.Accent;  break;
            case Severity::Success: accent = st.Success; break;
            case Severity::Warning: accent = st.Warning; break;
            case Severity::Danger:  accent = st.Danger;  break;
        }

        // Subtle tinted surface fill + theme border + left accent bar
        uint8_t fill[4] = {
            static_cast<uint8_t>((int(st.Surface1[0]) * 7 + int(accent[0])) / 8),
            static_cast<uint8_t>((int(st.Surface1[1]) * 7 + int(accent[1])) / 8),
            static_cast<uint8_t>((int(st.Surface1[2]) * 7 + int(accent[2])) / 8),
            255
        };
        uint8_t border[4] = {accent[0], accent[1], accent[2], 140};

        c.rect(0.f, 0.f, w, h, fill, st.cornerRadius, st.borderWidth, border);
        c.fillRect(0.f, 0.f, 5.f, h, accent, st.cornerRadius);

        const float padX = 14.f;
        const float lh   = jf::JTextHelper::hasAtlas() ? jf::JTextHelper::lineHeight() : 14.f;
        const float maxW = std::max(40.f, w - padX * 2.f);

        if (m_detail.empty()) {
            c.text(padX, (h - lh) * 0.5f, m_headline, st.TextPrimary, maxW);
        } else {
            const float gap = 4.f;
            const float topY = std::max(4.f, (h - (lh * 2.f + gap)) * 0.5f);
            c.text(padX, topY, m_headline, st.TextPrimary, maxW);
            c.text(padX, topY + lh + gap, m_detail, st.TextSecondary, maxW);
        }
    }

private:
    Severity    m_sev{Severity::Info};
    std::string m_headline;
    std::string m_detail;
};

} // namespace elm
