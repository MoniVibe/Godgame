#include "AnimalMotion.h"

namespace AnimalSkin
{
void FRig::Bind(FMesh&& Rest)
{
    *this={};
    Surface=MoveTemp(Rest);
    const auto& Bones=Surface.Bones;
    for(V Point:Surface.Points)Bounds+=Point;
    Length=Bounds.GetSize().X;
    for(int I=0;I<Bones.Num();I++){
        if(Bones[I].Region!=ERegion::Leg)continue;
        int End=I+1;
        while(End<Bones.Num()&&Bones[End].Parent==End-1&&Bones[End].Region==ERegion::Leg)End++;
        Legs.Add({I,End-I,0,float(Bones[I].At.Y<0),0,FLT_MAX});
        Height+=Bones[I].At.Z;
        I=End-1;
    }
    if(Legs.IsEmpty())return;
    Height/=Legs.Num();
    for(int I=0;I<Legs.Num();I++){
        auto& L=Legs[I];
        L.Front=1.f-float(I/2)/FMath::Max(1,Legs.Num()/2-1);
        L.Offset=float((I/2)%2)*.5f;
    }
    // Seed only the soles. Walk the mesh along connected skin and stop at the
    // body. A nearby tail, feeler or other foot must never be attracted in air.
    Bindings.SetNum(Surface.Points.Num());
    const auto& Tri=Surface.Indices;
    TArray<TArray<int,TInlineAllocator<8>>> Links;
    Links.SetNum(Bindings.Num());
    for(int I=0;I<Tri.Num();I+=3)for(int J=0;J<3;J++)Links[Tri[I+J]].Add(Tri[I+(J+1)%3]);
    const int Passes=FMath::Clamp(Bindings.Num()/Motion.VerticesPerPass,Motion.MinPasses,Motion.MaxPasses);
    for(int Limb=0;Limb<Legs.Num();Limb++){
        auto& L=Legs[Limb];
        const V Toe=Bones[L.First+L.Count-1].At;
        const float Reach=Bones[L.First].At.Z;
        const float Radius=FMath::Max(Reach*Motion.ToeRadius,Bones[L.First+L.Count-2].Radius*2);
        int Seed=-1;
        for(int I=0;I<Bindings.Num();I++){
            V P=Surface.Points[I];
            if(P.Y*Toe.Y>0&&(P-Toe).Size()<Radius&&P.Z<L.Floor){L.Floor=P.Z;Seed=I;}
        }
        if(Seed<0)continue;
        TArray<int> Queue;
        TArray<float> Weight,Next;
        Weight.SetNumZeroed(Bindings.Num());
        Weight[Seed]=1;Queue.Add(Seed);
        for(int Step=0;Step<Queue.Num();Step++){
            for(int I:Links[Queue[Step]]){
                const V P=Surface.Points[I];
                if(Weight[I]>0||P.Z>=Reach*Motion.BlendEnd)continue;
                int Closest=Limb;
                float Best=FLT_MAX;
                for(int J=0;J<Legs.Num();J++){
                    const auto& Other=Legs[J];
                    for(int K=1;K<Other.Count;K++){
                        const auto& B=Bones[Other.First+K];
                        const V A=Bones[Other.First+K-1].At,D=B.At-A;
                        float T=FMath::Clamp(((P-A)|D)/FMath::Max(UE_SMALL_NUMBER,D.SizeSquared()),0.f,1.f);
                        const float Gap=(P-A-T*D).Size()-B.Radius;
                        if(Gap<Best){Best=Gap;Closest=J;}
                    }
                }
                if(Closest!=Limb||Best>Radius)continue;
                Weight[I]=1;
                Queue.Add(I);
            }
        }
        // Smooth only the division between adjacent muscles, never the height
        // coordinate. Keep the entire ground patch rigid during stance.
        Next=Weight;
        for(int Pass=0;Pass<Passes;Pass++){
            for(int I=0;I<Weight.Num();I++){
                if(Surface.Points[I].Z<Reach*Motion.Pin||Surface.Points[I].Z>Reach)continue;
                float Sum=0;
                for(int J:Links[I])Sum+=Weight[J];
                Next[I]=(Sum+Weight[I])/(Links[I].Num()+1);
            }
            Swap(Weight,Next);
        }
        for(int I=0;I<Weight.Num();I++){
            if(Weight[I]<.0001f)continue;
            const float H=(Surface.Points[I].Z-L.Floor)/Reach;
            const float T=1-FMath::SmoothStep(Motion.Pin,Motion.BlendEnd,H);
            auto& W=Bindings[I];
            W.Strength+=Weight[I]*T;
            W.Influences.Add({Limb,Weight[I],T});
        }
    }
    for(int I=0;I<Tri.Num();I+=3){
        const int A=Tri[I],B=Tri[I+1],C=Tri[I+2];
        const auto& P=Surface.Points;
        if(FMath::Max3(P[A].Z,P[B].Z,P[C].Z)<Height*.2f||
           FMath::Max3(Bindings[A].Strength,Bindings[B].Strength,Bindings[C].Strength)<.0001f)continue;
        const V N=(P[B]-P[A])^(P[C]-P[A]);
        if(N.SizeSquared()>UE_SMALL_NUMBER)Sockets.Add({A,B,C,N.GetSafeNormal(),N.Size(),
            P[A].Z>Height*.16f,P[B].Z>Height*.16f,P[C].Z>Height*.16f});
    }
}

float FRig::Pose(const FGait& G,float Cycle,TArray<FVertex>& Skin,TArray<FContact>* Contacts) const
{
    constexpr float Tau=2.f*UE_PI;
    const float Angle=Cycle*Tau;
    const bool Sprint=G.Duty<.5f;
    const float Bob=Height*G.Heave*(Sprint?-FMath::Sin(Angle*2):FMath::Cos(Angle*2));
    const float Sway=G.Sway*Height*FMath::Sin(Angle);
    const V Body(0,Sway,Bob-Height*G.Lower);
    const float Travel=Height*G.Stride;
    struct FLegPose {V Knee,Foot;float Plant;};
    TArray<FLegPose,TInlineAllocator<12>> Pose;
    if(Contacts)Contacts->Reset();
    for(const auto& L:Legs){
        const float Offset=Legs.Num()>4?L.Offset+L.Side*.5f:
            Sprint?L.Front*.5f+L.Side*Motion.RunLead:L.Front*Motion.WalkLead+L.Side*.5f;
        float Phase=FMath::Frac(Cycle+Offset);
        float X=Travel*(Phase-.5f*G.Duty),Lift=0;
        if(Phase>G.Duty){
            float U=(Phase-G.Duty)/(1-G.Duty);
            X-=Travel*FMath::SmoothStep(0.f,1.f,U);
            Lift=G.Lift*Height*FMath::Square(FMath::Sin(UE_PI*U));
        }
        V Foot(X,Lift*(L.Side>0?-1.f:1.f)*Motion.SwingWidth*(1-L.Front),Lift-L.Floor);
        if(G.Lower>0){
            Foot.X+=Height*Motion.BedReach*(1-2*L.Front);
            Foot.Y+=Height*Motion.BedSpread*(1-2*L.Side);
        }
        // Bend the two segments in their rest plane. Keep a firm floor target
        // when the shoulder rises past full extension, softening the reach.
        const V Root=Surface.Bones[L.First].At;
        const V Mid=Surface.Bones[L.First+(L.Count-2)/2].At;
        const V End=Surface.Bones[L.First+L.Count-2].At;
        const V Base=End-Root;
        const V Delta=Base+Foot-Body;
        const float F=((Mid-Root)|Base)/Base.SizeSquared();
        const V Bend=(Mid-Root)-Base*F;
        const float Amount=FMath::Sqrt(FMath::Max(.18f*Bend.SizeSquared(),Bend.SizeSquared()+
            F*(1-F)*(Base.SizeSquared()-Delta.SizeSquared())));
        const V Curve=(Bend-Delta*((Bend|Delta)/Delta.SizeSquared())).GetSafeNormal()*Amount;
        Pose.Add({Body+F*Delta+Curve+Root-Mid,Foot,Phase<=G.Duty?Phase:-1});
    }
    Skin.SetNumUninitialized(Surface.Points.Num());
    const float Rear=Surface.Bones[1].At.X;
    for(int I=0;I<Skin.Num();I++){
        const V P=Surface.Points[I];
        V Move=Body;
        const float Tail=FMath::SmoothStep(Rear,Bounds.Max.X,P.X);
        if(Legs.IsEmpty()){
            const float Along=(P.X-Bounds.Min.X)/Length;
            const float Amplitude=Length*(.01f+G.Stride*.064f);
            Move.Y+=Amplitude*(.08f+.92f*Along*Along)*FMath::Sin(Angle-Along*5);
            Move.Z+=Amplitude*.14f*FMath::Cos(Angle);
        }else{
            const auto& W=Bindings[I];
            Move.Y+=Tail*Length*(G.Sway+.017f)*FMath::Sin(Angle-Tail*2);
            Move.Z+=Height*G.Heave*(.5f-(P.X-Bounds.Min.X)/Length)*FMath::Cos(Angle);
            const V Trunk=Move;
            for(const auto& Influence:W.Influences){
                const auto& M=Pose[Influence.Limb];
                const float T=Influence.Along;
                V Bend=M.Knee-(Body+M.Foot)*.5f;
                Bend.Z=0;
                const V Offset=(M.Foot-Trunk)*T+Bend*(4*T*(1-T)*Motion.Flex);
                Move+=Offset*Influence.Weight;
                if(Contacts&&M.Plant>=0&&P.Z<=Legs[Influence.Limb].Floor+.02f)
                    Contacts->Add({Influence.Limb,I,Travel*M.Plant});
            }
        }
        // Broad tails and low chests reach the floor before the shoulders
        // finish folding. Ease that tissue into contact without moving the paws.
        if(G.Lower>0&&Move.Z<0&&P.Z+Move.Z<Height*Motion.Pin){
            const float Band=Height*Motion.Pin;
            const float Gap=P.Z+Move.Z;
            Move.Z=FMath::Min(P.Z,Band*Band/(2*Band-Gap))-P.Z;
        }
        Skin[I]={P+Move,V::ZeroVector};
    }
    // Project compressed joint triangles back onto their rest tangent planes
    // with equal and opposite corrections. Contacts never enter this solve.
    for(int Pass=0;Pass<Motion.ConstraintPasses+Motion.AreaPasses;Pass++){
        bool Changed=false;
        for(const auto& S:Sockets){
            auto& A=Skin[S.A].Point;
            auto& B=Skin[S.B].Point;
            auto& C=Skin[S.C].Point;
            V E=B-A,F=C-A;
            // Resolve projected folds first. Then allow rotation and preserve
            // area in the deformed plane, including nearly edge-on triangles.
            V Axis=S.Normal;
            const V Current=E^F;
            const float Minimum=S.Area*Motion.SocketArea;
            if(Pass>=Motion.ConstraintPasses){
                if(Current.SizeSquared()>=Minimum*Minimum)continue;
                if(Current.SizeSquared()>UE_SMALL_NUMBER)Axis=Current.GetSafeNormal();
            }
            const float Missing=Minimum-(Current|Axis);
            if(Missing<=Minimum*.001f)continue;
            V DB=F^Axis,DC=Axis^E,DA=-DB-DC;
            if(!S.MoveA)DA=V::ZeroVector;
            if(!S.MoveB)DB=V::ZeroVector;
            if(!S.MoveC)DC=V::ZeroVector;
            const float Scale=Missing/FMath::Max(UE_SMALL_NUMBER,DA.SizeSquared()+DB.SizeSquared()+DC.SizeSquared());
            A+=DA*Scale;B+=DB*Scale;C+=DC*Scale;Changed=true;
        }
        if(!Changed)break;
    }
    for(int I=0;I<Surface.Indices.Num();I+=3){
        auto& A=Skin[Surface.Indices[I]];
        auto& B=Skin[Surface.Indices[I+1]];
        auto& C=Skin[Surface.Indices[I+2]];
        V N=(B.Point-A.Point)^(C.Point-A.Point);
        A.Normal+=N;B.Normal+=N;C.Normal+=N;
    }
    for(auto& Vertex:Skin)Vertex.Normal.Normalize();
    return Travel*Cycle;
}
}
