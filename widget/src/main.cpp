#include "hidreader.h"
#include "keyboardview.h"
#include "layoutmodel.h"
#include "settingsdialog.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QProcess>
#include <QRandomGenerator>
#include <QScreen>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>

#ifndef SPLIT_KB_LAYOUT_PATH
#define SPLIT_KB_LAYOUT_PATH "layout/layout.json"
#endif

namespace {

quint64 bitForKey(const KeyCap &k) { return 1ULL << (k.row * 6 + k.col); }

// true when the user explicitly passed an option (defaults don't count)
bool argPassed(const QStringList &args, const QString &longOpt,
               const QString &shortOpt = {}) {
    for (const QString &a : args)
        if (a == longOpt || a.startsWith(longOpt + QLatin1Char('=')) ||
            (!shortOpt.isEmpty() &&
             (a == shortOpt || a.startsWith(shortOpt + QLatin1Char('=')))))
            return true;
    return false;
}

// ~/.config/split-keyboard-hud/config.json — read-only, all keys optional
QString hudConfigPath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
           QStringLiteral("/split-keyboard-hud/config.json");
}

QJsonObject hudConfig() {
    QFile f(hudConfigPath());
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

// merge one key into config.json (preserves unknown keys)
void saveHudSetting(const QString &key, const QJsonValue &val) {
    QJsonObject cfg = hudConfig();
    cfg[key] = val;
    QFile f(hudConfigPath());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
    f.write(QJsonDocument(cfg).toJson(QJsonDocument::Indented));
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("split-keyboard-hud"));
    QApplication::setApplicationDisplayName(QStringLiteral("Split Keyboard HUD"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Always-on-top split keyboard HUD"));
    parser.addHelpOption();
    parser.addOption(QCommandLineOption(
        {QStringLiteral("l"), QStringLiteral("layout")},
        QStringLiteral("path to layout.json"), QStringLiteral("path"),
        QStringLiteral(SPLIT_KB_LAYOUT_PATH)));
    parser.addOption(QCommandLineOption(
        {QStringLiteral("s"), QStringLiteral("scale")},
        QStringLiteral("pixels per key unit"), QStringLiteral("px"), QStringLiteral("26")));
    parser.addOption(QCommandLineOption(
        {QStringLiteral("m"), QStringLiteral("margin")},
        QStringLiteral("screen margin"), QStringLiteral("px"), QStringLiteral("18")));
    parser.addOption(QCommandLineOption(
        QStringLiteral("theme"),
        QStringLiteral("accent theme (amber|cyan|green|pink|mono|rgb)"),
        QStringLiteral("name"), QStringLiteral("amber")));
    parser.addOption(QCommandLineOption(
        QStringLiteral("opacity"),
        QStringLiteral("panel opacity percent"), QStringLiteral("pct"), QStringLiteral("80")));
    parser.addOption(QCommandLineOption(
        QStringLiteral("vid"),
        QStringLiteral("keyboard USB VID (hex)"), QStringLiteral("hex"), QStringLiteral("feed")));
    parser.addOption(QCommandLineOption(
        QStringLiteral("pid"),
        QStringLiteral("keyboard USB PID (hex)"), QStringLiteral("hex"), QStringLiteral("0000")));
    parser.addOption(QCommandLineOption(
        QStringLiteral("demo"),
        QStringLiteral("run synthetic demo input (no hardware needed)")));
    parser.addOption(QCommandLineOption(
        QStringLiteral("interactive"),
        QStringLiteral("accept mouse input (default: click-through)")));
    parser.addOption(QCommandLineOption(
        QStringLiteral("no-click-through"),
        QStringLiteral("deprecated alias of --interactive")));
    parser.addOption(QCommandLineOption(
        QStringLiteral("no-watch"),
        QStringLiteral("disable layout auto-regeneration on source changes")));
    parser.addOption(QCommandLineOption(
        QStringLiteral("settings"),
        QStringLiteral("open the settings dialog (live preview)")));
    parser.process(app);

    // Single instance: a second launch forwards its intent over IPC and exits.
    // A stale socket file (killed instance) is cleaned and retried once.
    const QString ipcName = QStringLiteral("split-keyboard-hud");
    QLocalServer ipc;
    bool primary = ipc.listen(ipcName);
    if (!primary) {
        QLocalSocket probe;
        probe.connectToServer(ipcName);
        const bool alive = probe.waitForConnected(300);
        probe.disconnectFromServer();
        if (alive) {
            QLocalSocket sock;
            sock.connectToServer(ipcName);
            if (sock.waitForConnected(400)) {
                sock.write(parser.isSet(QStringLiteral("settings"))
                               ? "settings\n" : "ping\n");
                sock.flush();
                sock.waitForBytesWritten(300);
            }
            return 0;
        }
        QLocalServer::removeServer(ipcName);
        primary = ipc.listen(ipcName);
    }

    const QString layoutPath = parser.value(QStringLiteral("layout"));
    LayoutModel model;
    QString err;
    if (!model.load(layoutPath, &err)) {
        qWarning() << "layout load failed:" << err;
        return 1;
    }

    // config.json < explicit CLI flags
    const QJsonObject cfg = hudConfig();
    const QStringList args = app.arguments();
    qreal scale = cfg.value(QStringLiteral("scale")).toDouble(26);
    if (argPassed(args, QStringLiteral("--scale"), QStringLiteral("-s")))
        scale = parser.value(QStringLiteral("scale")).toDouble();
    int margin = cfg.value(QStringLiteral("margin")).toInt(18);
    if (argPassed(args, QStringLiteral("--margin"), QStringLiteral("-m")))
        margin = parser.value(QStringLiteral("margin")).toInt();
    QString theme = cfg.value(QStringLiteral("theme")).toString(QStringLiteral("amber"));
    if (argPassed(args, QStringLiteral("--theme")))
        theme = parser.value(QStringLiteral("theme"));
    int opacity = cfg.value(QStringLiteral("opacity")).toInt(80);
    if (argPassed(args, QStringLiteral("--opacity")))
        opacity = parser.value(QStringLiteral("opacity")).toInt();
    const bool interactive =
        cfg.value(QStringLiteral("interactive")).toBool(false) ||
        parser.isSet(QStringLiteral("interactive")) ||
        parser.isSet(QStringLiteral("no-click-through"));
    const bool watch = cfg.value(QStringLiteral("watch")).toBool(true) &&
                       !parser.isSet(QStringLiteral("no-watch"));

    KeyboardView view(model);
    if (scale > 0) view.setUnitScale(scale);
    view.setTheme(theme);
    view.setPanelOpacity(opacity);
    view.setFixedSize(view.sizeHint());
    view.setWindowTitle(QStringLiteral("split-keyboard-hud"));
    view.setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                        Qt::Tool | Qt::WindowDoesNotAcceptFocus);
    if (!interactive) view.setAttribute(Qt::WA_TransparentForMouseEvents);

    const QScreen *screen = QGuiApplication::primaryScreen();
    const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);
    auto placeView = [&]() {
        view.move(avail.right() - view.width() - margin,
                  avail.bottom() - view.height() - margin);
    };
    view.show();
    placeView();

    // Regenerate layout.json when its sources (.vil / vial.json) change.
    QTimer *regenDebounce = nullptr;
    if (watch && !model.srcVil().isEmpty() && !model.srcGeom().isEmpty()) {
        const QString genPath = QDir::cleanPath(
            QFileInfo(layoutPath).dir().filePath(
                QStringLiteral("../tools/generate_layout.py")));
        auto *watcher = new QFileSystemWatcher(
            {model.srcVil(), model.srcGeom()}, &app);
        auto *debounce = new QTimer(&app);
        debounce->setSingleShot(true);
        debounce->setInterval(400);
        regenDebounce = debounce;
        bool regenRunning = false;

        QObject::connect(watcher, &QFileSystemWatcher::fileChanged, debounce,
                         [watcher, debounce](const QString &path) {
                             // editors may save via rename, which drops the watch
                             if (QFile::exists(path) && !watcher->files().contains(path))
                                 watcher->addPath(path);
                             debounce->start();
                         });
        QObject::connect(debounce, &QTimer::timeout, &app, [&]() {
            if (regenRunning) return;
            regenRunning = true;
            auto *proc = new QProcess(&app);
            QObject::connect(
                proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                &app, [&, proc](int exitCode, QProcess::ExitStatus) {
                    regenRunning = false;
                    if (exitCode == 0 && model.load(layoutPath)) {
                        view.reload();
                        view.setStatusText(QStringLiteral("layout updated"));
                    } else {
                        view.setStatusText(QStringLiteral("layout regen failed"));
                    }
                    proc->deleteLater();
                });
            proc->start(QStringLiteral("python3"),
                        {genPath,
                         QStringLiteral("--vil"), model.srcVil(),
                         QStringLiteral("--geometry"), model.srcGeom(),
                         QStringLiteral("--output"), layoutPath});
        });
    }

    // ---- settings dialog + IPC -------------------------------------------
    SettingsDialog *dlg = nullptr;
    auto applyTheme = [&](const QString &name) {
        view.setTheme(name);
        theme = name;
        saveHudSetting(QStringLiteral("theme"), name);
        if (dlg) dlg->selectTheme(name);
    };
    auto applyOpacity = [&](int v) {
        view.setPanelOpacity(v);
        opacity = v;
        saveHudSetting(QStringLiteral("opacity"), v);
        if (dlg) dlg->setOpacityValue(v);
    };
    auto applyScale = [&](int v) {
        view.setUnitScale(qreal(v));
        view.setFixedSize(view.sizeHint());
        placeView();
        scale = qreal(v);
        saveHudSetting(QStringLiteral("scale"), v);
        if (dlg) dlg->setScaleValue(v);
    };
    auto ensureDialog = [&]() -> SettingsDialog * {
        if (!dlg) {
            dlg = new SettingsDialog(nullptr);
            dlg->selectTheme(theme);
            dlg->setOpacityValue(opacity);
            dlg->setScaleValue(qRound(scale));
            const QSize hint = dlg->sizeHint();
            dlg->move(avail.center().x() - hint.width() / 2,
                      avail.center().y() - hint.height() / 2);
            QObject::connect(dlg, &SettingsDialog::themePicked, &app, applyTheme);
            QObject::connect(dlg, &SettingsDialog::opacityPicked, &app, applyOpacity);
            QObject::connect(dlg, &SettingsDialog::scalePicked, &app, applyScale);
            QObject::connect(dlg, &SettingsDialog::regenRequested, &app, [&]() {
                if (regenDebounce) regenDebounce->start();
                dlg->setStatusTip(QStringLiteral("regenerating…"));
            });
        }
        return dlg;
    };

    QObject::connect(&ipc, &QLocalServer::newConnection, &app, [&]() {
        while (auto *sock = ipc.nextPendingConnection()) {
            QObject::connect(sock, &QLocalSocket::readyRead, &app,
                             [&, sock]() {
                const QString line =
                    QString::fromUtf8(sock->readLine()).trimmed();
                const QStringList parts = line.split(QLatin1Char(' '));
                const QString cmd = parts.value(0);
                if (cmd == QLatin1String("settings")) {
                    auto *d = ensureDialog();
                    d->show();
                    d->raise();
                    d->activateWindow();
                } else if (cmd == QLatin1String("theme") && parts.size() > 1) {
                    applyTheme(parts.at(1));
                } else if (cmd == QLatin1String("opacity") && parts.size() > 1) {
                    applyOpacity(parts.at(1).toInt());
                } else if (cmd == QLatin1String("scale") && parts.size() > 1) {
                    applyScale(parts.at(1).toInt());
                } else if (cmd == QLatin1String("regen") && regenDebounce) {
                    regenDebounce->start();
                }
                sock->deleteLater();
            });
        }
    });

    if (parser.isSet(QStringLiteral("settings"))) {
        auto *d = ensureDialog();
        d->show();
        d->raise();
        d->activateWindow();
    }

    if (parser.isSet(QStringLiteral("demo"))) {
        // Synthetic input: random keypresses + occasional layer holds.
        const auto &keys = model.keys();
        quint64 bits = 0;
        quint16 layers = 1;
        int tick = 0;
        int heldLayer = -1;
        int layerTicks = 0;
        auto *demo = new QTimer(&view);
        QObject::connect(demo, &QTimer::timeout, &view, [&]() {
            ++tick;
            // occasionally switch held layer
            if (heldLayer < 0 && (tick % 90) == 0) {
                heldLayer = 1 + (tick / 90) % (model.layerCount() - 1);
                layerTicks = 70;
                layers = quint16(1u | (1u << heldLayer));
            } else if (heldLayer >= 0 && --layerTicks <= 0) {
                heldLayer = -1;
                layers = 1;
            }
            // press/release a couple of random keys
            if ((tick % 7) == 0 && keys.size() > 0) {
                const KeyCap &k = keys.at(QRandomGenerator::global()->bounded(keys.size()));
                bits ^= bitForKey(k);
            }
            if ((tick % 53) == 0) bits = 0;
            view.setKeyboardState(layers, bits);
        });
        demo->start(50);
        qInfo() << "demo mode: no hardware required";
    } else {
        auto *reader = new HidReader;
        reader->setVidPid(parser.value(QStringLiteral("vid")).toUShort(nullptr, 16),
                          parser.value(QStringLiteral("pid")).toUShort(nullptr, 16));
        auto *thread = new QThread(&app);
        reader->moveToThread(thread);

        QObject::connect(reader, &HidReader::report, &view,
                         [&view](quint8, quint16 l, quint64 b) { view.setKeyboardState(l, b); },
                         Qt::QueuedConnection);
        QObject::connect(reader, &HidReader::status, &view,
                         [&view](const QString &msg, bool ok) {
                             view.setStatusText(msg);
                             view.setConnected(ok);
                         },
                         Qt::QueuedConnection);
        QObject::connect(thread, &QThread::started, reader, [reader] { reader->run(); });
        QObject::connect(&app, &QApplication::aboutToQuit, reader, [reader, thread] {
            reader->requestStop();
            thread->quit();
            thread->wait(500);
        });
        thread->start();
    }

    return app.exec();
}
