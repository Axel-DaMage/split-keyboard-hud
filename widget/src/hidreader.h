#pragma once

#include <QHash>
#include <QMutex>
#include <QObject>
#include <QThread>

// Reads raw-HID key-state reports from the keyboard's vendor interface
// (usage page 0xFF60) via /dev/hidraw on Linux.
//
// Report layout (32 bytes, see firmware/keymaps/viz/keymap.c):
//   [0]    magic 0xA5
//   [1]    magic 0x5A
//   [2]    sequence counter
//   [3..4] layer_state bitmask, little-endian
//   [5..12] pressed-key bitmap, bit (row*MATRIX_COLS + col)
class HidReader : public QObject {
    Q_OBJECT

public:
    explicit HidReader(QObject *parent = nullptr);
    ~HidReader() override;

    // vid/pid of the keyboard usb device (Silakka54: FEED:0000).
    void setVidPid(quint16 vid, quint16 pid) { m_vid = vid; m_pid = pid; }

    // Blocking scan+read loop; runs inside a QThread via start().
    // Emits report() for every valid viz report and status() on connect/loss.
    void run();

    // Call from any thread to stop the loop.
    void requestStop();

signals:
    void report(quint8 seq, quint16 layers, quint64 keyBits);
    void status(const QString &message, bool connected);

private:
    struct Candidate {
        QString node;   // /dev/hidrawN
        int fd = -1;
        bool raw;       // report descriptor contains usage page 0xFF60
    };

    QVector<Candidate> discover() const;
    bool isRawInterface(const QString &hidrawName) const;

    quint16 m_vid = 0xFEED;
    quint16 m_pid = 0x0000;
    QMutex m_stopMutex;
    bool m_stop = false;
};
