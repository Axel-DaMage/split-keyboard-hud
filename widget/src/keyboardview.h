#pragma once

#include "layoutmodel.h"

#include <QColor>
#include <QElapsedTimer>
#include <QHash>
#include <QPainterPath>
#include <QPointer>
#include <QWidget>
#include <QVector>

// Frameless, translucent, always-on-top keyboard HUD.
// Renders the Silakka54 layout and reacts to raw-HID reports:
// pressed keys light up, held layers swap every key's label.
class KeyboardView : public QWidget {
    Q_OBJECT

public:
    explicit KeyboardView(const LayoutModel &layout, QWidget *parent = nullptr);

    void setKeyboardState(quint16 layers, quint64 keyBits);
    void setConnected(bool connected);
    void setStatusText(const QString &text);
    void setUnitScale(qreal scale);
    void setTheme(const QString &name);
    void setPanelOpacity(int percent);
    void reload();

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    struct KeyVisual {
        KeySpec spec;          // resolved for current layer mask
        bool hasSpec = false;
        bool pressed = false;
        qreal fade = 0.0;      // release animation 0..1
        qint64 fadeStart = 0;
    };

    void rebuildSpecs();
    void buildPanelPath();
    void applyAccent(const QColor &c);
    QColor rgbAccent() const;
    void tick();

    const LayoutModel &m_layout;
    QVector<KeyVisual> m_visuals;
    quint16 m_layers = 0;
    quint64 m_keyBits = 0;
    quint16 m_prevLayers = 0;
    quint64 m_prevKeyBits = 0;
    bool m_connected = false;
    QString m_status;
    qreal m_scale = 30.0;      // px per key unit
    QPainterPath m_panelPath;  // keyboard-shaped silhouette (union of keycaps)
    bool m_rgb = false;        // animated RGB accent theme
    QColor m_accent{230, 184, 26};
    QColor m_accentSoft{230, 184, 26, 90};
    QColor m_subOnAccent{70, 55, 10};
    QColor m_panelBg{18, 18, 24, 204};
    QElapsedTimer m_clock;
};
