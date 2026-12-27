#include "NodePorts.h"

#include <QObject>
#include <QtGlobal>

namespace mv {
namespace {

/// Port ORDER is layout order: inputs run left to right along a node's top edge.
///
/// It is also compositing order -- port 0 is the bottom of the stack -- which is
/// why RenderList walks the inputs in index order rather than by name, and why
/// Merge's `background` port must come first.
const QVector<NodeTypeSpec> &table()
{
    static const QVector<NodeTypeSpec> specs = [] {
        QVector<NodeTypeSpec> t;

        const auto visualIn = [](const QString &name = QStringLiteral("visual"),
                                 const QString &label = QObject::tr("Visual"),
                                 bool required = false) {
            PortSpec p;
            p.name = name;
            p.kind = PortKind::Visual;
            p.accepts = {PortKind::Visual};
            p.stacked = true;
            // Normally optional: a visual input with nothing in it just means this
            // node is the bottom of the chain. The Output is the exception.
            p.required = required;
            p.label = label;
            return p;
        };
        const auto audioIn = [] {
            PortSpec p;
            p.name = QStringLiteral("audio");
            p.kind = PortKind::Audio;
            p.accepts = {PortKind::Audio};
            // An audio edge selects a SOURCE, it does not carry pixels into a
            // composite. Nothing about it belongs in the draw list.
            p.stacked = false;
            // And a node with no audio has nothing to work with at all.
            p.required = true;
            p.label = QObject::tr("Audio");
            return p;
        };

        // The root of the render. Exactly one exists; its visual input is what
        // gets drawn, and walking that input backwards produces the draw order.
        NodeTypeSpec output;
        output.typeId = QStringLiteral("output");
        output.inputs = {visualIn(QStringLiteral("visual"), QObject::tr("Visual"),
                                 /*required=*/true)};
        output.essential = true;
        t.append(output);

        // The PCM itself, as a 1-band analyzer over the full range -- so "one bar
        // = overall volume" falls out of the type system rather than needing a
        // node of its own.
        NodeTypeSpec audio;
        audio.typeId = QStringLiteral("audio");
        audio.hasOutput = true;
        audio.outputKind = PortKind::Audio;
        audio.essential = true;
        t.append(audio);

        // Conditions PCM into bands. Its audio input selects which PCM, so it
        // does NOT read its input's band values -- see Node.h.
        NodeTypeSpec separator;
        separator.typeId = QStringLiteral("separator");
        separator.inputs = {audioIn()};
        separator.hasOutput = true;
        separator.outputKind = PortKind::Audio;
        t.append(separator);

        NodeTypeSpec background;
        background.typeId = QStringLiteral("background");
        background.hasOutput = true;
        background.visual = true;
        t.append(background);

        NodeTypeSpec spectrum;
        spectrum.typeId = QStringLiteral("spectrum");
        spectrum.inputs = {visualIn(), audioIn()};
        spectrum.hasOutput = true;
        spectrum.visual = true;
        t.append(spectrum);

        NodeTypeSpec text;
        text.typeId = QStringLiteral("text");
        text.inputs = {visualIn()};
        text.hasOutput = true;
        text.visual = true;
        t.append(text);

        NodeTypeSpec lyrics;
        lyrics.typeId = QStringLiteral("lyrics");
        lyrics.inputs = {visualIn()};
        lyrics.hasOutput = true;
        lyrics.visual = true;
        t.append(lyrics);

        // In front of whatever it is given, like text: that is where dust is.
        NodeTypeSpec particles;
        particles.typeId = QStringLiteral("particles");
        particles.inputs = {visualIn()};
        particles.hasOutput = true;
        particles.visual = true;
        t.append(particles);

        // A picture from disk. No visual input of its own: stacking one thing
        // over another is what Merge is for, and giving every visual type a
        // pass-through input is what made the graph a chain in the first place.
        NodeTypeSpec image;
        image.typeId = QStringLiteral("image");
        image.hasOutput = true;
        image.visual = true;
        t.append(image);

        // The branch point. `background` is index 0 and therefore ends up
        // furthest back in the draw list, and leftmost on the card's top edge.
        //
        // Neither input is required: a half-wired merge is a pass-through, not a
        // mistake. See the PortSpec::required doc.
        NodeTypeSpec merge;
        merge.typeId = QStringLiteral("merge");
        merge.inputs = {visualIn(QStringLiteral("background"), QObject::tr("Background")),
                        visualIn(QStringLiteral("foreground"), QObject::tr("Foreground"))};
        merge.hasOutput = true;
        t.append(merge);

        // Moves, scales and rotates everything upstream of it as one unit. Draws
        // nothing itself, so `visual` stays false -- see TransformNode.
        NodeTypeSpec transform;
        transform.typeId = QStringLiteral("transform");
        transform.inputs = {visualIn()};
        transform.hasOutput = true;
        t.append(transform);

        // Softens everything upstream of it. Like transform it organises rather
        // than draws, so `visual` stays false -- but unlike transform, the
        // per-layer application is an approximation. See BlurNode.
        NodeTypeSpec blur;
        blur.typeId = QStringLiteral("blur");
        blur.inputs = {visualIn()};
        blur.hasOutput = true;
        t.append(blur);

        // Shows what is upstream of `visual` only where the picture on `mask` is. Not `stacked`:
        // the mask is looked at and never seen. And `required`, unlike any other picture: without
        // it this node does nothing at all.
        NodeTypeSpec mask;
        mask.typeId = QStringLiteral("mask");
        PortSpec stencil;
        stencil.name = QStringLiteral("mask");
        stencil.kind = PortKind::Mask;
        stencil.accepts = {PortKind::Visual};
        stencil.required = true;
        stencil.label = QObject::tr("Mask");
        mask.inputs = {visualIn(), stencil};
        mask.hasOutput = true;
        t.append(mask);

        return t;
    }();
    return specs;
}

} // namespace

const NodeTypeSpec *nodeTypeSpec(const QString &typeId)
{
    for (const NodeTypeSpec &spec : table()) {
        if (spec.typeId == typeId)
            return &spec;
    }
    qWarning("mv: no node type spec for '%s'", qUtf8Printable(typeId));
    return nullptr;
}

const QVector<NodeTypeSpec> &allNodeTypes()
{
    return table();
}

QString portKindName(PortKind kind)
{
    switch (kind) {
    case PortKind::Audio:
        return QStringLiteral("audio");
    case PortKind::Mask:
        return QStringLiteral("mask");
    case PortKind::Visual:
        break;
    }
    return QStringLiteral("visual");
}

PortKind portKindFromName(const QString &name)
{
    if (name == QLatin1String("audio"))
        return PortKind::Audio;
    if (name == QLatin1String("mask"))
        return PortKind::Mask;
    return PortKind::Visual;
}

} // namespace mv
