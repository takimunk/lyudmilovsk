#pragma once

// Small math helpers shared by the engine-free model files (plain C++17, std only: the host suites in tools/*/run.sh
// build them without Unreal). A model file pulls in only the helpers it used to define itself, by name, with a
// using-declaration in its own (anonymous) namespace, so its calls and their overloads stay as they were:
//     #include "../Common/LyudModelMath.h"
//     namespace { using LyudModelMath::F::Clamp; }
// Each helper is the exact expression of the copies it replaced; keep them so (no reordering: float results must not
// change). Variants that differ in any way (another clamp, another argument name) stay in their own files.

#include <cstdint>

namespace LyudModelMath
{
	/** float helpers. */
	namespace F
	{
		inline float Clamp(float V, float A, float B) { return V < A ? A : (V > B ? B : V); }
		inline float Clamp01(float V) { return V < 0.f ? 0.f : (V > 1.f ? 1.f : V); }
		inline float Lerp(float A, float B, float T) { return A + (B - A) * T; }
		/** Smoothstep of T clamped to 0..1. */
		inline float Smooth(float T) { T = Clamp(T, 0.f, 1.f); return T * T * (3.f - 2.f * T); }
	}

	/** float smoothstep between two edges (its own namespace: some files have another three-float Smooth). */
	namespace FEdge
	{
		inline float Smooth(float E0, float E1, float V)
		{
			const float T = F::Clamp((V - E0) / (E1 - E0), 0.f, 1.f);
			return T * T * (3.f - 2.f * T);
		}
	}
}
