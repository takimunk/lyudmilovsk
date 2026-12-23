// Just enough of Unreal for the seabed's tile layout and commit (ULyudSeabedComponent::LayTile, CommitBed*, ...) to
// compile as they are: extract.py copies them out of LyudSeabed.cpp unchanged and sim.cpp builds them against this. The
// mock instanced mesh records what the renderer would be sent.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <tuple>
#include <utility>
#include <vector>

typedef int32_t int32; typedef int64_t int64; typedef uint32_t uint32; typedef uint64_t uint64; typedef uint8_t uint8;
#define INDEX_NONE (-1)
#define PI (3.1415926535897932f)
enum class EAllowShrinking { No, Yes };

template <typename T> struct TArray
{
	std::vector<T> V;
	int32 Num() const { return (int32)V.size(); }
	bool IsValidIndex(int32 I) const { return I >= 0 && I < Num(); }
	int32 Add(const T& X) { V.push_back(X); return Num() - 1; }
	void Reset() { V.clear(); }
	void SetNum(int32 N) { V.resize(N); }
	void SetNum(int32 N, EAllowShrinking) { V.resize(N); }
	void Sort() { std::sort(V.begin(), V.end()); }
	T& operator[](int32 I) { if (!IsValidIndex(I)) { std::fprintf(stderr, "TArray index %d of %d\n", I, Num()); std::abort(); } return V[I]; }
	const T& operator[](int32 I) const { return const_cast<TArray*>(this)->operator[](I); }
	auto begin() { return V.begin(); } auto end() { return V.end(); }
	auto begin() const { return V.begin(); } auto end() const { return V.end(); }
};

template <typename K, typename T> struct TPair { K Key; T Value; };
/** A map with UE's interface; its element addresses stay put (std::map), its order is not UE's (the commit needs none). */
template <typename K, typename T> struct TMap
{
	std::map<K, TPair<K, T>> M;
	struct It
	{
		typename std::map<K, TPair<K, T>>::iterator I;
		TPair<K, T>& operator*() { return I->second; }
		It& operator++() { ++I; return *this; }
		bool operator!=(const It& O) const { return I != O.I; }
	};
	It begin() { return { M.begin() }; } It end() { return { M.end() }; }
	T* Find(const K& Key) { auto F = M.find(Key); return F == M.end() ? nullptr : &F->second.Value; }
	const T* Find(const K& Key) const { auto F = M.find(Key); return F == M.end() ? nullptr : &F->second.Value; }
	T& Add(const K& Key) { TPair<K, T>& P = M[Key]; P.Key = Key; P.Value = T(); return P.Value; }
	T& Add(const K& Key, const T& Value) { TPair<K, T>& P = M[Key]; P.Key = Key; P.Value = Value; return P.Value; }
	void Remove(const K& Key) { M.erase(Key); }
	void Reset() { M.clear(); }
	int32 Num() const { return (int32)M.size(); }
};

struct FIntPoint
{
	int32 X = 0, Y = 0;
	FIntPoint() {}
	FIntPoint(int32 InX, int32 InY) : X(InX), Y(InY) {}
	bool operator<(const FIntPoint& O) const { return X != O.X ? X < O.X : Y < O.Y; }
	bool operator==(const FIntPoint& O) const { return X == O.X && Y == O.Y; }
	bool operator!=(const FIntPoint& O) const { return !(*this == O); }
};
struct FVector2D
{
	double X = 0, Y = 0;
	FVector2D() {}
	FVector2D(double InX, double InY) : X(InX), Y(InY) {}
	bool operator<(const FVector2D& O) const { return X != O.X ? X < O.X : Y < O.Y; }
	static double DistSquared(const FVector2D& A, const FVector2D& B) { return (A.X - B.X) * (A.X - B.X) + (A.Y - B.Y) * (A.Y - B.Y); }
};
struct FVector
{
	double X = 0, Y = 0, Z = 0;
	FVector() {}
	FVector(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}
	explicit FVector(double D) : X(D), Y(D), Z(D) {}
	FVector operator+(const FVector& O) const { return FVector(X + O.X, Y + O.Y, Z + O.Z); }
};
struct FRotator
{
	double Pitch = 0, Yaw = 0, Roll = 0;
	FRotator() {}
	FRotator(double P, double Y, double R) : Pitch(P), Yaw(Y), Roll(R) {}
};
struct FTransform
{
	FRotator R; FVector T; FVector S = FVector(1.0);
	FTransform() {}
	FTransform(const FRotator& InR, const FVector& InT, const FVector& InS) : R(InR), T(InT), S(InS) {}
	std::tuple<double, double, double, double, double, double, double, double, double> Key() const
	{
		return std::make_tuple(T.X, T.Y, T.Z, R.Pitch, R.Yaw, R.Roll, S.X, S.Y, S.Z);
	}
	bool operator==(const FTransform& O) const { return Key() == O.Key(); }
};

struct FMath
{
	template <typename T> static T Square(T A) { return A * A; }
	template <typename T> static T Max(T A, T B) { return A > B ? A : B; }
	template <typename T> static T Min(T A, T B) { return A < B ? A : B; }
	template <typename T> static T Clamp(T X, T A, T B) { return X < A ? A : X > B ? B : X; }
	template <typename T> static T Lerp(T A, T B, T Alpha) { return A + Alpha * (B - A); }
	template <typename T> static T SmoothStep(T A, T B, T X)
	{
		if (X < A) return 0;
		if (X >= B) return 1;
		const T F = (X - A) / (B - A);
		return F * F * (T(3) - T(2) * F);
	}
	static int32 FloorToInt(double V) { return (int32)std::floor(V); }
	static int32 CeilToInt(double V) { return (int32)std::ceil(V); }
	static float FloorToFloat(float V) { return std::floor(V); }
	static double Sqrt(double V) { return std::sqrt(V); }
	static float Cos(float V) { return std::cos(V); }
	static float Sin(float V) { return std::sin(V); }
};

/** The mock component: its instances' transforms, and what was sent. */
struct UStaticMesh {};
struct UInstancedStaticMeshComponent
{
	std::vector<FTransform> Inst;
	static bool bSwapRemove;        // RemoveInstance swaps the last into the hole, or shifts the rest down (UE's ISM)
	int64 Sent = 0, Clears = 0, Dirty = 0;
	int32 GetInstanceCount() const { return (int32)Inst.size(); }
	void ClearInstances() { Clears++; Inst.clear(); }
	void AddInstances(const TArray<FTransform>& Xfs, bool, bool, bool) { for (const FTransform& X : Xfs) Inst.push_back(X); Sent += Xfs.Num(); }
	bool UpdateInstanceTransform(int32 I, const FTransform& X, bool, bool bDirty, bool) { Inst.at(I) = X; Sent++; Dirty += bDirty; return true; }
	bool RemoveInstance(int32 I)
	{
		Sent++;
		if (bSwapRemove) { Inst.at(I) = Inst.back(); Inst.pop_back(); }
		else Inst.erase(Inst.begin() + I);
		return true;
	}
	void MarkRenderStateDirty() { Dirty++; }
};
template <typename T> struct TObjectPtr
{
	T* P = nullptr;
	TObjectPtr() {}
	TObjectPtr(T* In) : P(In) {}
	T* Get() const { return P; }
	T* operator->() const { return P; }
	operator T*() const { return P; }
};
template <typename To, typename From> To* Cast(From* P) { return static_cast<To*>(P); }

/** The sea: a coast with the tidal flat, sand, reefs; a tide; ground that may not be there yet (streaming). */
struct ALyudSea
{
	float TideCm = 0.f;
	int32 MissingUntil = 0;          // GroundZ fails over X > MissingX before this commit
	double MissingX = 0.0;
	static int32 GCommit;
	static double Ground(double X, double Y)
	{
		// the bed rises north to the flat and the beach; ridges and hollows on it
		return -1600.0 + Y * 0.045 + 180.0 * std::sin(X * 0.0011) * std::cos(Y * 0.0009) + 60.0 * std::sin(X * 0.0047 + Y * 0.0031);
	}
	float DatumZ() const { return 0.f; }
	float SeaLevel() const { return DatumZ() + TideCm; }
	float LowWaterZ() const { return DatumZ() - 450.f; }
	float DepthAtLevel(const FVector& P, float WaterZ) const { return float(WaterZ - Ground(P.X, P.Y)); }
	float GroundZ(double X, double Y, bool& bOk) const
	{
		bOk = !(GCommit < MissingUntil && X > MissingX);
		return bOk ? float(Ground(X, Y)) : 0.f;
	}
};
/** The terrain's sea stones: reefs in bands. */
struct ULyudTerrainMask
{
	float GetSeaStone(const FVector& P) const
	{
		const double V = std::sin(P.X * 0.0007 + 1.3) * std::sin(P.Y * 0.0005) + 0.3 * std::sin(P.X * 0.003);
		return float(FMath::Clamp((V - 0.35) * 3.0, 0.0, 1.0));
	}
};
