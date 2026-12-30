#pragma once

#include <QDialog>
#include <QHash>
#include <QString>
#include <QVector>

class QLabel;
class QPushButton;
class QSlider;

// Compact settings window for the HUD. Theme clicks apply live to the
// keyboard view (real preview) and are persisted to config.json by main.
class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget *parent = nullptr);

    void selectTheme(const QString &name);
    void setOpacityValue(int value);
    void setScaleValue(int value);

signals:
    void themePicked(const QString &name);
    void opacityPicked(int value);
    void scalePicked(int value);
    void regenRequested();

private:
    void applyButtonStyle(QPushButton *btn, bool current);

    QVector<QPair<QString, QPushButton *>> m_themeButtons;
    QSlider *m_opacitySlider = nullptr;
    QSlider *m_scaleSlider = nullptr;
    QLabel *m_opacityValue = nullptr;
    QLabel *m_scaleValue = nullptr;
    QString m_currentTheme;
};
