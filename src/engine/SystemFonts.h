#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

namespace mv {

/// The fonts of this computer, as the inspector offers them.
///
/// Everything but drawnFor() is answered from what the system's font list says about each
/// font, and opens no font file. There can be hundreds.
///
/// A project holds the NAME of a font and nothing else. The one name that means something on
/// every computer is the empty one, "whatever font the desktop uses", and it is what a new node
/// has. Qt draws an empty family in whichever font it finds first, so the canvas has to put the
/// desktop's in for it: see TextLayerView.
class SystemFonts : public QObject
{
    Q_OBJECT

    /// [{ text, value, font }], for a ComboBox: the system font first, then every other by
    /// name. `font` is what to draw the name in, and is not there for one that has no letters
    /// to write it with, like a font of symbols.
    Q_PROPERTY(QVariantList families READ families NOTIFY changed)

public:
    explicit SystemFonts(QObject *parent = nullptr);

    const QVariantList &families() const;

    Q_INVOKABLE bool has(const QString &family) const;

    /// [{ text, value }], from light to heavy. Bold is always among them: where a font has
    /// none, Qt draws the heaviest there is a little thicker.
    Q_INVOKABLE QVariantList weights(const QString &family) const;
    Q_INVOKABLE QString weightName(int weight) const;

    /// The font that text asking for `family` is really drawn in.
    Q_INVOKABLE QString drawnFor(const QString &family) const;

Q_SIGNALS:
    /// A font was installed or removed.
    void changed();

private:
    mutable QVariantList m_families; ///< empty until somebody asks
};

} // namespace mv
