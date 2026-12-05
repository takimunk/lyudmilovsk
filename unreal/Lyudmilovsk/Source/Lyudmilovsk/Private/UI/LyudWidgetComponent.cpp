#include "UI/LyudWidgetComponent.h"

#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	/** The world's game time, or zero when the component is not in a world (it is then never shown or hidden). */
	double WorldNow(const UActorComponent* C)
	{
		const UWorld* World = C->GetWorld();
		return World ? World->GetTimeSeconds() : 0.0;
	}
}

void ULyudWidgetComponent::SetShown(bool bOn)
{
	if (IsVisible() != bOn)
	{
		// OnVisibilityChanged notes the time it was hidden at, or draws a released render target again before it is seen
		SetVisibility(bOn);
		SetTickMode(bOn ? ETickMode::Enabled : ETickMode::Disabled);
		return;
	}
	if (bOn || !RenderTarget)
	{
		return;
	}
	const double Now = WorldNow(this);
	if (HiddenSince < 0.0)
	{
		// hidden before it was ever shown through here (built hidden, or hidden by another path): count from now
		HiddenSince = Now;
	}
	else if (Now - HiddenSince > ReleaseAfterSeconds)
	{
		ReleaseRenderTarget();
	}
}

void ULyudWidgetComponent::Show(UWidgetComponent* Component, bool bOn)
{
	if (!Component)
	{
		return;
	}
	if (ULyudWidgetComponent* Own = Cast<ULyudWidgetComponent>(Component))
	{
		Own->SetShown(bOn);
	}
	else if (Component->IsVisible() != bOn)
	{
		Component->SetVisibility(bOn);
		Component->SetTickMode(bOn ? ETickMode::Enabled : ETickMode::Disabled);
	}
}

void ULyudWidgetComponent::SetRedraw(float RedrawSeconds, float TickSeconds)
{
	SetRedrawTime(RedrawSeconds);
	StillTickInterval = FMath::Max(TickSeconds, 0.f);
	if (StillTickInterval <= 0.f && PrimaryComponentTick.TickInterval != 0.f)
	{
		SetComponentTickInterval(0.f);
	}
}

void ULyudWidgetComponent::SetRedraw(UWidgetComponent* Component, float RedrawSeconds, float TickSeconds)
{
	if (ULyudWidgetComponent* Own = Cast<ULyudWidgetComponent>(Component))
	{
		Own->SetRedraw(RedrawSeconds, TickSeconds);
	}
	else if (Component)
	{
		Component->SetRedrawTime(RedrawSeconds);
	}
}

void ULyudWidgetComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (StillTickInterval <= 0.f)
	{
		return;
	}
	// A render target exists only once the widget has drawn into it (or a released one was drawn again on show): from then
	// on the slow tick, before that the frame rate, so the first draw comes the frame the board is first rendered.
	const float Want = RenderTarget ? StillTickInterval : 0.f;
	if (PrimaryComponentTick.TickInterval != Want)
	{
		SetComponentTickInterval(Want);
	}
}

bool ULyudWidgetComponent::ReleaseRenderTarget()
{
	// Only while hidden: a hidden primitive has no scene proxy, so nothing on the render thread draws with the texture we
	// are about to forget. (MarkRenderStateDirty below would make a visible one's proxy again without it anyway.)
	if (!RenderTarget || IsVisible())
	{
		return false;
	}
	// The dynamic material holds the render target as its SlateUI texture parameter: that reference would keep the
	// texture alive, so it goes first. The parameter falls back to the material's default texture, never seen while hidden.
	if (UMaterialInstanceDynamic* Material = GetMaterialInstance())
	{
		Material->SetTextureParameterValue(TEXT("SlateUI"), nullptr);
	}
	// The component's own reference is the last one: the garbage collector frees the texture and its GPU memory at its next
	// pass. The next DrawWidgetToRenderTarget makes a new one of the current draw size through UpdateRenderTarget.
	RenderTarget = nullptr;
	bReleased = true;
	MarkRenderStateDirty();
	return true;
}

void ULyudWidgetComponent::OnVisibilityChanged()
{
	Super::OnVisibilityChanged();
	if (!IsVisible())
	{
		HiddenSince = WorldNow(this);
		return;
	}
	HiddenSince = -1.0;
	if (bReleased && !RenderTarget)
	{
		bReleased = false;
		// Draw now, in this frame, into a new render target: the scene proxy is made again only at the end of the frame
		// (the visibility change marks the render state dirty), and the draw is queued on the render thread before that
		// frame's scene render, so the first frame the board is seen already has its picture. The stock path would wait
		// for a tick in view and show the material's default texture for one frame. With no Slate window (never drawn,
		// or released by the engine) this does nothing and the stock tick draws as usual.
		DrawWidgetToRenderTarget(0.f);
		// UpdateRenderTarget sets the material's SlateUI parameter when it makes a render target; set it here as well so
		// the board cannot be left on the default texture whatever the engine version does there.
		if (RenderTarget)
		{
			if (UMaterialInstanceDynamic* Material = GetMaterialInstance())
			{
				Material->SetTextureParameterValue(TEXT("SlateUI"), RenderTarget);
			}
		}
	}
}
