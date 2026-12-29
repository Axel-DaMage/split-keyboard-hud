#include "hidreader.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QVector>

#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

namespace {
constexpr quint8  kMagic0 = 0xA5;
constexpr quint8  kMagic1 = 0x5A;
constexpr int     kReportSize = 32;
constexpr int     kPollTimeoutMs = 200;
constexpr int     kRescanIntervalMs = 2000;

// usage page 0xFF60 encoded as HID global item: tag 0x06 + LE16 value
const QByteArray kRawUsagePage = QByteArray::fromHex("0660ff");
} // namespace

HidReader::HidReader(QObject *parent) : QObject(parent) {}

HidReader::~HidReader() { requestStop(); }

void HidReader::requestStop() {
    QMutexLocker lk(&m_stopMutex);
    m_stop = true;
}

bool HidReader::isRawInterface(const QString &hidrawName) const {
    // /sys/class/hidraw/hidrawN -> device/report_descriptor
    const QString sys = QStringLiteral("/sys/class/hidraw/%1/device/report_descriptor")
                            .arg(QFileInfo(hidrawName).fileName());
    QFile f(sys);
    if (!f.open(QIODevice::ReadOnly)) return false;
    return f.readAll().contains(kRawUsagePage);
}

QVector<HidReader::Candidate> HidReader::discover() const {
    QVector<Candidate> out;
    const QDir sysDir(QStringLiteral("/sys/class/hidraw"));
    const QString vidHex = QStringLiteral("%1").arg(m_vid, 4, 16, QLatin1Char('0')).toUpper();
    const QString pidHex = QStringLiteral("%1").arg(m_pid, 4, 16, QLatin1Char('0')).toUpper();
    const QString idToken = vidHex + QLatin1Char(':') + pidHex;

    for (const QFileInfo &d : sysDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile uevent(d.absoluteFilePath() + QStringLiteral("/device/uevent"));
        if (!uevent.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
        const QString text = QString::fromUtf8(uevent.readAll());
        if (!text.contains(idToken)) continue;

        const QString node = QStringLiteral("/dev/%1").arg(d.fileName());
        Candidate c;
        c.node = node;
        c.raw = isRawInterface(node);
        out.append(c);
    }
    return out;
}

// Ask the firmware to report its current state immediately. The viz keymap
// answers {0xA5,0x5A} polls with a full state report (see raw_hid_receive).
static void sendPoll(int fd) {
    const uint8_t poll[32] = {kMagic0, kMagic1};
    (void)!write(fd, poll, sizeof(poll));
}

static bool parseReport(const QByteArray &buf, quint8 *seq, quint16 *layers, quint64 *keyBits) {
    // Locate magic at offset 0 or 1 (report-ID prefix tolerance).
    for (int off = 0; off <= 1; ++off) {
        if (buf.size() < off + 13) continue;
        const uchar *b = reinterpret_cast<const uchar *>(buf.constData()) + off;
        if (b[0] != kMagic0 || b[1] != kMagic1) continue;
        *seq = b[2];
        *layers = static_cast<quint16>(b[3] | (b[4] << 8));
        quint64 bits = 0;
        for (int i = 0; i < 8; ++i) bits |= static_cast<quint64>(b[5 + i]) << (8 * i);
        *keyBits = bits;
        return true;
    }
    return false;
}

void HidReader::run() {
    QVector<Candidate> cands = discover();
    // Prefer the raw-HID interface; fall back to all matching nodes.
    QVector<Candidate> rawOnly;
    for (const Candidate &c : cands) if (c.raw) rawOnly.append(c);
    if (!rawOnly.isEmpty()) cands = rawOnly;

    if (cands.isEmpty()) {
        emit status(QStringLiteral("keyboard not found"), false);
    } else {
        emit status(QStringLiteral("found %1 hidraw node(s)").arg(cands.size()), true);
    }

    for (Candidate &c : cands) {
        c.fd = open(c.node.toUtf8().constData(), O_RDWR | O_NONBLOCK);
        if (c.fd < 0) {
            emit status(QStringLiteral("cannot open %1: %2").arg(c.node, QString::fromUtf8(strerror(errno))), false);
        } else if (c.raw) {
            sendPoll(c.fd);
        }
    }

    qint64 lastRescan = QDateTime::currentMSecsSinceEpoch();
    QByteArray buf(64, 0);

    for (;;) {
        {
            QMutexLocker lk(&m_stopMutex);
            if (m_stop) break;
        }

        // poll all open fds
        QVector<pollfd> pfds;
        QVector<int> fdToCand;
        for (int i = 0; i < cands.size(); ++i) {
            if (cands[i].fd >= 0) {
                pollfd p{cands[i].fd, POLLIN, 0};
                pfds.append(p);
                fdToCand.append(i);
            }
        }

        bool anyOpen = false;
        if (!pfds.isEmpty()) {
            const int rc = poll(pfds.data(), pfds.size(), kPollTimeoutMs);
            if (rc > 0) {
                for (int i = 0; i < pfds.size(); ++i) {
                    if (!(pfds[i].revents & (POLLIN | POLLHUP | POLLERR))) continue;
                    const int idx = fdToCand[i];
                    const ssize_t n = read(cands[idx].fd, buf.data(), buf.size());
                    if (n <= 0) {
                        // device gone or error -> drop fd
                        close(cands[idx].fd);
                        cands[idx].fd = -1;
                        continue;
                    }
                    quint8 seq; quint16 layers; quint64 bits;
                    if (parseReport(QByteArray(buf.constData(), int(n)), &seq, &layers, &bits)) {
                        emit report(seq, layers, bits);
                    }
                }
            }
        }
        for (const Candidate &c : cands) if (c.fd >= 0) anyOpen = true;

        if (!anyOpen) {
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            if (now - lastRescan > kRescanIntervalMs) {
                lastRescan = now;
                for (Candidate &c : cands) if (c.fd >= 0) { close(c.fd); c.fd = -1; }
                cands = discover();
                QVector<Candidate> rawOnly;
                for (const Candidate &c : cands) if (c.raw) rawOnly.append(c);
                if (!rawOnly.isEmpty()) cands = rawOnly;
                for (Candidate &c : cands) {
                    c.fd = open(c.node.toUtf8().constData(), O_RDWR | O_NONBLOCK);
                    if (c.fd >= 0 && c.raw) sendPoll(c.fd);
                }
                emit status(cands.isEmpty()
                                ? QStringLiteral("keyboard not found")
                                : QStringLiteral("found %1 hidraw node(s)").arg(cands.size()),
                            !cands.isEmpty());
            }
        }
    }

    for (Candidate &c : cands) if (c.fd >= 0) close(c.fd);
}
