#include "OWMoleAnim.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AttributesRuntime.h"

namespace
{
	struct FOWMoleProxy : public FAnimInstanceProxy
	{
		using FAnimInstanceProxy::FAnimInstanceProxy;
		UAnimSequence* Seq = nullptr;
		float W = 0.f, At = 0.f, Pitch = 0.f;

		virtual void PreUpdate(UAnimInstance* I, float Dt) override
		{
			FAnimInstanceProxy::PreUpdate(I, Dt);
			const UOWMoleAnim* M = CastChecked<UOWMoleAnim>(I);
			Seq = M->Dig; W = M->DigW; At = M->DigAt; Pitch = M->DigPitch;
		}

		virtual bool Evaluate_WithRoot(FPoseContext& Out, FAnimNode_Base* Root) override
		{
			if (Root != GetRootNode() || !Seq || W < 0.005f) return false;
			EvaluateAnimationNode_WithRoot(Out, Root);
			const FBoneContainer& BC = Out.Pose.GetBoneContainer();
			FCompactPose Over; Over.SetBoneContainer(&BC);
			FBlendedCurve Cv; Cv.InitFrom(BC);
			UE::Anim::FStackAttributeContainer Ab;
			FAnimationPoseData D(Over, Cv, Ab);
			Seq->GetAnimationPose(D, FAnimExtractContext(double(At * Seq->GetPlayLength())));
			const FReferenceSkeleton& Rs = BC.GetReferenceSkeleton();
			TArray<float, TInlineAllocator<128>> Wt; Wt.SetNumZeroed(Out.Pose.GetNumBones());
			TArray<FQuat, TInlineAllocator<128>> Cs; Cs.SetNumUninitialized(Out.Pose.GetNumBones());
			for (const FCompactPoseBoneIndex B : Out.Pose.ForEachBoneIndex())
			{
				const int32 i = B.GetInt();
				const FCompactPoseBoneIndex P = BC.GetParentBoneIndex(B);
				const FName N = Rs.GetBoneName(BC.MakeMeshPoseIndex(B).GetInt());
				float w = P.IsValid() ? Wt[P.GetInt()] : 0.f, Turn = 0.f;
				if (N == TEXT("spine_02")) { w = 0.45f; Turn = 0.26f; }
				else if (N == TEXT("spine_03")) { w = 0.8f; Turn = 0.26f; }
				else if (N == TEXT("spine_04")) Turn = 0.26f;
				else if (N == TEXT("clavicle_l") || N == TEXT("clavicle_r")) w = 1.f;
				else if (N == TEXT("neck_01")) w = 0.2f;
				Wt[i] = w;
				FTransform& T = Out.Pose[B];
				if (w > 0.f) { const FTransform Was = T; T.Blend(Was, Over[B], w * W); }
				const FQuat Pq = P.IsValid() ? Cs[P.GetInt()] : FQuat::Identity;
				FQuat Q = Pq * T.GetRotation();
				if (Turn > 0.f)
				{
					// The arms go where the eyes do.
					Q = FQuat(FVector(1, 0, 0), FMath::DegreesToRadians(Pitch * Turn * W)) * Q;
					T.SetRotation((Pq.Inverse() * Q).GetNormalized());
				}
				Cs[i] = Q;
			}
			return true;
		}
	};
}

FAnimInstanceProxy* UOWMoleAnim::CreateAnimInstanceProxy() { return new FOWMoleProxy(this); }
