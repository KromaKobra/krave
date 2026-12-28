# Guide · Testing and debugging

**Sources:** `tests/CMakeLists.txt`, `tests/tst_*.cpp`

---

## Running the tests

```bash
./scripts/build.sh --test
# or:
ctest --preset linux-debug
ctest --test-dir build/linux-debug --output-on-failure -R renderList   # one pattern
./build/linux-debug/bin/tst_graph                                      # one binary
./build/linux-debug/bin/tst_graph cyclesAreRejected                    # one case
```

## The thirteen targets

| Target | Links | Platform plugin | Cases |
|---|---|---|---|
| `tst_fft` | `krave_core` | none needed | 16 |
| `tst_remix` | `krave_core` | none — `QTEST_GUILESS_MAIN` | 18 |
| `tst_h264` | `krave_core` | none needed | 3 |
| `tst_graph` | `krave_document` | `offscreen` | 58 |
| `tst_project` | `krave_document` | `offscreen` | 25 |
| `tst_lyrics` | `krave_document` | none — `QTEST_GUILESS_MAIN` | 20 |
| `tst_session` | `krave_document` | none — `QTEST_GUILESS_MAIN` | 6 |
| `tst_history` | `krave_document` | none — `QTEST_GUILESS_MAIN` | 19 |
| `tst_clipboard` | `krave_document` | `offscreen` | 12 |
| `tst_pictures` | `krave_engine` | `offscreen` | 18 |
| `tst_playback` | `krave_engine` | `offscreen` | 16 |
| `tst_canvas` | `krave_document`, `krave_canvas` | `offscreen` | 46 |
| `tst_ui` | `krave_gui` | `offscreen` | 123 |

`tst_project` and `tst_graph` build a `QGuiApplication` only to own QML engine types, so
they are pinned to `QT_QPA_PLATFORM=offscreen` to survive SSH, CI and a package build.
`tst_project` also gets `MV_EXAMPLES_DIR` and smoke-loads every bundled `.krv`.

They are kept as two separate binaries "so a broken flatten and a broken round-trip report
separately".

`tst_ui` loads the real `Main.qml` over the real C++ objects. It keeps its settings in a
temporary folder, so it neither reads nor changes your own panel layout.

> **`SpectrumEngine` and `ExportController` have little coverage.**
> `tst_ui` runs them behind the editor, checks how a link follows a pause, a seek and an
> export, and exports a few short clips. It checks the sound of one, nothing about the bands, and of
> an exported pixel only that the editor's marks change none.
> That is the largest coverage gap in the project.

---

## The suite as an executable spec

The 402 test names are **invariants, not descriptions**. Reading the list is a fast way to
learn what the system guarantees, and a failing name usually tells you what you broke
without opening the file.

### `tst_fft` — 16 cases

| Test | Invariant |
|---|---|
| `matchesNaiveDft` | the transform is correct |
| `sineLandsInOneBin`, `impulseGivesFlatSpectrum` | basic spectral behaviour |
| `rejectsNonPowerOfTwo` | `Fft` guards its size |
| `bufferReadMonoPadsEdges` | out-of-range frames read as **silence** — what lets a window centre anywhere |
| `bufferPeaksTrackAmplitude` | the waveform envelope |
| `analyzerFindsToneInRightBand` | band mapping |
| **`analyzerSmoothingIsFrameRateIndependent`** | **preview/export parity** — 0.5 s of decay at 30 and 60 fps agree within 0.02 |
| `weightedSmoothingIsFrameRateIndependent`, `weightedSmoothingHasNoCorners` | the same parity for bars with mass, and what makes them look it |
| `analyzerDecaysToSilence` | envelopes fall to zero |
| **`analyzerKeepsStateWhenParamsAreResent`** | `setParams` does not clear state every frame — also asserts the envelope is *still falling*, so two equally-broken runs cannot pass |
| `windowLengthSetsResolutionContinuously` | zero-padding, not rounding |
| `unresolvableLowBandsAreFlagged` | `activeFrom` |
| `bandNormalizationFlattensWithoutCrushingDynamics` | auto-gain lifts without pinning |
| `peakFocusClearsTheSpaceAroundATower` | a loud and a quiet note keep their height, what is beside them falls, nothing rises |

### `tst_remix` — 18 cases

The sound itself, measured: tones, clicks and levels go in, and frequencies, places and decibels are
read off what comes out. Compiled with `-O2` in every configuration, or it would take minutes.
→ [remix-pipeline](../4-code/remix-pipeline.md)

- Each stage: `resamplingKeepsATonePure`, `speedingUpFoldsNothingBack`, `stretchingKeepsThePitch`,
  `eachBandMovesItsOwnRange`, `theLimiterHoldsTheCeilingAndLeavesTheRestAlone`,
  `aMorphKeepsANoteThatIsUpsideDown`.
- The whole track: `neutralIsTheOriginal` (the same memory), `lengthFollowsSpeed`,
  `speedMovesThePitchUnlessKept`, `clicksLandWhereTheyShould`, `aBoostNeverClips`.
- **`cuttingTheTrackUpChangesNothing`** and **`joinsCannotBeHeard`**: what working on many cores must
  not cost. **`theSameOnOneCoreAndOnMany`** is bit for bit.
- `anEqualizerChangeSoundsLikeStartingOver` (the stretch that is kept), `settingsAreHeldToTheirLimits`,
  `shortAndOddTracksSurvive`, `cancellingGivesUpQuickly`.

### `tst_playback` — 16 cases

A remix put under a track that is open. One case plays for real, at volume 0.

- What the speakers read: `aSwapKeepsThePlace`, `aSwapFadesInsteadOfClicking`, `aSeekEndsTheFade`,
  `readingPastTheEndIsSilence`.
- **`aRemixKeepsThePlaceInTheSong`**, `aRemixWhilePlayingKeepsPlaying`, `aRemixChangesTheLength`,
  `backToNeutralIsTheOriginal`, `aNewTrackIsRemixedToo`.
- What overtakes what: `onlyTheLastOfManyChangesIsMade`, `aLateRemixOfTheOldTrackIsDropped`,
  `aTrackIsNeverHeardUnderAnothersName`, `finishingWaitsForTheLastChange`,
  `quittingDoesNotWaitForARemix`.
- With the editor's other objects: `aProjectRemixesTheTrackThatIsOpen`,
  `aRemixDoesNotRestartTheBars`.

### `tst_h264` — 3 cases

Which encoder an MP4 export uses. The ffmpegs are shell scripts, one per kind of machine.

`usesTheEncoderThisFfmpegHas` (both, only `libopenh264`, neither), `qualityReachesTheEncoder`,
`theRealFfmpegWritesAVideo` (skips where there is none).

### `tst_graph` — 65 cases

Port table: `portTableCoversEveryNodeType` (the **exact** thirteen-type set, spelled out so
adding one is a deliberate edit), `portTableInvariantsHold`,
`onlyDataDependenciesAreRequired`, `maskInputsAcceptVisualOutputs`,
`portKindNamesRoundTrip`.

Graph: `defaultProjectHasExactlyOneOutputAndOneAudio`,
`essentialNodesCannotBeCreatedOrRemoved`, `mismatchedTypesCannotConnect`,
`oneOutputFeedsManyInputs`, `connectingAnOccupiedInputReplacesTheEdge`, `cyclesAreRejected`,
`aCycleThroughAMergesSecondInputIsRefused`, `flattenSurvivesACycleBuiltByHand`,
`deletingANodeBreaksItsConnections`, `nodeIdsAreNotReusedAfterDeletion`,
`deletingSeveralIsOneChange`,
`theSelectionIsASet`, `unconnectedSeparatorsAreNotAnalyzed`, `chainedSeparatorsBothResolveToTheSameAudioRoot`.

Render list: `renderListIgnoresPropertyChanges` (the drag path),
`renderListSkipsUnreachableNodes`, `renderListDrawsASharedSubgraphTwice`,
`mergeDrawsItsBackgroundArmFirst`, `transformsAccumulateOutermostFirst`,
`blursAccumulateOutermostFirst`, `organizingNodesNeverAppearInTheRenderList`.

Masks: `whatAMaskCutsWithIsNotDrawn`, `aMaskKnowsWhichTransformsItIsUnder`, `aMaskCanBeCutOutByAMask`.
→ [ADR-0034](../decisions/0034-a-mask-cuts-each-layer-with-a-picture-of-its-own.md)

What a node stands for in it: `aNodeStandsForWhatFeedsIntoIt`, `aDrawingNodeStandsForItselfAlone`,
`aNodeDrawnTwiceHasTwoRows`, `aSeparatorStandsForWhatItMoves`,
`anInsertedMergeChangesPathsWithoutAReset`, `whatIsNotConnectedIsInTheLooseList`.
→ [render-list](../4-code/render-list.md#what-a-node-stands-for)

Live values: `aLiveValueFollowsItsSettingUntilDriven`, `aLiveValueIsNotAnEdit`,
`onlyThePictureCanBeDriven` (the **exact** settings, spelled out like the node types).

Wiggle: `aWiggleDependsOnTheTimeAlone` (any frame rate, any order), `aWiggleIsSmoothAndStaysWithinItsAmount`,
`aWiggleIsNotAnEdit`. → [ADR-0030](../decisions/0030-a-wiggle-is-a-function-of-the-track.md)

Particles: `particlesGoByTheTimeAlone` (in any order, and not an edit).
→ [ADR-0033](../decisions/0033-particles-are-a-function-of-the-track.md)

Drives: `audioSettingsCannotBeDriven`, `aSettingHasOneDrive`, `aNewDriveMovesNothing`,
`deletingEitherEndRemovesTheDrive`, `renamingASourceKeepsItsDrives`, `drivesAreNotTopology`,
`driveLinesJoinPairsOfNodes`.

Running them: `aVolumeRangeMapsToAnAmount`, `aRangeWithNoWidthIsASwitch`,
`aNegativeTimeIsInstant`, `levelIsTheAverageOfTheBandsThatMeanSomething`,
`anUnwiredSourceIsSilent`, `aDriveMovesItsSettingBetweenItsEnds`,
**`driveSmoothingIsFrameRateIndependent`** (preview/export parity again, for a link's fall),
`resettingDropsWhatWasBuiltUp`, `aHeldRunStaysWhereItWas`, `editsToALinkShowWhileHeld`.
→ [ADR-0026](../decisions/0026-a-drive-moves-a-live-value.md)

For the editor: `defaultValuesComeFromAFreshNode` (what Reset to Default restores), and
`replacingTheNodesNeverExposesADeadOne` (a QML binding runs again from inside the destructor
of a node it read, so the graph must be consistent at that moment).

### `tst_project` — 27 cases

`roundTripPreservesEveryProperty`, `separatorsRoundTripEverySetting`, `blurNodesRoundTripEverySetting`,
`transformNodesRoundTripTheirPlacement`, `imageNodesRoundTripTheirSourceAndCrop`, `particlesRoundTripEverySetting`,
`maskNodesRoundTripWithWhatTheyCutWith`,
`connectionsRoundTripByPortName`, `aMergesTwoEdgesSurviveAsDistinctPorts`,
`graphPositionsRoundTrip`, `nodeIdsAreStableAcrossSaveAndLoad`,
`projectFileContainsNoAudioPath`, `rejectsNewerFormatVersion`,
`loadingAFileWithoutAnOutputSynthesizesOne`,
`loadingAFileWithAnInvalidConnectionDropsOnlyThatEdge`, `everyExampleProjectLoads`,
`theRemixIsSavedWithTheProject`, `anOldBoldIsAWeight`,
`renderListFollowsTheVisualChain`, `audioSourcesAreDiscovered`, `mirrorSpectrumIsSymmetric`.

Links: `drivesRoundTrip`, `savingMidBeatWritesTheQuietValue`, `version3FilesStillOpen`,
`aBadDriveIsDroppedAlone`.

### `tst_lyrics` — 20 cases

The words of a song without a canvas: what a file says, and what is on at a moment.
→ [ADR-0032](../decisions/0032-a-line-of-lyrics-is-a-function-of-the-track.md)

- Reading: **`readsWhatFilesContain`** has a row for every oddity that programs write, so one more is one
  more row. `readsEveryEncoding`, `aFileThatIsNoLyricsIsRefused`, `aFileIsReadWholeOrNotAtAll`.
- When: `aLineIsOnFromItsTimeToItsEnd`, `aShortLineSharesItsTime`, `aDelayIsInTheSongsTime`,
  **`theSpeedMovesTheTimesAndNotTheFade`**.
- In pieces: `wordsAndLetters`, `piecesTakeTurns`, `everyPieceGetsThere`, `randomIsTheSameEveryTime` (against
  numbers from another program, since they are part of the look of finished projects).
- **`anyOrderOfFramesGivesTheSame`**: forwards, backwards and jumping about.

No words of a real song in here, please. They belong to somebody.

### `tst_session` — 6 cases

`roundTrip`, `missingFileLoadsDefaults`, `malformedFileLoadsDefaults`,
`unknownVersionIsIgnored`, `loadIsNotAnEdit`, `volumeIsClamped`.

### `tst_history` — 19 cases

Undo without an editor: the graph as data, going back to it, and what counts as a step.
→ [ADR-0027](../decisions/0027-undo-remembers-the-project.md)

- **`restoringEveryPropertyOfEveryType`** walks them all, so a new property is covered unasked.
- `restoringASettingTouchesNothingElse`: no topology signal, and the same objects as before.
- `aGestureWhoseOwnerDiesIsOver`: a slider that goes with its inspector does not leave its gesture
  open, which would swallow every edit after it.
- `aLiveValueIsNotAStep`, `aStepThatChangesNothingIsNoStep`, `undoingToTheSavedStateClearsTheDot`,
  `newAndLoadClearTheHistory` are what their names say.

### `tst_clipboard` — 12 cases

Copying nodes without an editor: `aCopyHasEverySetting` walks every property of every type, and the
rest are about which pipes and links a copy keeps, and in which project.
→ [graph-rules § Copy and paste](../4-code/graph-rules.md#copy-and-paste)

### `tst_pictures` — 19 cases

The pictures on the graph's cards, from a sheet of copies on.
→ [ADR-0028](../decisions/0028-an-elements-picture-is-a-copy.md)

- Which elements a card needs: `onlyCardsInViewAreCopied`, `eachCardShowsItsOwnElements`,
  `theOutputShowsTheWholePicture`, `aHiddenNodeIsAbsentAndStillHasAPicture`,
  `whatAMaskCutsWithIsNotAbsent`,
  `aNodeThatLostItsInputsLosesItsPicture`, `aSheetFromBeforeARewireIsDropped`,
  `aSheetIsCutCleanlyOnAnyScreen`.
- What it shows of them: `theBoxHoldsWhatIsDrawn`, `aCardZoomsInOnWhatIsDrawn`,
  `aCardStaysInsideTheCanvas`, `aTallPictureIsNotSquashed`, `addedLightDoesNotOverflow`,
  `theBoxIsSteadyWhilePlaying`, `theSamePictureIsNotANewOne`.
- **`nobodyIsToldWhileTheGraphIsHalfWay`**: a signal sent while cards are being rebuilt was a crash.
- `aSheetNeverGrowsPastItsLimit`, `manyCardsOfOneElementAreAsQuickAsOne`: what a sheet may cost. The
  second compares two times on the same machine, so it does not depend on how fast that is.
- `whatIsUnderThePointerFrontToBack`: a click on the canvas.

### `tst_canvas` — 58 cases

`drawsEveryVisualNodeByItself` loads the canvas in a program with **no Quilt and no editor in
it**. That is the test: a file in `gui/canvas/` that imports either cannot load there, though
it would in the app. → [ADR-0024](../decisions/0024-cpp-in-src-qml-in-gui.md)

A view that reads a setting itself looks right until somebody links it, so two cases look for
that. **`everyDrivableSettingIsReadLive`** searches the QML text for a setting read past its live
value. **`everyDrivableSettingMovesThePicture`** draws each one, moves only its live value, and
expects the picture to change; it **skips without a display**, since the blurs are shaders.

Beside them: `aLiveValueMovesThePicture`, `scaleMultipliesBothAxes`, `aDrivenImageDecodesOnce` (a
pulsing image must not reload its file on every beat), `stackedBlursNestOneLevelEach` (`EffectChain`
loads itself, and must know when to stop), `aHiddenLayerCanStillBeCopied` and
`aCopyHasTheWholePlacement` (what the editor takes textures of; both skip without a display), and
`aDeletedNodeIsNotRead` (what a binding sees between the nodes going and the layers following).

`aCurveStandsWhereTheBarsWould` holds the smooth outline of a spectrum to the place its bars would
have: straight, hanging, both ways, arced either way, and as a ring. It draws the same levels as bars
and as a curve and compares the pictures, so it skips without a display too.
`fluidBarsAreRoundAndFlowOutOfTheGround` looks at the tips, the valleys and the silence between.
`aWiggleMovesLayersAndGroups` checks where a wiggle is added.

A line of lyrics is compared with an ordinary `Text` of the same words:
`aLineIsSetLikeText`, **`piecesLandWhereTheLineWould`** (every piece where the whole line has it, with
kerning, in rows that end in the middle of a word, and in scripts that join or run to the left). The others look at a
line that is half on, `theGlowFadesWithItsLetter`; at the edges of what is drawn, `nothingIsCutOff` and
`aLineThatMovesIsNotCutOff`; and at what a line may cost,
`offCostsNothing`, `aSizeThatFollowsTheMusicStartsNothingOver`, `whatIsFarAwayTakesNoRoom`. Most skip without a
display.

Particles are worked out in a shader, so nothing but the picture can say where they are, and all of these
skip without a display too. **`anyOrderOfFramesGivesTheSameParticles`** compares frames reached
in different orders, pixel by pixel. **`aLinkNeverMakesParticlesJump`** has a row for every setting that can
be linked: a nudge ten minutes into a track may move the light by hardly more than it does at the start.
`particlesGoWhereTheyAreSent` measures direction and speed; `particlesComeAndGoOutOfSight` watches the edge
of the box; `particlesAreTheSameAtEverySize` compares a small preview with a large picture;
`particlesAddTheirOwnLight` holds the shader's own blend modes to the ones of `LayerFrame`; and there are
`thereAreAsManyParticlesAsAskedFor` and `particlesTakeAnyValue`.
→ [ADR-0033](../decisions/0033-particles-are-a-function-of-the-track.md)

Masks are a shader as well, and skip without a display: `aMaskShowsWhatIsBehindIt` (also inverted, and half
solid), **`aMaskStandsStillWhileThePictureMoves`** (a Transform on either side of the mask),
`aMaskIsDrawnAsAnyPictureIs` (with a transform, a blur and a mask of its own) and `aMaskedLayerStillBlends`.
→ [ADR-0034](../decisions/0034-a-mask-cuts-each-layer-with-a-picture-of-its-own.md)

### `tst_ui` — 123 cases

| Test | Invariant |
|---|---|
| **`loadsWithoutWarnings`** | the editor comes up without one QML warning. Every case below checks this too |
| **`everyPropertyHasARow`** | each writable property of each node type can be edited, and each row names a real one |
| `anEditReachesTheNodeAndResetUndoesIt` | for every one of those rows |
| `anInspectorFollowsTheSelection` | any type to any other, and the node deleted while shown |
| `severalSelectedShowsNoSettings` | one set of settings cannot be about several nodes |
| `everyExampleOpensInTheEditor` | with a node of the last one still in the inspector |
| `theRemixButtonOpensItsSettings` | with the Properties panel closed, and for the Audio node of the project that is open *now* |
| **`everyStyleIsOneUndoAndOneRemix`** | and sets every setting, whatever they were before |
| `theStyleThatMatchesIsLit`, `aRemixSaysWhatItDoes`, `aSpeedCannotLeaveItsRange` | the rest of the remix's settings |
| `everyFontIsOnOffer`, `aFontThatIsNotHereIsStillNamed`, `aMissingFontSaysWhatIsDrawn`, `theWeightStaysWhenTheFontChanges` | a font is only a name, and the name is never lost |
| `importingLyricsIsOneUndo`, `aFileThatCannotBeReadSaysSo`, `theLyricsSayWhatWasRead`, `wordsPastTheEndOfTheTrackSaySo` | the words, and what is wrong with them |
| **`everyLyricStyleIsOneUndo`**, `theLyricStyleThatMatchesIsLit`, **`everyParticleStyleIsOneUndo`** | as with the remix's |
| **`theLineIsTheOneBeingHeard`**, `anExportShowsTheSameLines`, `anEditShowsWhilePaused` | at the speed of the sound that is playing, and not of the one still being made |
| `theTimelineFitsAtAnyWidth` | the bar over the timeline, with a very long title |
| `everyCommandWithKeysHasItsShortcut` | and no two commands share a key |
| `keysTypedIntoAFieldStayThere` | Delete and Space, in a text field and in a number field |
| `deleteRemovesTheNodeOnShow`, `renamingOpensTheGraphPanel` | the keyboard, end to end |
| **`everyEditInTheInspectorIsOneUndo`** | for every row of every node type, a slow edit included |
| `aDragInTheInspectorIsOneUndo`, `draggingACardIsOneUndo`, `movingAPipeIsOneUndo` | by a real mouse, several frames long |
| `ctrlZBelongsToWhateverIsBeingTyped` | the field's while typing, the project's after Return |
| `ctrlZUndoesADelete`, `portsSayWhetherTheyAreConnected` | the node, its card, its lines and its ports |
| `ctrlCAndCtrlVCopyNodes`, `aPasteFindsRoom`, `pastingHereIsWhereTheMenuWas` | a copy lies on no other card, and is in view |
| `ctrlCInANumberFieldIsTheNumbers` | and not the node's, even when the field is only focused |
| `leavingAsksOnlyWhenThereAreChanges`, `dontSaveGoesOn`, `saveSavesAndGoesOn`, `savingAProjectWithNoFileAsksWhere`, `aSaveThatFailsLeavesTheProject` | New, Open, Quit and closing the window |
| **`pipesAndLinksMeetTheirPorts`** | in every look at every zoom: pipes are drawn from numbers, ports by the cards |
| **`looksAndZoomLeaveTheProjectAlone`** | for every example: not a position written, nothing to undo, nothing to save |
| `openingAProjectFitsIt` | and a resize too, until the view has been moved by hand |
| `ctrlScrollZoomsAroundThePointer`, `scrollingMovesTheView`, `fAndOneAreKeys` | the view |
| `aCardCanBeGrabbedAtAnyZoom`, `namesStayReadable` | what must not shrink with the graph |
| `aBoxSelectsWhatItTouches`, `ctrlClickAddsAndTakesOut`, `clickingOneOfSeveralSelectsIt` | the selection, by mouse |
| **`aSelectionMovesTogether`** | nothing between the nodes changes, one step to undo, and never `topologyChanged` |
| `aClickMovesNothing`, `snappingCanBeTurnedOff` | a node goes where it was dragged and nowhere else |
| `aDragSurvivesItsNodeGoing` | deleted or undone away with the button down |
| `theBackgroundMenuDoesWhatItSays`, `graphSettingsAreRemembered` | kept on this computer, not in the project |
| `squaredPipesGoStraightDownIntoTheirPorts`, `theSquaresLineUpWithTheCards`, `aStepOfTheGridIsAboutHalfANode` | the grid is one, in every look |
| `audioLinksLightUpWithTheirNodes` | and stay in the background otherwise |
| `theMapShowsOnlyWhenSomethingIsOutOfView`, `theMapMovesTheView` | the overview map |
| `aNewProjectShowsSmallPictures`, `theLookIsKeptPerProject` | on this computer, not in the project |
| `theLookCanBeSwitchedTwoWays`, `switchingTheLookStaysWhereYouAre` | the bar and the menu; what was in the middle stays there |
| `aCardInViewWantsItsPicture`, `nothingIsCopiedForNoCard` | and neither does anything else |
| `theHeardRangeIsLit`, `aNarrowBarKeepsItsButtons` | the cards of sound nodes; the bar under the graph |
| ⌧ `cardsGetPictures`, `picturesComeFromACanvasNobodySees` | from the canvas to the card, connected or not |
| `restingOnANodePointsToIt`, `whatIsNotInThePictureFadesNothing` | after a moment, never in the middle of a drag |
| ⌧ `pointingFadesTheRest`, `selectingOutlinesTheElement`, `thePreviewEndsAtTheFrame` | by the pixels on screen |
| `marksSurviveADeletedNode`, `anEditKeepsTheMarks` | the graph changes under the pointer; a slider does not start a dozen textures over |
| ⌧ **`anExportedFrameHasNoMarks`** | the same clip with and without a node selected and pointed at, frame by frame |
| ⌧ **`anExportKeepsItsColours`** | in both codecs, read as BT.709 the way a player does, and labelled as it |
| ⌧ `aClickReachesEachElementInTurn`, `aClickOnNothingSelectsNothing`, `seeThroughPartsAreNotHit` | clicking the canvas |
| ⌧ `theCaptionListsWhatIsUnderTheClick`, `aPickedNodeIsBroughtIntoView`, `draggingTheCanvasAtFullSizeStillScrolls` | and what follows from it |
| `ctrlScrollZoomsTheCanvasAroundThePointer`, `theMiddleButtonMovesTheCanvas` | the view of the canvas, and that the project hears nothing of it |
| `aMagnifiedCanvasIsLaidOutNoLargerThanTheVideo`, ⌧ `aClickOnAMagnifiedCanvasIsExact` | past 100% it is scaled; the slack of a click and the outline are not |
| ⌧ `allOfThisWorksInAWindowOfItsOwn` | clicks, marks and pictures with the canvas popped out |
| ⌧ `undoIsOffDuringAnExport` | only its second half |
| `closedPanelsCanBeBroughtBack` | the layout is remembered, and there is a way back from an empty one |
| `theCanvasSurvivesBeingPoppedOut` | blur chain included; the new window has the shortcuts |
| `everyDrivableSettingOffersALink` | and no other row does |
| `theLinkButtonMakesALinkAndTheCrossRemovesIt`, `aLinkOpensUnderItsRowAndLeavesWithItsSource`, `editingALinkReachesTheDrive` | a link, from the inspector |
| `sourcesWithOneNameCanBeToldApart` | in the menu a source is picked from |
| `theHandlesOfAVolumeRangeCannotCross` | however far one is dragged |
| `dashedLinesFollowTheirNodes` | and each label stays where it can be read and clicked |
| **`aLinkMovesThePictureWithoutTouchingTheProject`** | a tone, as an export runs it: the value moves, and nothing is marked as changed |
| `anExportStartsFromRest` | whatever the preview, or the export before it, was in the middle of |
| `aPausedLinkHolds` | though its source goes on settling; a seek while paused still gets there |
| `aFrameFromBeforeASeekLeavesNothingBehind` | a jump does not carry the volume of where it came from |
| `scrubbingKeepsThePictureMoving` | even if every frame was asked for before the latest seek |
| ⌧ `poppedOutPanelsAreLockedDuringAnExport` | Makes an MP4 where ffmpeg can |
| ⌧ `anExportEndsWhenFfmpegDies` | with its message, rather than at "Rendering…" for good |
| ⌧ **`anExportCarriesTheRemix`** | exported the moment after a change, and the video read back: its length and its pitch |

### The ones that need a display

⌧ above, and 34 in `tst_canvas`. Shaders, copies of an item and exporting need a GPU API that the
offscreen platform lacks, so **under `ctest` they skip, and a pass there says nothing about them.** Run
whatever was skipped on a hidden X display, each in a process of its own:

```bash
bin=./build/linux-debug/bin
for t in $(QT_QPA_PLATFORM=offscreen $bin/tst_ui | grep -oP '^SKIP\s*: TestUi::\K\w+' | sort -u); do
    QT_QPA_PLATFORM=xcb xvfb-run -a -s "-screen 0 1600x1000x24" $bin/tst_ui $t
done
QT_QPA_PLATFORM=xcb xvfb-run -a $bin/tst_canvas
```

Anything that copies what is on the canvas gets it in pixels of the screen, so run its tests with
`QT_SCALE_FACTOR=1.25`, `1.5` and `1.75` as well, on a display of 3200×2000. A whole 2 hides the
mistakes: there every edge is still on a pixel.

---

## Writing a test

Patterns worth copying:

- **A default-constructed `NodeGraph` has no Output** — a state no public path produces.
  Both graph test files carry a `minimalGraph()` helper; use it.
- **Compare via a meta-walk**, as the round-trip cases do, so properties added later are
  covered without anyone remembering.
- **Push every value off its default** in a round-trip fixture, or a dropped field passes
  by luck.
- **Build fixtures in a non-obvious order** — `renderListFollowsTheVisualChain` constructs
  its chain in a *non-draw* order "so the list can only be right by following the edges".
- **Delete something first** when testing ids, so the surviving set is not `1..n`.
- **Assert both directions.** `mergeDrawsItsBackgroundArmFirst` swaps the edges and checks
  the order flips; a one-sided assertion would pass on a constant.
- Use `QSignalSpy` for signal-count invariants — that is how the topology/graph split is
  pinned.

If you add a decision that spans files, add an [ADR](../decisions/README.md) and name the
test in it.

---

## Debugging

### QML

> **`console.log`, `console.warn` and friends print nothing in this Qt build.**

Debug through side effects instead: bind a value to a visible `Text`, flip a colour, or
change an opacity. For shaders, write the channel you care about straight to `fragColor`.

`qmllint` comes with Qt (`qt6-qtdeclarative-devel` on Fedora, `qt6-declarative` on Arch).

### C++

In VS Code use the **CodeLLDB** configs. See
[build-and-run](build-and-run.md#vs-code--vscodium).

`qWarning` **does** work, and the codebase uses it for every recoverable load problem —
dropped edges, synthesized essentials, unknown types, cycles found in the flatten. Run from
a terminal when loading a suspect project; the warnings are the diagnostic.

### Analysis and rendering

- **Bars are frozen** → check the spectrum node's audio input actually reaches an
  `AudioNode`. `audioRoot()` returning null is the liveness predicate, and an unconnected
  spectrum draws **nothing** by design.
- **Bars behave oddly after editing** → suspect `setParams` state being cleared. See
  [dsp-pipeline](../4-code/dsp-pipeline.md#the-biggest-trap-setparams-runs-every-frame).
- **A separator control does nothing** → check the amplitude mode. Linear mode ignores
  `bandNormalization`, `gateDb`, `floorDb` and `ceilingDb` entirely.
- **The canvas strobes during a drag** → something reached `topologyChanged` that should
  have gone to `graphChanged`. → [ADR-0006](../decisions/0006-topology-vs-graph-changed.md)
- **An edge does not follow its node** → `mapToItem` in a binding.
  → [4 · qt-quirks](../4-code/qt-quirks.md)
- **A node snaps back after dragging** → `drag.target` destroyed the position binding.
- **A property resets on reload** → it is missing `MEMBER`, or is not stored.
- **A blur does not affect the background** → working as designed; blur is per-layer and a
  solid colour blurs to itself.
  → [ADR-0013](../decisions/0013-transform-is-identity-blur-is-approximation.md)

### Export

One test exports a clip, but nothing checks the picture. Check by hand: export a short clip,
confirm frame 0 matches the preview at the same timestamp, and confirm cancelling mid-render
leaves no partial file.

> A frozen progress bar with no error means ffmpeg is still running but has stopped reading.
> There is no watchdog for that. Cancel and try the same file with ffmpeg by hand.

---

## See also

- [build-and-run](build-and-run.md)
- [4 · qt-quirks](../4-code/qt-quirks.md) — the traps, before you hit them
- [decisions/](../decisions/README.md) — each record names the test that pins it
