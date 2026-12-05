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

	/** double helpers. */
	namespace D
	{
		inline double Clamp(double V, double A, double B) { return V < A ? A : (V > B ? B : V); }
		inline double Clamp01(double X) { return X < 0.0 ? 0.0 : (X > 1.0 ? 1.0 : X); }
		inline double Lerp(double A, double B, double T) { return A + (B - A) * T; }
		/** Smoothstep of X between the edges A and B. */
		inline double Smooth(double A, double B, double X)
		{
			const double T = Clamp01((X - A) / (B - A));
			return T * T * (3.0 - 2.0 * T);
		}
	}

	/** Integer hash mixers. */
	namespace U32
	{
		/** A 32-bit integer finaliser (lowbias32). */
		inline uint32_t Hash(uint32_t X)
		{
			X ^= X >> 16;
			X *= 0x7feb352du;
			X ^= X >> 15;
			X *= 0x846ca68bu;
			X ^= X >> 16;
			return X;
		}
	}

	/** Month masks: bit I-1 set for month I (1..12). */
	namespace Months
	{
		constexpr uint16_t AllYear = 0xFFF;
		constexpr uint16_t M(int A, int B)   // months A..B (1-based, wrapping)
		{
			uint16_t R = 0;
			for (int I = A;; I = I % 12 + 1)
			{
				R |= uint16_t(1u << (I - 1));
				if (I == B) break;
			}
			return R;
		}
	}
}
