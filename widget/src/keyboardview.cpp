#include "keyboardview.h"

#include <QFontMetrics>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QtMath>

namespace {

const QColor kAnchorHome(92, 160, 195, 255);   // deep celeste — F/J anchors
const QColor kText(226, 226, 232, 255);
const QColor kTextDim(140, 140, 155, 255);
const QColor kTextOnAccent(30, 30, 36, 255);
const QColor kOk(80, 200, 120, 255);
const QColor kErr(220, 90, 90, 255);

// Per-theme palettes: dark surfaces tinted toward the accent hue so the
// whole HUD restyles, not just the pressed-key flash.
HudPalette paletteFor(const QString &name) {
    if (name == QLatin1String("cyan")) {
        return {QColor(56, 189, 248),   // accent
                QColor(33, 48, 60),     // keyBg
                QColor(58, 108, 134, 170),
                QColor(22, 32, 40),     // emptyBg
                QColor(46, 84, 104, 120),
                QColor(15, 22, 28)};    // panelBg
    }
    if (name == QLatin1String("green")) {
        return {QColor(74, 222, 128),
                QColor(32, 50, 40),
                QColor(56, 110, 86, 170),
                QColor(21, 33, 27),
                QColor(44, 86, 66, 120),
                QColor(14, 21, 17)};
    }
    if (name == QLatin1String("pink")) {
        return {QColor(244, 114, 182),
                QColor(52, 38, 50),
                QColor(112, 74, 102, 170),
                QColor(34, 25, 33),
                QColor(80, 54, 74, 120),
                QColor(24, 17, 22)};
    }
    if (name == QLatin1String("mono")) {
        return {QColor(200, 200, 210),
                QColor(42, 42, 50),
                QColor(86, 86, 102, 170),
                QColor(27, 27, 34),
                QColor(58, 58, 74, 120),
                QColor(19, 19, 24)};
    }
    if (name == QLatin1String("rgb")) {
        // neutral surfaces; the accent animates across the spectrum
        return {QColor(230, 184, 26),
                QColor(40, 40, 50),
                QColor(72, 72, 94, 170),
                QColor(26, 26, 32),
                QColor(52, 52, 68, 120),
                QColor(16, 16, 22)};
    }
    // amber (default)
    return {QColor(230, 184, 26),
            QColor(48, 42, 34),
            QColor(108, 90, 62, 170),
            QColor(31, 27, 22),
            QColor(78, 66, 46, 120),
            QColor(28, 24, 19)};
}

constexpr qreal kPanelPad = 3.0;     // silhouette inflation around keycaps
constexpr qreal kPanelMargin = 4.0;  // window edge → panel edge
constexpr int kStatusH = 15;         // floating status line under the panel

QString modGlyph(const QString &m) {
    if (m == QLatin1String("LSFT") || m == QLatin1String("RSFT")) return QStringLiteral("⇧");
    if (m == QLatin1String("LCTL") || m == QLatin1String("RCTL")) return QStringLiteral("⌃");
    if (m == QLatin1String("LALT") || m == QLatin1String("RALT")) return QStringLiteral("⌥");
    if (m == QLatin1String("LGUI") || m == QLatin1String("RGUI")) return QStringLiteral("TUX");
    if (m == QLatin1String("LGui")) return QStringLiteral("TUX");
    if (m == QLatin1String("LAlt")) return QStringLiteral("⌥");
    if (m == QLatin1String("LCtrl")) return QStringLiteral("⌃");
    if (m == QLatin1String("LShift")) return QStringLiteral("⇧");
    if (m == QLatin1String("RAlt")) return QStringLiteral("⌥");
    if (m == QLatin1String("RCtrl")) return QStringLiteral("⌃");
    if (m == QLatin1String("RGui")) return QStringLiteral("TUX");
    if (m == QLatin1String("RShift")) return QStringLiteral("⇧");
    return m;
}

QString guiIcon(const QString &label) {
    if (label == QLatin1String("LGui") || label == QLatin1String("RGui") ||
        label == QLatin1String("LGUI") || label == QLatin1String("RGUI") ||
        label == QLatin1String("GUI") ||
        label == QLatin1String("LMeta") || label == QLatin1String("RMeta") ||
        label == QLatin1String("Meta"))
        return QStringLiteral("🐧");
    return QString();
}

} // namespace

KeyboardView::KeyboardView(const LayoutModel &layout, QWidget *parent)
    : QWidget(parent), m_layout(layout) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_NoSystemBackground);
    m_visuals.resize(m_layout.keys().size());
    m_clock.start();
    m_palette = paletteFor(QStringLiteral("amber"));
    applyPanelBg();
    rebuildSpecs();
    buildPanelPath();

    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &KeyboardView::tick);
    timer->start(33);
}

QSize KeyboardView::sizeHint() const {
    const QRectF b = m_layout.bounds();
    const int w = int(b.width() * m_scale + 2 * (kPanelPad + kPanelMargin)) + 1;
    const int h = int(b.height() * m_scale + 2 * (kPanelPad + kPanelMargin) +
                      kStatusH) + 1;
    return {w, h};
}

void KeyboardView::setConnected(bool connected) {
    m_connected = connected;
    update();
}

void KeyboardView::setStatusText(const QString &text) {
    m_status = text;
    update();
}

void KeyboardView::setUnitScale(qreal scale) {
    if (scale <= 0) return;
    m_scale = scale;
    buildPanelPath();
    updateGeometry();
}

void KeyboardView::applyAccent(const QColor &c) {
    m_accent = c;
    m_accentSoft = c;
    m_accentSoft.setAlpha(90);
    m_subOnAccent = c.darker(320);
}

QColor KeyboardView::rgbAccent() const {
    // full hue cycle every ~10 s
    const qreal hue = std::fmod(m_clock.elapsed() / 10000.0, 1.0);
    return QColor::fromHsvF(hue, 0.72, 0.95);
}

void KeyboardView::setTheme(const QString &name) {
    m_rgb = (name == QLatin1String("rgb"));
    m_palette = paletteFor(name);
    applyAccent(m_rgb ? rgbAccent() : m_palette.accent);
    applyPanelBg();
    update();
}

void KeyboardView::applyPanelBg() {
    const QColor &base = m_palette.panelBg;
    m_panelBg = QColor(base.red(), base.green(), base.blue(),
                       qBound(40, m_opacityPct, 100) * 255 / 100);
}

void KeyboardView::setPanelOpacity(int percent) {
    m_opacityPct = qBound(40, percent, 100);
    applyPanelBg();
    update();
}

void KeyboardView::reload() {
    m_visuals.resize(m_layout.keys().size());
    rebuildSpecs();
    buildPanelPath();
    update();
}

void KeyboardView::buildPanelPath() {
    // Union of every keycap rect inflated by kPanelPad → the panel border
    // follows the actual keyboard silhouette (split gap, stagger, empty rows).
    const QRectF b = m_layout.bounds();
    const qreal ox = (kPanelMargin + kPanelPad) - b.left() * m_scale;
    const qreal oy = (kPanelMargin + kPanelPad) - b.top() * m_scale;
    m_panelPath = QPainterPath();
    for (const KeyCap &k : m_layout.keys()) {
        QRectF r(k.rect.x() * m_scale + ox, k.rect.y() * m_scale + oy,
                 k.rect.width() * m_scale, k.rect.height() * m_scale);
        r.adjust(-kPanelPad, -kPanelPad, kPanelPad, kPanelPad);
        QPainterPath kr;
        kr.addRoundedRect(r, 6, 6);
        m_panelPath = m_panelPath.united(kr);
    }
}

void KeyboardView::setKeyboardState(quint16 layers, quint64 keyBits) {
    const qint64 now = m_clock.elapsed();
    const auto &keys = m_layout.keys();
    for (int i = 0; i < keys.size(); ++i) {
        const KeyCap &k = keys[i];
        const bool pressed = (keyBits >> (k.row * 6 + k.col)) & 1ULL;
        KeyVisual &v = m_visuals[i];
        if (pressed && !v.pressed) {
            v.fade = 1.0;
            v.fadeStart = now;
        } else if (!pressed && v.pressed) {
            v.fade = 1.0;
            v.fadeStart = now;
        }
        v.pressed = pressed;
    }
    m_prevLayers = m_layers;
    m_prevKeyBits = m_keyBits;
    m_layers = layers;
    m_keyBits = keyBits;
    if (m_layers != m_prevLayers) rebuildSpecs();
    update();
}

void KeyboardView::rebuildSpecs() {
    const auto &keys = m_layout.keys();
    for (int i = 0; i < keys.size(); ++i) {
        KeyVisual &v = m_visuals[i];
        v.hasSpec = m_layout.effectiveSpec(keys[i], m_layers, &v.spec);
    }
}

void KeyboardView::tick() {
    const qint64 now = m_clock.elapsed();
    bool animating = false;
    for (KeyVisual &v : m_visuals) {
        if (!v.pressed && v.fade > 0.0) {
            // ~140 ms release fade
            v.fade = qMax(0.0, 1.0 - qreal(now - v.fadeStart) / 140.0);
            animating = true;
        }
    }
    if (m_rgb) {
        applyAccent(rgbAccent());
        update();
    } else if (animating) {
        update();
    }
}

void KeyboardView::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    // keyboard-shaped panel silhouette (union of inflated keycaps)
    p.fillPath(m_panelPath, m_panelBg);
    p.setPen(QPen(m_accent, 1));
    p.drawPath(m_panelPath);

    // ---- keys -------------------------------------------------------------
    const QRectF b = m_layout.bounds();
    const qreal ox = (kPanelMargin + kPanelPad) - b.left() * m_scale;
    const qreal oy = (kPanelMargin + kPanelPad) - b.top() * m_scale;
    const qreal gap = 0.8;

    const auto &keys = m_layout.keys();
    for (int i = 0; i < keys.size(); ++i) {
        const KeyCap &k = keys[i];
        const KeyVisual &v = m_visuals[i];
        const qreal intensity = v.pressed ? 1.0 : v.fade;

        QRectF r(k.rect.x() * m_scale + ox, k.rect.y() * m_scale + oy,
                 k.rect.width() * m_scale, k.rect.height() * m_scale);
        r.adjust(gap, gap, -gap, -gap);

        const bool empty = !v.hasSpec;
        QColor fill = empty ? m_palette.emptyBg : m_palette.keyBg;
        QColor border = empty ? m_palette.emptyBorder : m_palette.keyBorder;
        if (!empty) {
            if (k.anchor == QLatin1String("f") || k.anchor == QLatin1String("j"))
                fill = kAnchorHome;
        }
        if (intensity > 0.01) {
            const qreal t = intensity;
            fill = QColor::fromRgbF(
                fill.redF() * (1 - t) + m_accent.redF() * t,
                fill.greenF() * (1 - t) + m_accent.greenF() * t,
                fill.blueF() * (1 - t) + m_accent.blueF() * t);
            border = m_accentSoft;
        }

        QPainterPath keyPath;
        keyPath.addRoundedRect(r, 4, 4);
        p.fillPath(keyPath, fill);
        p.setPen(QPen(border, 0.6));
        p.drawPath(keyPath);

        if (empty) continue;

        // resolve display strings
        QString main, sub;
        QColor subColor = kTextDim;
        bool subAccent = false;
        bool mainIsIcon = false;
        const KeySpec &s = v.spec;
        if (s.kind == QLatin1String("key") || s.kind == QLatin1String("raw")) {
            const QString icon = guiIcon(s.label);
            main = icon.isEmpty() ? s.label : icon;
            mainIsIcon = !icon.isEmpty();
        } else if (s.kind == QLatin1String("modtap")) {
            main = s.tap;
            QStringList g;
            for (const QString &m : s.mods) g << modGlyph(m);
            sub = g.join(QLatin1Char(' '));
        } else if (s.kind == QLatin1String("layertap")) {
            main = s.tap;
            sub = QStringLiteral("L%1").arg(s.layer);
            subAccent = s.layer >= 0 && (m_layers & (1u << s.layer));
        } else if (s.kind == QLatin1String("td")) {
            if (!s.tdSlots.isEmpty()) main = s.tdSlots.first();
            if (s.tdSlots.size() > 1) sub = modGlyph(s.tdSlots.at(1));
        } else if (s.kind == QLatin1String("osm")) {
            QStringList g;
            for (const QString &m : s.mods) g << modGlyph(m);
            main = g.join(QLatin1Char(' '));
            sub = QStringLiteral("1-shot");
        } else if (s.kind == QLatin1String("to")) {
            main = QStringLiteral("TO");
            sub = QString::number(s.layer);
        }
        if (main.isEmpty()) continue;

        const bool onAccent = intensity > 0.5;
        const QColor textColor = onAccent ? kTextOnAccent : kText;
        const QColor subCol = onAccent ? m_subOnAccent : (subAccent ? m_accent : kTextDim);

        // font sizing: fit width
        QFont f = font();
        f.setBold(true);
        if (mainIsIcon)
            f.setFamilies({QStringLiteral("Noto Color Emoji"),
                           QStringLiteral("Sans Serif")});
        const qreal maxMainPx = qMin(r.width() * 0.42, r.height() * 0.52);
        qreal px = maxMainPx;
        QFontMetrics fm(f);
        while (px > 7) {
            f.setPixelSize(qRound(px));
            fm = QFontMetrics(f);
            if (fm.horizontalAdvance(main) <= r.width() - 4) break;
            px -= 1.0;
        }
        p.setFont(f);
        p.setPen(textColor);

        const qreal mainH = r.height() * (sub.isEmpty() ? 0.62 : 0.50);
        QRectF mainRect = r;
        mainRect.setHeight(mainH);
        mainRect.translate(0, sub.isEmpty() ? r.height() * 0.19 : r.height() * 0.10);
        p.drawText(mainRect, Qt::AlignCenter, main);

        if (!sub.isEmpty()) {
            QFont sf = font();
            sf.setPixelSize(qMax(7, qRound(maxMainPx * 0.42)));
            sf.setBold(false);
            p.setFont(sf);
            p.setPen(subCol);
            QRectF subRect = r;
            subRect.setTop(r.bottom() - r.height() * 0.30);
            subRect.setHeight(r.height() * 0.26);
            p.drawText(subRect, Qt::AlignCenter, sub);
        }
    }

    // ---- floating status line under the silhouette ------------------------
    QString layerText;
    QColor layerColor = m_accent;
    int topLayer = -1;
    for (int l = m_layout.layerCount() - 1; l >= 0; --l) {
        if (m_layers & (1u << l)) { topLayer = l; break; }
    }
    if (topLayer > 0) {
        const LayerInfo *info = nullptr;
        for (const LayerInfo &li : m_layout.layers())
            if (li.id == topLayer) info = &li;
        layerText = QStringLiteral("L%1 %2").arg(topLayer).arg(info ? info->name : QString());
        layerColor = m_accent;
    } else {
        layerText = QStringLiteral("Base");
    }
    if (!m_connected && !m_status.isEmpty()) layerText = m_status;

    QFont sf = font();
    sf.setPixelSize(9);
    sf.setBold(true);
    p.setFont(sf);
    const QFontMetrics fm(sf);
    const qreal textW = fm.horizontalAdvance(layerText);
    const qreal textY = (kPanelMargin + kPanelPad) + b.height() * m_scale + 2;
    const qreal dotX = width() - kPanelMargin - textW - 11;
    p.setBrush(m_connected ? kOk : kErr);
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(dotX, textY + kStatusH / 2.0), 2.5, 2.5);
    p.setPen(layerColor);
    p.drawText(QRectF(0, textY, width() - kPanelMargin - 13, kStatusH),
               Qt::AlignRight | Qt::AlignVCenter, layerText);
}
