// pandaX: macro data and JSON storage. See macro.h.
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>

#include "macro.h"

namespace {
const char *kindName(MacroEvent::Kind k)
{
    switch (k) {
    case MacroEvent::Kind::Mouse: return "mouse";
    case MacroEvent::Kind::Wheel: return "wheel";
    case MacroEvent::Kind::Key: return "key";
    case MacroEvent::Kind::Action: return "action";
    case MacroEvent::Kind::Text: return "text";
    }
    return "mouse";
}

MacroEvent::Kind kindFrom(const QString &s)
{
    if (s == "wheel") return MacroEvent::Kind::Wheel;
    if (s == "key") return MacroEvent::Kind::Key;
    if (s == "action") return MacroEvent::Kind::Action;
    if (s == "text") return MacroEvent::Kind::Text;
    return MacroEvent::Kind::Mouse;
}
} // namespace

QJsonObject MacroEvent::toJson() const
{
    QJsonObject o;
    o["t"] = static_cast<double>(t);
    o["k"] = kindName(kind);
    switch (kind) {
    case Kind::Mouse:
        o["type"] = qtType;
        o["x"] = x;
        o["y"] = y;
        o["button"] = button;
        o["buttons"] = buttons;
        o["mods"] = modifiers;
        break;
    case Kind::Wheel:
        o["x"] = x;
        o["y"] = y;
        o["dx"] = angleDelta.x();
        o["dy"] = angleDelta.y();
        o["mods"] = modifiers;
        break;
    case Kind::Key:
        o["type"] = qtType;
        o["key"] = key;
        o["mods"] = modifiers;
        o["text"] = text;
        o["rep"] = autoRepeat;
        break;
    case Kind::Action:
    case Kind::Text:
        o["text"] = text;
        break;
    }
    return o;
}

MacroEvent MacroEvent::fromJson(const QJsonObject &o)
{
    MacroEvent e;
    e.t = static_cast<qint64>(o["t"].toDouble());
    e.kind = kindFrom(o["k"].toString());
    e.qtType = o["type"].toInt();
    e.x = o["x"].toDouble();
    e.y = o["y"].toDouble();
    e.button = o["button"].toInt();
    e.buttons = o["buttons"].toInt();
    e.modifiers = o["mods"].toInt();
    e.key = o["key"].toInt();
    e.autoRepeat = o["rep"].toBool();
    e.angleDelta = QPoint(o["dx"].toInt(), o["dy"].toInt());
    e.text = o["text"].toString();
    return e;
}

bool MacroEvent::operator==(const MacroEvent &o) const
{
    return t == o.t && kind == o.kind && qtType == o.qtType && qFuzzyCompare(1 + x, 1 + o.x)
        && qFuzzyCompare(1 + y, 1 + o.y) && button == o.button && buttons == o.buttons && modifiers == o.modifiers
        && key == o.key && autoRepeat == o.autoRepeat && angleDelta == o.angleDelta && text == o.text;
}

QByteArray Macro::toJson() const
{
    QJsonArray arr;
    for (const MacroEvent &e : events) {
        arr.append(e.toJson());
    }
    QJsonObject root;
    root["format"] = "pandax-macro";
    root["version"] = 1;
    root["name"] = name;
    root["events"] = arr;
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

bool Macro::fromJson(const QByteArray &data, Macro *out, QString *error)
{
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = pe.errorString();
        return false;
    }
    const QJsonObject root = doc.object();
    if (root["format"].toString() != "pandax-macro") {
        if (error) *error = QStringLiteral("not a pandaX macro");
        return false;
    }
    Macro m;
    m.name = root["name"].toString();
    for (const QJsonValue &v : root["events"].toArray()) {
        m.events.append(MacroEvent::fromJson(v.toObject()));
    }
    *out = m;
    return true;
}

QString Macro::fileNameFor(const QString &name)
{
    QString safe = name.trimmed();
    safe.replace(QRegularExpression(R"([\\/:*?"<>|])"), "_");
    if (safe.isEmpty()) {
        safe = "makro";
    }
    return safe + ".json";
}

bool Macro::save(const QString &dir, QString *error) const
{
    QDir().mkpath(dir);
    QSaveFile f(QDir(dir).filePath(fileNameFor(name)));
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    f.write(toJson());
    if (!f.commit()) {
        if (error) *error = f.errorString();
        return false;
    }
    return true;
}

bool Macro::load(const QString &file, Macro *out, QString *error)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    return fromJson(f.readAll(), out, error);
}

QStringList Macro::listNames(const QString &dir)
{
    QStringList names;
    const QFileInfoList files = QDir(dir).entryInfoList({"*.json"}, QDir::Files, QDir::Name);
    for (const QFileInfo &fi : files) {
        Macro m;
        if (load(fi.absoluteFilePath(), &m) && !m.name.isEmpty()) {
            names << m.name;
        }
    }
    return names;
}

bool Macro::remove(const QString &dir, const QString &name)
{
    return QFile::remove(QDir(dir).filePath(fileNameFor(name)));
}
