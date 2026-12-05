#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class USkeletalMesh;
class USkeletalMeshComponent;

/**
 * The few bones of a human body (SK_Human_Skeleton) the game thread reads every frame: the head (the look), the feet (their
 * ground traces), the hands and fingers (what they hold: a manner's prop, the snow pusher, a gamepad). Their mesh bone
 * indices are found once per skeletal mesh asset; asked by name, every read was a name lookup in the mesh's bones (and a
 * search of its sockets) per bone per body per frame.
 */
struct FLyudBodyBones
{
	enum EBone : uint8 { Head, FootL, FootR, HandL, HandR, MiddleL, MiddleR, ThumbL, ThumbR, PinkyL, PinkyR, Num };

	FLyudBodyBones()
	{
		for (int32& I : Index)
		{
			I = INDEX_NONE;
		}
	}
	static FName Name(EBone B);
	/** Finds the indices again if the component shows another mesh than last time (cheap otherwise). */
	void Refresh(const USkeletalMeshComponent* Mesh);
	/** Whether the mesh has the bone. Refreshes. */
	bool Has(const USkeletalMeshComponent* Mesh, EBone B)
	{
		Refresh(Mesh);
		return Index[B] != INDEX_NONE;
	}
	/** As Mesh->GetBoneLocation(Name(B)) (world): the origin for a bone the mesh lacks. Refreshes. */
	FVector Bone(const USkeletalMeshComponent* Mesh, EBone B);
	/** As Mesh->GetSocketLocation(Name(B)): a socket of the bone's name first, then the bone, then the component. Refreshes. */
	FVector Socket(const USkeletalMeshComponent* Mesh, EBone B);

private:
	TWeakObjectPtr<const USkeletalMesh> For;
	bool bFound = false;
	int32 Index[Num];
	/** Bones a socket of the same name stands for (GetSocketLocation would read the socket): asked by name as before. */
	uint32 SocketMask = 0;
};
