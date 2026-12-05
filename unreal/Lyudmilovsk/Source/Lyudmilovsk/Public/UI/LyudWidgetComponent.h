#pragma once

#include "CoreMinimal.h"
#include "Components/WidgetComponent.h"
#include "LyudWidgetComponent.generated.h"

/**
 * A world-space widget component that gives its render target back while it stays hidden.
 *
 * The stock UWidgetComponent keeps its UTextureRenderTarget2D for as long as the component lives, even when it is hidden
 * and its tick is off. The cable car has many of them (the cabins' boards, posters and hull plates, the stations' signs,
 * line boards, diagram steles and flap boards, the club board), from 560x160 up to 1600x900 pixels each, and a soak showed
 * the render-target count only ever growing as the player came near more of them. This subclass drops its render target
 * once it has been hidden for ReleaseAfterSeconds, and makes a new one the moment it is shown again.
 *
 * Why a subclass: UWidgetComponent has no public way to free its render target, but RenderTarget is a protected member,
 * and DrawWidgetToRenderTarget (public) makes a new render target through the protected UpdateRenderTarget when
 * RenderTarget is null. So releasing is just forgetting the pointer (and the material's reference to it); the garbage
 * collector then frees the texture and its GPU memory.
 *
 * Why there is no empty frame on show: when the component becomes visible again (OnVisibilityChanged) and its render target
 * was released, it draws its widget into a fresh render target right there, in the same game-thread frame, before the
 * scene proxy is made again at the end of the frame. Without that, the stock component would wait for its first tick in
 * view, and the board would show the material's default texture for a frame.
 *
 * Use Show(Widget, bOn) from the owner's per-frame update in place of SetVisibility + SetTickMode: it does both, and it is
 * what notices that the component has been hidden long enough to release. It does no allocation per call.
 */
UCLASS(ClassGroup = Lyudmilovsk)
class LYUDMILOVSK_API ULyudWidgetComponent : public UWidgetComponent
{
	GENERATED_BODY()

public:
	/** How long a component must stay hidden before its render target is released, seconds. Long enough that a widget
	 *  flickering at the edge of its show distance (a cabin passing, the player walking along a platform) does not
	 *  free and remake a texture over and over, short enough that a station left behind gives its memory back soon. */
	static constexpr double ReleaseAfterSeconds = 30.0;

	/** Shows or hides the widget and turns its tick on or off with it. Called every frame by the owner: while the widget
	 *  stays hidden, this is what releases its render target after ReleaseAfterSeconds. */
	void SetShown(bool bOn);

	/** The same for any widget component: ULyudWidgetComponent goes through SetShown, a stock one gets only the
	 *  visibility and the tick mode (as the callers did before), so a caller need not care which one it holds. */
	static void Show(UWidgetComponent* Component, bool bOn);

	/** Redraws every RedrawSeconds and, once it has drawn, looks at that redraw clock only every TickSeconds instead of
	 *  every frame (0: every frame, the stock behaviour). For signs, labels and painted plates that change only with the
	 *  language: their component tick does nothing but find the redraw not due yet, so a slow tick draws the same frames
	 *  give or take TickSeconds. Until the first draw the tick stays at frame rate: the stock component draws only once it
	 *  has been rendered in the last half second, which a slow tick could miss, and a never-drawn board would then show
	 *  the material's default texture for up to TickSeconds. */
	void SetRedraw(float RedrawSeconds, float TickSeconds = 0.f);

	/** The same for any widget component: a stock one only gets its redraw time (it has no way to wait for its first draw,
	 *  so it keeps ticking every frame). */
	static void SetRedraw(UWidgetComponent* Component, float RedrawSeconds, float TickSeconds = 0.f);

	/** Frees the render target now if the component is hidden. Returns whether there was one to free. */
	bool ReleaseRenderTarget();

	/** Whether the component holds a render target at the moment. */
	bool HasRenderTarget() const { return RenderTarget != nullptr; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void OnVisibilityChanged() override;

private:
	/** The world time the component was last hidden at; negative while it is visible. */
	double HiddenSince = -1.0;
	/** Set when ReleaseRenderTarget dropped the render target, so the next show draws a new one at once. A component
	 *  that was never drawn keeps the stock behaviour (it draws on its first tick, after its Slate window is made). */
	bool bReleased = false;
	/** The tick interval SetRedraw asked for once the widget has drawn; 0 keeps the stock per-frame tick. */
	float StillTickInterval = 0.f;
};
