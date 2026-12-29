#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QVector>

// Display spec for one key on one layer, as emitted by tools/generate_layout.py.
// kind: "key" | "modtap" | "layertap" | "td" | "osm" | "to" | "trns" | "none" | "absent" | "raw"
struct KeySpec {
    QString kind;
    QString label;                 // "key": main label
    QString tap;                   // "modtap"/"layertap"/"td": tap label
    QStringList mods;              // "modtap"/"osm": hold/one-shot modifiers
    QStringList tdSlots;             // "td": up to 4 tap-dance slots
    int layer = -1;                // "layertap"/"to": target layer
};

struct KeyCap {
    int row = 0, col = 0;          // matrix position (firmware bitmap index)
    QRectF rect;                   // in keyboard units
    QString anchor;                // "f"/"j" home-row anchor tint, empty otherwise
    QVector<KeySpec> layers;       // indexed by layer id
};

struct LayerInfo {
    int id = 0;
    QString name;
};

class LayoutModel {
public:
    bool load(const QString &path, QString *error = nullptr);

    const QVector<KeyCap> &keys() const { return m_keys; }
    const QVector<LayerInfo> &layers() const { return m_layers; }
    QRectF bounds() const { return m_bounds; }
    int layerCount() const { return m_layers.size(); }
    QString srcVil() const { return m_srcVil; }
    QString srcGeom() const { return m_srcGeom; }

    // Resolve the effective spec for `key` given the active-layer bitmask.
    // Scans active layers from highest to lowest; first non-TRNS spec wins.
    // Returns false when the key is empty/absent on every active layer.
    bool effectiveSpec(const KeyCap &key, quint16 activeLayers, KeySpec *out) const;

private:
    static KeySpec specFromJson(const QJsonObject &o);

    QVector<KeyCap> m_keys;
    QVector<LayerInfo> m_layers;
    QRectF m_bounds;
    QString m_srcVil;
    QString m_srcGeom;
};
