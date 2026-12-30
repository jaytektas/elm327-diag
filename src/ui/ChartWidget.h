#pragma once

#include <j/core/JWidget.h>
#include <j/core/JStyle.h>
#include <j/graphics/Chart.h>

namespace elm {

// JWidget host around jf::JChart so a GPU-accelerated vector chart participates directly
// in JContainer layouts, hover crosshairs, and mouse-wheel X zoom.
class ChartWidget : public jf::JWidget {
public:
    explicit ChartWidget(jf::JSceneGraph& graph, float w = 640.0f, float h = 320.0f)
        : jf::JWidget(graph, "ChartWidget")
    {
        auto& l = m_graph.getLayout(m_nodeId);
        l.boundingBox.width = w;
        l.boundingBox.height = h;
        l.minWidth = 260.0f;
        l.minHeight = 180.0f;
        setHSizePolicy(jf::JSizePolicyMode::Expanding, 1);
        setVSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    }

    jf::JChart& chart() { return m_chart; }
    const jf::JChart& chart() const { return m_chart; }

    void invalidateChart() {
        m_graph.invalidateNode(m_nodeId, jf::DirtySelf);
    }

    void populateRenderPrimitives(jf::JPrimitiveBuffer& buf) override {
        const jf::JRect b = m_graph.getLayoutConst(m_nodeId).boundingBox;
        m_chart.setRect(b.x, b.y, b.width, b.height);
        m_chart.render(buf);
    }

    void handleMouseMove(float mx, float my) override {
        const jf::JRect b = m_graph.getLayoutConst(m_nodeId).boundingBox;
        if (mx >= b.x && mx <= b.x + b.width && my >= b.y && my <= b.y + b.height) {
            m_chart.setHover(mx, my);
            m_graph.invalidateNode(m_nodeId, jf::DirtySelf);
        } else {
            m_chart.clearHover();
        }
    }

    bool handleScroll(float mx, float my, float wheel) override {
        const jf::JRect b = m_graph.getLayoutConst(m_nodeId).boundingBox;
        if (mx >= b.x && mx <= b.x + b.width && my >= b.y && my <= b.y + b.height && wheel != 0.0f) {
            m_chart.zoomX(wheel > 0.0f ? 0.85 : 1.18, m_chart.pixelToDataX(mx));
            m_graph.invalidateNode(m_nodeId, jf::DirtySelf);
            return true;
        }
        return false;
    }

private:
    jf::JChart m_chart;
};

} // namespace elm
