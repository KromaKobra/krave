#include "SystemFonts.h"

#include <QFontDatabase>
#include <QFontInfo>
#include <QGuiApplication>

#include <set>

namespace mv {
namespace {

QVariantMap option(const QString &text, const QVariant &value)
{
    return {{QStringLiteral("text"), text}, {QStringLiteral("value"), value}};
}

} // namespace

SystemFonts::SystemFonts(QObject *parent)
    : QObject(parent)
{
    connect(qGuiApp, &QGuiApplication::fontDatabaseChanged, this, [this] {
        m_families.clear();
        Q_EMIT changed();
    });
}

const QVariantList &SystemFonts::families() const
{
    if (!m_families.isEmpty())
        return m_families;

    m_families.append(option(tr("System font"), QString()));
    const QStringList names = QFontDatabase::families();
    for (const QString &name : names) {
        // One that comes in fixed sizes is a small picture of each letter, and at the size of
        // a 4K video those are steps.
        if (QFontDatabase::isPrivateFamily(name) || !QFontDatabase::isSmoothlyScalable(name))
            continue;
        QVariantMap font = option(name, name);
        if (QFontDatabase::writingSystems(name).contains(QFontDatabase::Latin))
            font.insert(QStringLiteral("font"), name);
        m_families.append(font);
    }
    return m_families;
}

bool SystemFonts::has(const QString &family) const
{
    // Not QFontDatabase::hasFamily(), which says no to a font that two makers have made. Those
    // are listed as "Name [maker]".
    return family.isEmpty() || QFontDatabase::families().contains(family, Qt::CaseInsensitive);
}

QVariantList SystemFonts::weights(const QString &family) const
{
    // Of the font that is drawn, because "Sans Serif" is only another name for some font, and
    // has no weights of its own.
    const QString drawn = drawnFor(family);
    std::set<int> found{QFont::Bold};
    const QStringList styles = QFontDatabase::styles(drawn);
    for (const QString &style : styles)
        found.insert(QFontDatabase::weight(drawn, style));
    found.erase(-1); // what Qt says of a style it cannot find

    QVariantList options;
    for (const int weight : found)
        options.append(option(weightName(weight), weight));
    return options;
}

QString SystemFonts::weightName(int weight) const
{
    switch (weight) {
    case 100: return tr("Thin");
    case 200: return tr("Extra light");
    case 300: return tr("Light");
    case 400: return tr("Regular");
    case 500: return tr("Medium");
    case 600: return tr("Semibold");
    case 700: return tr("Bold");
    case 800: return tr("Extra bold");
    case 900: return tr("Black");
    default: return tr("Weight %1").arg(weight);
    }
}

QString SystemFonts::drawnFor(const QString &family) const
{
    return QFontInfo(family.isEmpty() ? QGuiApplication::font() : QFont(family)).family();
}

} // namespace mv
