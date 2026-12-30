#include "settingsdialog.h"

#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>

namespace {

struct ThemeDef {
    const char *name;
    const char *hex;   // swatch color ("rgb" shows animated accent on the HUD)
};

const ThemeDef kThemes[] = {
    {"amber", "#e6b81a"},
    {"cyan", "#38bdf8"},
    {"green", "#4ade80"},
    {"pink", "#f472b6"},
    {"mono", "#c8c8d2"},
    {"rgb", "#a78bfa"},
};

const char *kStyle = R"(
    QDialog {
        background: #14141a;
        border: 1px solid #2e2e3a;
        border-radius: 10px;
    }
    QLabel { color: #e2e2e8; }
    QLabel#dim { color: #8c8c9b; }
    QLabel#value { color: #e6b81a; font-weight: bold; }
    QPushButton {
        background: #282832;
        color: #e2e2e8;
        border: 1px solid #3a3a48;
        border-radius: 6px;
        padding: 4px 10px;
    }
    QPushButton:hover { background: #34343f; }
    QSlider::groove:horizontal {
        height: 4px; background: #2e2e3a; border-radius: 2px;
    }
    QSlider::handle:horizontal {
        width: 14px; height: 14px; margin: -5px 0;
        background: #e6b81a; border-radius: 7px;
    }
    QSlider::sub-page:horizontal { background: #e6b81a; border-radius: 2px; }
)";

} // namespace

SettingsDialog::SettingsDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("split-keyboard-hud-settings"));
    setStyleSheet(QLatin1String(kStyle));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(12);

    auto *title = new QLabel(QStringLiteral("Split Keyboard HUD"), this);
    QFont tf = title->font();
    tf.setBold(true);
    tf.setPointSize(tf.pointSize() + 1);
    title->setFont(tf);
    root->addWidget(title);

    auto *themeLabel = new QLabel(QStringLiteral("Theme"), this);
    themeLabel->setObjectName(QStringLiteral("dim"));
    root->addWidget(themeLabel);

    auto *themeRow = new QHBoxLayout;
    themeRow->setSpacing(6);
    for (const ThemeDef &t : kThemes) {
        auto *btn = new QPushButton(QString::fromLatin1(t.name), this);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setMinimumWidth(58);
        const QString hex = QString::fromLatin1(t.hex);
        btn->setStyleSheet(QStringLiteral(
            "QPushButton { background: %1; color: #14141a; font-weight: bold;"
            " border: 2px solid transparent; }"
            "QPushButton:hover { border-color: #e2e2e8; }").arg(hex));
        connect(btn, &QPushButton::clicked, this,
                [this, name = QString::fromLatin1(t.name)] {
                    selectTheme(name);
                    emit themePicked(name);
                });
        m_themeButtons.append({QString::fromLatin1(t.name), btn});
        themeRow->addWidget(btn);
    }
    root->addLayout(themeRow);

    auto *opacityLabel = new QLabel(QStringLiteral("Panel opacity"), this);
    opacityLabel->setObjectName(QStringLiteral("dim"));
    root->addWidget(opacityLabel);

    auto *opacityRow = new QHBoxLayout;
    m_opacitySlider = new QSlider(Qt::Horizontal, this);
    m_opacitySlider->setRange(40, 100);
    m_opacityValue = new QLabel(this);
    m_opacityValue->setObjectName(QStringLiteral("value"));
    m_opacityValue->setMinimumWidth(34);
    opacityRow->addWidget(m_opacitySlider, 1);
    opacityRow->addWidget(m_opacityValue);
    root->addLayout(opacityRow);
    connect(m_opacitySlider, &QSlider::valueChanged, this,
            [this](int v) { m_opacityValue->setText(QString::number(v)); });
    connect(m_opacitySlider, &QSlider::sliderReleased, this,
            [this] { emit opacityPicked(m_opacitySlider->value()); });

    auto *scaleLabel = new QLabel(QStringLiteral("Key size"), this);
    scaleLabel->setObjectName(QStringLiteral("dim"));
    root->addWidget(scaleLabel);

    auto *scaleRow = new QHBoxLayout;
    m_scaleSlider = new QSlider(Qt::Horizontal, this);
    m_scaleSlider->setRange(16, 40);
    m_scaleValue = new QLabel(this);
    m_scaleValue->setObjectName(QStringLiteral("value"));
    m_scaleValue->setMinimumWidth(34);
    scaleRow->addWidget(m_scaleSlider, 1);
    scaleRow->addWidget(m_scaleValue);
    root->addLayout(scaleRow);
    connect(m_scaleSlider, &QSlider::valueChanged, this,
            [this](int v) { m_scaleValue->setText(QStringLiteral("%1 px").arg(v)); });
    connect(m_scaleSlider, &QSlider::sliderReleased, this,
            [this] { emit scalePicked(m_scaleSlider->value()); });

    auto *regen = new QPushButton(QStringLiteral("Regenerate layout"), this);
    connect(regen, &QPushButton::clicked, this, &SettingsDialog::regenRequested);
    root->addWidget(regen);

    adjustSize();
}

void SettingsDialog::applyButtonStyle(QPushButton *btn, bool current) {
    // current theme gets a bright outline; others stay neutral-bordered
    const QString base = btn->property("baseSheet").toString();
    btn->setStyleSheet(base + (current
        ? QStringLiteral("QPushButton { border-color: #ffffff; }")
        : QStringLiteral("")));
}

void SettingsDialog::selectTheme(const QString &name) {
    m_currentTheme = name;
    for (auto &[themeName, btn] : m_themeButtons) {
        if (!btn->property("baseSheet").isValid())
            btn->setProperty("baseSheet", btn->styleSheet());
        applyButtonStyle(btn, themeName == name);
    }
}

void SettingsDialog::setOpacityValue(int value) {
    m_opacitySlider->blockSignals(true);
    m_opacitySlider->setValue(value);
    m_opacitySlider->blockSignals(false);
    m_opacityValue->setText(QString::number(value));
}

void SettingsDialog::setScaleValue(int value) {
    m_scaleSlider->blockSignals(true);
    m_scaleSlider->setValue(value);
    m_scaleSlider->blockSignals(false);
    m_scaleValue->setText(QStringLiteral("%1 px").arg(value));
}
