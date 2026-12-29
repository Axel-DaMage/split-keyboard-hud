#include "layoutmodel.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonParseError>

namespace {
constexpr int kMaxLayers = 16;
}

KeySpec LayoutModel::specFromJson(const QJsonObject &o) {
    KeySpec s;
    s.kind = o.value(QStringLiteral("k")).toString();
    if (s.kind == QLatin1String("key") || s.kind == QLatin1String("raw")) {
        s.label = o.value(QStringLiteral("l")).toString();
    } else if (s.kind == QLatin1String("modtap") || s.kind == QLatin1String("layertap")) {
        s.tap = o.value(QStringLiteral("t")).toString();
        const QJsonArray m = o.value(QStringLiteral("m")).toArray();
        for (const QJsonValue &v : m) s.mods << v.toString();
        s.layer = o.value(QStringLiteral("l")).toInt(-1);
    } else if (s.kind == QLatin1String("td")) {
        const QJsonArray slotArr = o.value(QStringLiteral("slots")).toArray();
        for (const QJsonValue &v : slotArr) s.tdSlots << v.toString();
    } else if (s.kind == QLatin1String("osm")) {
        const QJsonArray m = o.value(QStringLiteral("m")).toArray();
        for (const QJsonValue &v : m) s.mods << v.toString();
    } else if (s.kind == QLatin1String("to")) {
        s.layer = o.value(QStringLiteral("l")).toInt(-1);
    }
    return s;
}

bool LayoutModel::load(const QString &path, QString *error) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("cannot open %1").arg(path);
        return false;
    }
    QJsonParseError pe{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = QStringLiteral("invalid JSON in %1: %2").arg(path, pe.errorString());
        return false;
    }

    const QJsonObject root = doc.object();
    const QJsonObject src = root.value(QStringLiteral("src")).toObject();
    m_srcVil = src.value(QStringLiteral("vil")).toString();
    m_srcGeom = src.value(QStringLiteral("geom")).toString();

    m_layers.clear();
    const QJsonArray layersArr = root.value(QStringLiteral("layers")).toArray();
    for (const QJsonValue &v : layersArr) {
        const QJsonObject lo = v.toObject();
        m_layers.append({lo.value(QStringLiteral("id")).toInt(),
                         lo.value(QStringLiteral("name")).toString()});
    }
    const int nLayers = qMax(m_layers.size(), 1);

    m_keys.clear();
    m_bounds = QRectF();
    const QJsonArray keysArr = root.value(QStringLiteral("keys")).toArray();
    for (const QJsonValue &v : keysArr) {
        const QJsonObject ko = v.toObject();
        KeyCap k;
        k.row = ko.value(QStringLiteral("row")).toInt();
        k.col = ko.value(QStringLiteral("col")).toInt();
        k.rect = QRectF(ko.value(QStringLiteral("x")).toDouble(),
                        ko.value(QStringLiteral("y")).toDouble(),
                        ko.value(QStringLiteral("w")).toDouble(1.0),
                        ko.value(QStringLiteral("h")).toDouble(1.0));
        k.anchor = ko.value(QStringLiteral("anchor")).toString();
        k.layers.fill(KeySpec{}, nLayers);
        const QJsonArray specs = ko.value(QStringLiteral("layers")).toArray();
        for (int i = 0; i < specs.size() && i < nLayers; ++i)
            k.layers[i] = specFromJson(specs[i].toObject());
        if (m_keys.isEmpty())
            m_bounds = k.rect;
        else
            m_bounds = m_bounds.united(k.rect);
        m_keys.append(k);
    }
    return !m_keys.isEmpty();
}

bool LayoutModel::effectiveSpec(const KeyCap &key, quint16 activeLayers, KeySpec *out) const {
    // Default layer (bit 0) is always considered active.
    quint16 candidates = activeLayers | 0x1;
    for (int l = kMaxLayers - 1; l >= 0; --l) {
        if (!(candidates & (1u << l))) continue;
        if (l >= key.layers.size()) continue;
        const KeySpec &s = key.layers[l];
        if (s.kind == QLatin1String("trns")) continue;
        if (s.kind == QLatin1String("none") || s.kind == QLatin1String("absent")) {
            *out = KeySpec{};
            out->kind = QStringLiteral("none");
            return false;
        }
        *out = s;
        return true;
    }
    *out = KeySpec{};
    out->kind = QStringLiteral("none");
    return false;
}
