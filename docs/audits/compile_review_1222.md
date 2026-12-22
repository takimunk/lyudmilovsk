# Compile review 1222: rounds 1-3 of the UI and sound polish, read for the Mac's clang

Branch `polish4-review-1222` (on `polish3-1222`). Nothing here was compiled against the engine: the container has no UE.
`8e1908a67` (main with round 1 merged) is not in this clone, so the scope was `git diff 1659d118..HEAD -- '*.cpp' '*.h'`
(60 files, +4500/-670), with round 1 (ui-polish-1222 to fae41cf3, sound-polish-1222 to 29c835ab: built clean on the Mac)
used as proof for the APIs it already used, and rounds 2 (PR #100/#101) and 3 (polish3-1222) read line by line.

## How it was checked

- `python3 tools/check_unity_names.py`: 0 duplicated names, 0 shadowed variables, 0 ambiguous (before and after).
- Its blind spot, header bodies: the locals of every header's inline functions (SoundscapeDay.h, SLyudFade.h,
  LyudUIStyle.h, AmbienceDSP.h, WeatherVoices.h...) against every .cpp's namespace-scope variables, with the tool's own
  parser: nothing new (two old hits, a struct field and RailTicketModel.h, both already built).
- Three throwaway token scanners (not committed) over the added lines: a local, parameter, lambda parameter or capture
  named like a field of the method's own class (classes in headers and classes defined in .cpp files, inline bodies
  too); a local shadowing an outer local or parameter (nested blocks, `else if (T* X = ..)` chains, across lambdas);
  `for (...; ++I)` whose body leaves at its top level. Each scanner was checked on a planted case first. Nothing real.
- `-Woverloaded-virtual`: the new overrides are SLyudMenuCycler::OnKeyDown / SupportsKeyboardFocus and
  SLyudBirdGuidePage::OnMouseMove: single-overload virtuals of SWidget. Fine.
- Plain C++ built with `-Wshadow -Woverloaded-virtual -Wunreachable-code-loop-increment` (and `-Wextra` for audiosim):
  `tools/audiosim/run.sh test` (AmbienceDSP, AmbienceWeather, WeatherVoices.h, SoundscapeDay.h via day.cpp): no
  warnings, all passed; `tools/birdsim/run.sh test` (BirdVoice.cpp): no warnings; `tools/citysim/run.sh`
  (CityThingsModel.h, -Werror -Wshadow): 762 passed.
- The APIs the authors were least sure of, each traced to the commit that brought it in (`git log -S`):
  round 1, so already built on the Mac: SSlider::SetStepSize / SetRequiresControllerLock, SWidget::HasAnyUserFocus,
  SLyudFade's SetRenderTransform(TOptional<FSlateRenderTransform>) + FSlateRenderTransform(FVector2f), SBoxPanel::NumSlots,
  STextBlock::WrapTextAt, SBorder::BorderImage_Lambda, USynthComponent / UAudioComponent::bIsUISound,
  USoundConcurrency settings + EMaxConcurrentResolutionRule::StopFarthestThenOldest, FJsonObject::TryGetObjectField
  (FString key, const TSharedPtr<FJsonObject>*&), UAudioComponent::FadeIn(dur, level) and EAllowShrinking in
  RemoveAllSwap. Rounds 2-3 judged against UE 5.x and the repo's proven uses: below.

## Findings

| # | Where | Rule | Severity | Fix |
|---|-------|------|----------|-----|
| 1 | Public/Audio/LyudSoundscape.h:15, :248 | UHT: `namespace LyudAudio { ...; namespace Day { struct FDayInput; } }` in a UCLASS header, for the private `FillDay(LyudAudio::Day::FDayInput&) const`. One-level namespace forward declarations are proven in this module's UHT headers (AnimalLife.h, BirdLife.h...); a nested one is not, anywhere | Medium (a possible UHT parse error that would stop the whole build) | 70e91b36: the header names no LyudAudio::Day type: `friend struct FLyudSoundscapeDayFill;`, and FillDay became `FLyudSoundscapeDayFill::Fill(const ULyudSoundscapeSubsystem&, FDayInput&)` in the .cpp (same body, `S.` before the members) |
| 2 | Private/UI/LyudGameScreen.cpp UpdateFirstSteps, Busy() | Owner's perf rule: per-frame allocation in Tick. `TActorIterator<ANpcTalkDirector>` (it gathers the class's objects into a new array) ran on every frame a due hint was held back by a menu, the diary or a talk | Low | ebd22c4f: the director kept in `TWeakObjectPtr<ANpcTalkDirector> TalkDirector` (LyudGameScreen.h, forward-declared, not a UPROPERTY), looked for at most every 2 s while there is none (as TownTalk does) |
| 3 | Private/UI/SLyudHud.cpp:416, Private/UI/SLyudDiary.cpp:591 | Missing include: SNullWidget::NullWidget newly used without Widgets/SNullWidget.h (it comes in through SBox.h today) | Info | 198dabaa: included |

Nothing else rose to a finding. What was judged fine, and why:

- -Wshadow in the new code: the scanners found no local, parameter or capture named like an own-class field or an outer
  local. The near misses are deliberate and legal: `Words` (SLyudHud::ShowToast's local) and `Life` are FToast's
  fields, not SLyudHud's; SLyudDiaryScreen::PadMap's parameter is `InZoom`; the fade's `Amount` (SLyudFade::Apply's
  parameter vs SLyudPrompt's field) are different classes.
- Unity: the new file-local helpers live in named namespaces (LyudMenuFocus, LyudPromptLook, LyudSettingsPage) and are
  called qualified from members (inside their own namespace unqualified); the new anonymous-namespace names
  (DiaryPadMark/Run, NpcPanelAlpha, PanelFadeOut, MaxLabels, ToastGap) and `GLyudDiaryPadCollect` are unique.
- Rounds 2-3 APIs: `FSlateApplication::OnFocusChanging()` lambda takes the five parameters of FOnFocusChanging
  (FFocusEvent, FWeakWidgetPath, old TSharedPtr<SWidget>, FWidgetPath, new TSharedPtr<SWidget>) and FFocusEvent::GetCause;
  `UGameplayStatics::ActivateReverbEffect(ctx, effect, FName tag, priority, volume, fade)` / `DeactivateReverbEffect(ctx,
  tag)` and the UReverbEffect fields (Density, Diffusion, Gain, GainHF, DecayTime, DecayHFRatio, ReflectionsGain,
  ReflectionsDelay, LateGain, LateDelay, AirAbsorptionGainHF); `SetLowPassFilterEnabled/Frequency` (proven in
  LyudShipBand.cpp); `FSlateRect::DoRectanglesIntersect`; `TArray::Pop(EAllowShrinking)` and `RemoveAt(I, 1,
  EAllowShrinking)` (5.4+); `UWorld::GetRealTimeSeconds()` as double (proven: PeopleLife, LyudSunGlare);
  `FadeIn(dur, level, StartTime)`; `(FDateTime - FDateTime).GetTotalDays()` + `FMath::FloorToDouble`;
  `FFontData(FString, EFontHinting, EFontLoadingPolicy)`; `GetTickSpaceGeometry().GetAbsolutePosition/Size` into
  FVector2D by direct initialisation (proven: PlantDevTool.cpp); `GetParentWidget()` / `GetType()` / 
  `StaticCastSharedPtr<SScrollBox>` / `ScrollDescendantIntoView` / `GetScrollOffset` (SAtonDesktop, LyudInventory);
  `APlayerController::GetMousePosition(float&, float&)` and `GetInputAnalogKeyState`; `AsShared()` inside a widget's
  Construct (SNew makes the shared pointer before Construct runs); `SBox::SetContent` (LyudFishBook); a lambda taking
  `std::initializer_list<const TCHAR*>` / `<FKey>` called with braced lists; `CreateSound2D(..., nullptr, false, true)`
  then `bIsUISound = false` + `Play()`; the templated `FindShore` with two lambda types (built with the same lambdas'
  shape in audiosim's day.cpp); `TActorIterator` with `explicit operator bool` in a conditional.
- FString::Printf in DebugReport: 36 specifiers, 36 arguments, the types matching (UE 5.x checks them).
- Lambdas with `this` in Slate attributes: each is on a widget the capturing widget owns (menu rows, the guide's rows,
  SLyudMenuCycler's ring); the HUD's fades capture a shared FLife; the focus-change hook a TWeakObjectPtr and is removed
  in Deinitialize; MakeButtonWithNote's `const FText*` points at the menu's own member.
- Per-frame cost: SLyudMapView keeps `PlacedNames` (mutable, Reset per paint), SNpcLabels' TInlineAllocator<8> arrays
  never spill (the director caps the plates at MaxLabels 5 before the paint), TownTalk's bubble layout is fixed arrays;
  the prompt and the tame panel only re-set text when it changes. KeysOnDiary copies ~20 FKeys a frame into
  initializer lists (a refcount each, no allocation): left as it is.

## Residual risk for the Mac build

1. UHT: `enum class ELyudUISound` (plain, not a UENUM) and the one-level `namespace LyudAudio { struct FAmbienceParams; }`
   in LyudSoundscape.h; `class ANpcTalkDirector;` + `TWeakObjectPtr<ANpcTalkDirector>` in TownTalk.h and
   LyudGameScreen.h. All patterns this module already builds, but in new spots.
2. Engine-version drift on signatures recalled, not seen (no engine source here): FOnFocusChanging's parameters,
   ActivateReverbEffect's argument order (priority, volume, fade), UReverbEffect field names, `Pop(EAllowShrinking)`.
   If one fails it fails loudly at compile time in LyudSoundscape.cpp / NpcDialogue.cpp, not silently.
3. `FSlateLayoutTransform(FVector2D)` in NpcDialogue's new rule under the plate and TownTalk's tail (FVector2D argument):
   the same call shape as the code around it that already builds.
4. Behaviour, not compile: `tools/birdsim/run.sh test` fails the same 13 checks on this branch and on main 1659d118
   (feeding, the murmuration, the brook's swallows, corvids' caches, "he sings near the nest in the morning", a gale
   moving the small birds): none comes from these rounds (voices: 24 passed here, 22 on main, the two new ones pass).
