# ADR-0034 — A mask cuts each layer with a picture of its own

**Status:** Accepted · **Source:** `src/document/Node.h` (`MaskNode`), `src/document/RenderList.h`, `src/document/NodeGraph.cpp` (`rebuildLists`), `gui/canvas/EffectChain.qml`, `gui/canvas/shaders/mask.frag` · **Pinned by:** `whatAMaskCutsWithIsNotDrawn`, `aMaskKnowsWhichTransformsItIsUnder`, `aMaskCanBeCutOutByAMask`, `aMaskShowsWhatIsBehindIt`, `aMaskStandsStillWhileThePictureMoves`, `aMaskIsDrawnAsAnyPictureIs`, `aMaskedLayerStillBlends`, `whatAMaskCutsWithIsNotAbsent`, `maskInputsAcceptVisualOutputs`

## Context

Circles of light that come up out of the bars, and only as high as the bars reach: that needs one picture
to decide where another one shows. The port kind for it was there from the start
([ADR-0005](0005-accepts-list-on-inputs.md)), and nothing used it.

The draw list is flat ([ADR-0013](0013-transform-is-identity-blur-is-approximation.md)). There is no
point at which "everything upstream of this node" exists as one picture that could be cut.

## Decision

**A `MaskNode` has two inputs.** `visual` is what is shown, `mask` is what it is cut with. How solid the mask
is at a point is how much is left there. Its colour does not count.

**It is on the same stack as the blurs**, and each layer upstream is cut by itself. Blurring what has been
cut and cutting what has been blurred are two pictures, so the two kinds have to keep their order, and one
stack does that.

**What is plugged into `mask` has a render list of its own**, `MaskNode::matte`, flattened by the same code
as the Output's and drawn by the same `VisualizerCanvas`. So a mask can be anything that a picture can:
bars, a text, an image, three things merged, with their own blurs and masks. Nothing had to be written
for any of them.

**A Transform upstream of the mask moves the picture and not the mask.** All transforms are applied to a
layer at once, outside its effects, so the mask would go along with it. `Entry::effectDepths` says how many
of the transforms each effect is itself under, and the shader takes the others back out.

**With nothing plugged into `mask`, `flatten` leaves the node out.** Everything passes through, at no cost,
and the port shows that it is waiting.

### What was turned down

**Drawing the whole group to one texture and cutting that.** It would be right on soft edges too, and it
is the change ADR-0013 describes: a tree in place of the list, for every node. Not for this alone.

**A setting on the particles**, "stay inside the bars". Cheaper, and good for one thing. The next wish is a
video inside a title.

**One texture of the mask for all the layers it cuts.** It would save a texture a layer. But then something
outside the layers has to own it and know when it is needed. Worth doing when somebody masks ten layers.

**Going by the mask's brightness**, as some editors do. Black bars would then cut nothing, and a mask made of
an image with a transparent background would need a white copy of it.

## Consequences

Wherever a mask is all there or not there at all, cutting each layer is the same picture as cutting the
stack. **On a soft edge where two layers overlap, a little more of the lower one shows.** That is the
same bargain as Blur's.

It takes **two textures as large as the canvas for every layer upstream**, one of the layer and one of the
mask. In `examples/kaylec-vis5.krv`, where one Particles node is cut with softened bars, that is 0.5 ms a frame at
1080p and 1.2 ms at 4K (a Radeon RX 7700 XT), with the particles and the Blur in it. Exporting twelve
seconds took 9.3 s and not 8.8 s. While the particles are at an opacity of 0 it was too little to measure.
So mask the one thing that needs it and not the whole video.

**The mask is hidden with `hideSource`, never with `visible: false`.** Inside an item that is not visible, a
layer that needs a texture of its own does not get one: the blur that makes the soft edge would be missing.
→ [qt-quirks](../4-code/qt-quirks.md)

What a mask cuts with is not in the finished list, so to the editor it would look like a node that is
connected to nothing. `RenderList::cutsWith` says otherwise, and its card is not pale.

## Revisiting it

If groups are ever drawn to a texture of their own, for group opacity, this node should move there with
Blur: the mask becomes exact and its cost no longer grows with the number of layers.
