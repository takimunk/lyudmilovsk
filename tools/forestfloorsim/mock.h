// Just enough of Unreal for the forest floor's commit code (AForestFloor::CommitKind*, ReleaseCellKind) to compile as it
// is: run.sh copies those functions out of ForestFloor.cpp unchanged and builds them against this. A mock HISM records
// what the renderer would be sent.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <utility>
#include <vector>

typedef int32_t int32; typedef int64_t int64; typedef uint32_t uint32; typedef uint64_t uint64; typedef uint8_t uint8; typedef uint16_t uint16;
#define INDEX_NONE (-1)
enum class EAllowShrinking { No, Yes };

template <typename T> struct TArray
{
	std::vector<T> V;
	int32 Num() const { return (int32)V.size(); }
	bool IsEmpty() const { return V.empty(); }
	bool IsValidIndex(int32 I) const { return I >= 0 && I < Num(); }
	int32 Add(const T& X) { V.push_back(X); return Num() - 1; }
	void Append(const TArray& O) { V.insert(V.end(), O.V.begin(), O.V.end()); }
	void Reset() { V.clear(); }
	void Empty() { V.clear(); V.shrink_to_fit(); }
	void SetNumZeroed(int32 N) { V.resize(N, T()); }
	void SetNum(int32 N, EAllowShrinking) { V.resize(N); }
	void Sort() { std::sort(V.begin(), V.end()); }
	T& operator[](int32 I) { if (!IsValidIndex(I)) { std::fprintf(stderr, "TArray index %d of %d\n", I, Num()); std::abort(); } return V[I]; }
	const T& operator[](int32 I) const { return const_cast<TArray*>(this)->operator[](I); }
	T* GetData() { return V.data(); }
	auto begin() { return V.begin(); } auto end() { return V.end(); }
	auto begin() const { return V.begin(); } auto end() const { return V.end(); }
};
// std::vector<bool> has no addressable elements; the floor's TArray<bool> is only indexed and zeroed
template <> struct TArray<bool>
{
	std::vector<char> V;
	int32 Num() const { return (int32)V.size(); }
	void Reset() { V.clear(); }
	void SetNumZeroed(int32 N) { V.assign(N, 0); }
	char& operator[](int32 I) { return V.at(I); }
};

template <typename K, typename T> struct TPair { K Key; T Value; };
/** Insertion-ordered map: stable element addresses between inserts, like the commit needs (it never inserts). */
template <typename K, typename T> struct TMap
{
	std::vector<TPair<K, T>*> Items;
	std::map<K, size_t> Index;
	~TMap() { Reset(); }
	struct It { typename std::vector<TPair<K, T>*>::iterator I; TPair<K, T>& operator*() { return **I; } It& operator++() { ++I; return *this; } bool operator!=(const It& O) const { return I != O.I; } };
	It begin() { return { Items.begin() }; } It end() { return { Items.end() }; }
	T* Find(const K& Key) { auto F = Index.find(Key); return F == Index.end() ? nullptr : &Items[F->second]->Value; }
	bool Contains(const K& Key) const { return Index.count(Key) != 0; }
	T& Add(const K& Key, const T& Value) { Index[Key] = Items.size(); Items.push_back(new TPair<K, T>{ Key, Value }); return Items.back()->Value; }
	T& FindOrAdd(const K& Key) { if (T* F = Find(Key)) return *F; return Add(Key, T()); }
	void Remove(const K& Key)
	{
		auto F = Index.find(Key); if (F == Index.end()) return;
		const size_t I = F->second; delete Items[I]; Index.erase(F);
		Items.erase(Items.begin() + I);
		for (auto& P : Index) if (P.second > I) P.second--;
	}
	void Reset() { for (auto* P : Items) delete P; Items.clear(); Index.clear(); }
	int32 Num() const { return (int32)Items.size(); }
};

struct FIntPoint { int32 X = 0, Y = 0; FIntPoint() {} FIntPoint(int32 InX, int32 InY) : X(InX), Y(InY) {} bool operator<(const FIntPoint& O) const { return X != O.X ? X < O.X : Y < O.Y; } };
struct FVector3f { float X = 0, Y = 0, Z = 0; };
struct FVector2D { double X = 0, Y = 0; };
struct FVector
{
	double X = 0, Y = 0, Z = 0;
	FVector() {} FVector(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}
	explicit FVector(const FVector3f& V) : X(V.X), Y(V.Y), Z(V.Z) {}
	explicit FVector(double D) : X(D), Y(D), Z(D) {}
	static double DistSquared2D(const FVector& A, const FVector& B) { return (A.X - B.X) * (A.X - B.X) + (A.Y - B.Y) * (A.Y - B.Y); }
};
struct FTransform3f { FVector3f Loc; float Yaw = 0; FVector3f GetLocation() const { return Loc; } };
struct FTransform { FVector3f Loc; float Yaw = 0; FTransform() {} explicit FTransform(const FTransform3f& T) : Loc(T.Loc), Yaw(T.Yaw) {} };
template <typename T> struct TArrayView { const T* P; int32 N; };
inline TArrayView<const float> MakeArrayView(const float* P, int32 N) { return { P, N }; }

struct FMath
{
	template <typename T> static T Square(T A) { return A * A; }
	template <typename T> static T Max(T A, T B) { return A > B ? A : B; }
	template <typename T> static T Min(T A, T B) { return A < B ? A : B; }
	template <typename T> static T Max3(T A, T B, T C) { return Max(Max(A, B), C); }
	template <typename T> static T Abs(T A) { return A < 0 ? -A : A; }
};

/** The mock component: instance transforms and custom data, and what was sent. */
struct UStaticMesh {};
struct UHierarchicalInstancedStaticMeshComponent
{
	struct FInst { FTransform Xf; float Custom[2] = { 0, 0 }; };
	std::vector<FInst> Inst;
	static bool bSwapRemove;        // RemoveInstance swaps the last into the hole (old HISM) or shifts (ISM)
	int64 Sent = 0, Dirty = 0, Clears = 0;
	int32 GetInstanceCount() const { return (int32)Inst.size(); }
	void ClearInstances() { Clears++; Inst.clear(); }
	void AddInstances(const TArray<FTransform>& Xfs, bool, bool, bool) { for (const FTransform& X : Xfs) Inst.push_back({ X }); Sent += Xfs.Num(); }
	int32 AddInstance(const FTransform& X, bool) { Inst.push_back({ X }); Sent++; return (int32)Inst.size() - 1; }
	bool UpdateInstanceTransform(int32 I, const FTransform& X, bool, bool, bool) { Inst.at(I).Xf = X; Sent++; return true; }
	bool SetCustomData(int32 I, TArrayView<const float> D, bool) { for (int32 J = 0; J < D.N; J++) Inst.at(I).Custom[J] = D.P[J]; return true; }
	bool RemoveInstance(int32 I)
	{
		Sent++;
		if (bSwapRemove) { Inst.at(I) = Inst.back(); Inst.pop_back(); }
		else Inst.erase(Inst.begin() + I);
		return true;
	}
	void MarkRenderStateDirty() { Dirty++; }
};

struct FWinterNow { float LevelCm = 0; };
struct ULyudWinterSubsystem
{
	float Level = 0;
	static ULyudWinterSubsystem* GWinter;
	static const ULyudWinterSubsystem* Get(const void*) { return GWinter; }
	bool IsReady() const { return true; }
	FWinterNow GetNow() const { return { Level }; }
	/** Drifts: deeper in some places than others. */
	float GetSnowDepthAt(const FVector& At) const { return Level * (0.6f + 0.8f * (float)(0.5 + 0.5 * std::sin(At.X * 0.0031 + At.Y * 0.0017))); }
};

struct FCVar { int32 Value = 1; int32 GetValueOnGameThread() const { return Value; } };
extern FCVar CVarFloorIncremental;
