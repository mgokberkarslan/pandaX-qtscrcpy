// pandaX: macro data (recorded input) and JSON storage. Positions are stored
// as fractions (0..1) of the tile so a macro replays proportionally on phones
// with other resolutions. No device or UI dependency (unit tested).
// New file (not part of upstream QtScrcpy).
#ifndef PANDAX_MACRO_H
#define PANDAX_MACRO_H

#include <QJsonObject>
#include <QList>
#include <QPoint>
#include <QString>
#include <QStringList>

struct MacroEvent {
    enum class Kind { Mouse, Wheel, Key, Action, Text };

    qint64 t = 0;          // ms since recording start
    Kind kind = Kind::Mouse;
    int qtType = 0;        // QEvent::Type for Mouse / Key
    double x = 0, y = 0;   // 0..1 for Mouse / Wheel
    int button = 0;        // Qt::MouseButton
    int buttons = 0;       // Qt::MouseButtons
    int modifiers = 0;     // Qt::KeyboardModifiers
    int key = 0;           // Qt::Key
    bool autoRepeat = false;
    QPoint angleDelta;     // Wheel
    QString text;          // Key text, Text payload or Action name

    QJsonObject toJson() const;
    static MacroEvent fromJson(const QJsonObject &o);
    bool operator==(const MacroEvent &o) const;
};

struct Macro {
    QString name;
    QList<MacroEvent> events;

    qint64 durationMs() const { return events.isEmpty() ? 0 : events.last().t; }

    QByteArray toJson() const;
    static bool fromJson(const QByteArray &data, Macro *out, QString *error = nullptr);

    // Files are <dir>/<sanitized name>.json
    static QString fileNameFor(const QString &name);
    bool save(const QString &dir, QString *error = nullptr) const;
    static bool load(const QString &file, Macro *out, QString *error = nullptr);
    static QStringList listNames(const QString &dir);
    static bool remove(const QString &dir, const QString &name);
};

#endif // PANDAX_MACRO_H
