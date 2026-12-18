#include "AnimalSkin.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "MeshSimplification.h"

namespace AnimalSkin
{
using namespace Primordial;
struct FSweep
{
    int Start,Count;
    V Aspect;
};
static float Expression(const FStrand& Row,const FSpecimen& A)
{
    const auto& G=A.Anatomy;
    const auto& Root=G.Spine[Row.Socket];
    switch(Row.Region){
    case ERegion::Foot:
    case ERegion::Leg:return Root.Bears(EPart::Foot)?1.f:0.f;
    case ERegion::Shell:return A.Plate;
    case ERegion::Eye:return G.Regressed||!Root.Bears(EPart::Eye)?0.f:G.Lens;
    case ERegion::Crown:return A.Build.Crown;
    case ERegion::Feelers:return A.Whiskers*G.Feeler;
    case ERegion::Fin:return Root.Bears(EPart::Fin)?G.FinLength:0.f;
    case ERegion::Claw:return G.Claw;
    default:return 1.f;
    }
}

static bool Resolve(const FFamily& Family,const FSpecimen& A,FMesh& Mesh,TArray<FSweep>& Sweeps,FString& Error)
{
    const auto& G=A.Anatomy;
    const auto& Response=BodyResponse;
    if(!(G.Length>0&&G.Girth>0)||!(A.Shape>=0&&A.Shape<=1)||G.Count<2||G.Count>FBodyRules::MaxSegments||
        Family.Strands.IsEmpty()||Family.Strands[0].Region!=ERegion::Axis||
        Family.Strands[0].Low.Num()!=G.Count||!(Family.MaxSupport>=Family.MinSupport&&Family.MinSupport>0)){
        Error=FString::Printf(TEXT("%s / %s invalid spine or shape range"),A.Name,Family.Name);return false;
    }
    for(int S=0;S<Family.Strands.Num();S++){
        const auto& Row=Family.Strands[S];
        if(Row.Low.Num()<2||(!Row.High.IsEmpty()&&Row.High.Num()!=Row.Low.Num())||
            !(Row.BudAt>=0&&Row.BudAt<1)||(Row.Region==ERegion::Crown&&!Family.Strands[0].High.IsValidIndex(Row.Socket))||
            !(Row.Width>0&&Row.Depth>0)||Row.Socket<0||Row.Socket>=G.Count){
            Error=FString::Printf(TEXT("%s / %s strand %d invalid socket, radii or joint count"),A.Name,Family.Name,S);return false;
        }
        float Growth=Expression(Row,A);
        if(Family.Terrestrial&&Row.Region==ERegion::Fin)Growth*=A.Build.Fin;
        if(Row.Region==ERegion::Crown||Row.Region==ERegion::Fin)
            Growth=FMath::Max(0.f,Growth-Response.BudThreshold)/(1-Response.BudThreshold);
        if(!FMath::IsFinite(Growth)||Growth<0||Growth>BodyRules.MaxOrgan){
            Error=FString::Printf(TEXT("%s strand %d invalid growth"),A.Name,S);return false;
        }
        if(Growth==0||(Row.BudAt>0&&Growth<=Row.BudAt))continue;
        const bool Limb=Row.Region==ERegion::Leg;
        const float Load=FMath::Clamp(G.Girth/FMath::Sqrt(Response.LoadBase+Response.LoadLeg*A.Build.Leg),Family.MinSupport,Family.MaxSupport);
        for(int Side=0;Side<=int(Row.Paired);Side++){
            const int Start=Mesh.Bones.Num();
            const V Origin=S?Mesh.Bones[Row.Socket].At:V::ZeroVector;
            for(int I=0;I<Row.Low.Num();I++){
                const auto& U=Row.Low[I];
                const auto& B=Row.High.IsEmpty()?U:Row.High[I];
                const float T=float(I)/(Row.Low.Num()-1);
                V At=FMath::Lerp(V(U.X,U.Y,U.Z),V(B.X,B.Y,B.Z),A.Shape);
                if(Side){At.Y=-At.Y;At.X+=Row.Stagger*(Row.Region==ERegion::Foot?1.f:FMath::SmoothStep(0.f,.8f,T));}
                At.X*=G.Length;
                if(Row.Region==ERegion::Crown){
                    // Crown rest coordinates are relative to the tall skull limit.
                    const auto& Skull=Family.Strands[0].High[Row.Socket];
                    At+=V(Origin.X-G.Length*Skull.X,0,Origin.Z-Skull.Z);
                }else if(Family.Terrestrial){
                    At.Z+=FMath::SmoothStep(Response.PawTop,Response.Shoulder,At.Z)*Response.LegTravel*(A.Build.Leg-.5f);
                }else At.Z*=.8f+.4f*A.Build.Leg;
                float R=FMath::Lerp(U.R,B.R,A.Shape);
                if(!S)R*=G.Girth*G.Spine[I].Radius;
                if(Family.Terrestrial&&(Row.Region==ERegion::Axis||Row.Region==ERegion::Muscle))
                    R*=Response.Narrow+Response.CoatBulk*A.Build.Coat;
                if(Limb)R*=FMath::Lerp(Load,FMath::Max(Family.MinSupport,Load-.2f*A.Build.Leg),T);
                if(Row.Region==ERegion::Jaw){
                    R*=Response.JawBase+Response.JawBulk*A.Build.Jaw;
                    At.X=FMath::Lerp(Origin.X,At.X,Response.JawBase+Response.JawLength*A.Build.Jaw);
                }
                if(Growth!=1){
                    At=Origin+(At-Origin)*Growth;R*=FMath::Sqrt(Growth);
                }
                if(Row.Region==ERegion::Crown){
                    // Lateral buds use the same beam coordinates at their root.
                    // Each distal fork needs additional growth before it opens.
                    if(Row.BudAt>0){
                        const auto& Base=Row.Low[0];
                        const auto& Head=Family.Strands[0].High[Row.Socket];
                        const V Anchor=Origin+V((Base.X-Head.X)*G.Length,Side?-Base.Y:Base.Y,Base.Z-Head.Z)*Growth;
                        const float Branch=FMath::SmoothStep(Row.BudAt,1.f,Growth);
                        At=FMath::Lerp(Anchor,At,Branch);
                        R*=.45f+.55f*Branch;
                    }
                    const float Force=A.Build.Jaw-.5f;
                    At.Y*=Response.CrownSpread+Response.CrownLeg*A.Build.Leg;
                    At.X+=Force*Response.CrownBend*FMath::Square(At.Z-Origin.Z);
                    R*=Response.CrownBase+Response.CrownJaw*A.Build.Jaw;
                }
                if(At.ContainsNaN()||!FMath::IsFinite(R)||R<=0){
                    Error=FString::Printf(TEXT("%s strand %d invalid knot %d"),A.Name,S,I);return false;
                }
                const int Parent=I?Start+I-1:S?Row.Socket:INDEX_NONE;
                Mesh.Bones.Add({At,R,Parent,Row.Region});
            }
            Sweeps.Add({Start,Row.Low.Num(),V(1,Row.Width,Row.Depth)});
        }
    }
    return true;
}

// A compact-support smooth union of tapered sweeps. Stamp only the local box
// of a span. The same field is sampled from all sides, independent of the view.
struct FField
{
    V Base;
    float Cell;
    int X,Y,Z;
    TArray<float> Data;
    TArray<FVector2f> Strand;
    TArray<int> Touched;
    void Union(){
        for(int I:Touched){
            auto& Pair=Strand[I];
            const float H=FMath::Max(0.f,Pair.Y-FMath::Abs(Data[I]-Pair.X));
            Data[I]=FMath::Min(Data[I],Pair.X)-H*H/(4.f*Pair.Y);
            Pair.X=FLT_MAX;
        }
        Touched.Reset();
    }
    void Stamp(V A,V B,float R,float Q,V Aspect,float Blend)
    {
        A=(A-Base)/Cell;B=(B-Base)/Cell;
        R/=Cell;Q/=Cell;
        const float K=FMath::Min(R,Q)*Blend;
        const V Pad=Aspect*(FMath::Max(R,Q)+K)+V(1);
        const V Lo=A.ComponentMin(B)-Pad,Hi=A.ComponentMax(B)+Pad;
        const V Inv=V(1)/Aspect;
        const V Axis=(B-A)*Inv;
        const float Length2=FMath::Max(UE_SMALL_NUMBER,Axis.SizeSquared());
        const float Slope=Q-R;
        const float Along=Length2>FMath::Square(Slope)?Slope/FMath::Sqrt(Length2*(Length2-Slope*Slope)):0;
        const int EndX=FMath::Min(X-1,int(Hi.X)),EndY=FMath::Min(Y-1,int(Hi.Y)),EndZ=FMath::Min(Z-1,int(Hi.Z));
        for(int W=FMath::Max(0,int(Lo.Z));W<=EndZ;W++)
        for(int J=FMath::Max(0,int(Lo.Y));J<=EndY;J++){
            const int Row=(W*Y+J)*X;
            for(int I=FMath::Max(0,int(Lo.X));I<=EndX;I++){
                const V Delta=(V(I,J,W)-A)*Inv;
                // Closest point on the tapered envelope, including the radial slope.
                const float Projection=(Delta|Axis)/Length2;
                const float T=Along==0&&Slope!=0?float(Slope>0):
                    FMath::Clamp(Projection+(Delta-Axis*Projection).Size()*Along,0.f,1.f);
                const float D=(Delta-Axis*T).Size()-FMath::Lerp(R,Q,T);
                auto& Pair=Strand[Row+I];
                if(Pair.X==FLT_MAX)Touched.Add(Row+I);
                if(D<Pair.X)Pair={D,K};
            }
        }
    }
    // Four crossings on one face would weld two sheets into a single edge.
    // Close the narrower air gap. Only outside samples can change sign.
    void ResolveSaddles()
    {
        const int Step[]={1,X,X*Y};
        bool Changed;
        do{
            Changed=false;
            for(int W=1;W<Z-1;W++)for(int J=1;J<Y-1;J++)for(int I=1;I<X-1;I++){
                float* P=&Data[(W*Y+J)*X+I];
                for(int D=0;D<3;D++){
                    const int A=Step[D],B=Step[(D+1)%3];
                    if((P[0]<0)==(P[A]<0)||(P[0]<0)==(P[B]<0)||(P[0]<0)!=(P[A+B]<0))continue;
                    const int U=P[0]<0?A:0,Vv=P[0]<0?B:A+B;
                    P[P[U]<P[Vv]?U:Vv]=-UE_SMALL_NUMBER;
                    Changed=true;
                }
            }
        }while(Changed);
    }
    // Surface nets: one vertex per crossing cell, one quad per crossing edge.
    // Two slices of indices suffice for stitching, even for branching horns.
    bool Extract(FMesh& Mesh) const
    {
        const int Plane=X*Y,Stride[]={1,X,Plane};
        TArray<int> Ring;Ring.Init(-1,2*Plane);
        const int Corner[]={0,1,X,X+1,Plane,Plane+1,Plane+X,Plane+X+1};
        for(int W=0;W<Z-1;W++)for(int J=0;J<Y-1;J++)for(int I=0;I<X-1;I++){
            const int Pos=W*Plane+J*X+I;
            const float* F=Data.GetData()+Pos;
            int Mask=0;
            for(int C=0;C<8;C++)Mask|=int(F[Corner[C]]<0)<<C;
            if(Mask==0||Mask==255)continue;
            // Reject clipped strokes before looking up adjacent cells.
            if(!I||!J||!W||I==X-2||J==Y-2||W==Z-2)return false;
            V Sum(0);int Edges=0;
            for(int D=0;D<3;D++)for(int C=0;C<8;C++){
                if(C&(1<<D))continue;
                const float A=F[Corner[C]],B=F[Corner[C]+Stride[D]];
                if((A<0)==(B<0))continue;
                V P(C&1,(C>>1)&1,C>>2);
                P[D]=A/(A-B);
                Sum+=P;++Edges;
            }
            const int U=Mesh.Points.Add(Base+(V(I,J,W)+Sum/float(Edges))*Cell);
            Ring[Pos%(2*Plane)]=U;
            for(int D=0;D<3;D++){
                if((F[0]<0)==(F[Stride[D]]<0))continue;
                const int A=Stride[(D+1)%3],B=Stride[(D+2)%3];
                const int Left=Ring[(Pos-A)%(2*Plane)],Right=Ring[(Pos-B)%(2*Plane)],Middle=Ring[(Pos-A-B)%(2*Plane)];
                check(Left>=0&&Right>=0&&Middle>=0);
                if(F[0]<0)Mesh.Indices.Append({U,Left,Middle,U,Middle,Right});
                else Mesh.Indices.Append({U,Right,Middle,U,Middle,Left});
            }
        }
        return !Mesh.Indices.IsEmpty();
    }
};

bool Build(const FFamily& Family,const FSpecimen& Animal,const FResolution& R,FMesh& Out,FString& Error)
{
    Out={};
    if(R.Across<2||R.CurveSteps<1||!(R.JointBlend>0&&R.JointBlend<=1)||
        !(R.MinThickness>0&&FMath::IsFinite(R.MinThickness))){
        Error=TEXT("Invalid surface sampling parameters");return false;
    }
    TArray<FSweep> Sweeps;
    if(!Resolve(Family,Animal,Out,Sweeps,Error))return false;
    FBox3f Box(ForceInit);
    for(const auto& Row:Sweeps)for(int I=Row.Start;I<Row.Start+Row.Count;I++){
        const auto& B=Out.Bones[I];
        const auto Extent=Row.Aspect*B.Radius;
        Box+=B.At-Extent;Box+=B.At+Extent;
    }
    FField Field;
    Field.Cell=Box.GetSize().GetMax()/R.Across;
    const float Guard=Field.Cell*6+Box.GetSize().GetMax()*.04f;
    Field.Base=Box.Min-V(Guard);
    const V Size=(Box.GetSize()+V(2*Guard))/Field.Cell;
    if(Size.ContainsNaN()||Size.GetMin()<2||double(Size.X)*Size.Y*Size.Z>MAX_int32){
        Error=TEXT("Surface field outside array limits");return false;
    }
    Field.X=FMath::CeilToInt(Size.X);Field.Y=FMath::CeilToInt(Size.Y);Field.Z=FMath::CeilToInt(Size.Z);
    const int64 Samples=int64(Field.X)*Field.Y*Field.Z;
    if(Samples>MAX_int32){Error=TEXT("Surface grid too large");return false;}
    Field.Data.Init(FLT_MAX,int(Samples));
    Field.Strand.Init(FVector2f(FLT_MAX,0),int(Samples));
    for(const auto& Row:Sweeps){
        for(int I=1;I<Row.Count;I++){
            const auto& Prev=Out.Bones[Row.Start+FMath::Max(0,I-2)];
            const auto& A=Out.Bones[Row.Start+I-1];
            const auto& B=Out.Bones[Row.Start+I];
            const auto& Next=Out.Bones[Row.Start+FMath::Min(Row.Count-1,I+1)];
            V From=A.At;
            float Radius=A.Radius;
            const float Limit=Field.Cell*R.MinThickness;
            const int Steps=FMath::Clamp(FMath::CeilToInt((B.At-A.At).Size()/FMath::Max(A.Radius,B.Radius)),1,R.CurveSteps);
            for(int K=1;K<=Steps;K++){
                const float T=float(K)/Steps;
                const V To=FMath::CubicInterp(A.At,(B.At-Prev.At)*.5f,B.At,(Next.At-A.At)*.5f,T);
                const float Tip=FMath::Max(0.f,FMath::CubicInterp(A.Radius,(B.Radius-Prev.Radius)*.5f,
                    B.Radius,(Next.Radius-A.Radius)*.5f,T));
                // Keep the thin axis of a blade sampled without blunting its other axes.
                const float Shortest=FMath::Max(Limit,FMath::Min(Radius,Tip));
                const V Section=Row.Aspect.ComponentMax(V(Limit/Shortest));
                Field.Stamp(From,To,FMath::Max(Radius,Limit),FMath::Max(Tip,Limit),Section,R.JointBlend);
                From=To;Radius=Tip;
            }
        }
        Field.Union();
    }
    Field.ResolveSaddles();
    if(!Field.Extract(Out)){
        Error=FString::Printf(TEXT("%s empty or clipped surface"),Animal.Name);
        Out={};return false;
    }
    // Alternating neighbour passes soften sampling ripples while retaining volume.
    TArray<V> Sum;
    TArray<int> Counts;
    Counts.SetNumZeroed(Out.Points.Num());
    for(int I:Out.Indices)Counts[I]++;
    for(int Pass=0;Pass<R.FairingPasses;Pass++){
        Sum.Reset();Sum.AddZeroed(Out.Points.Num());
        for(int T=0;T<Out.Indices.Num();T+=3){
            const int A=Out.Indices[T],B=Out.Indices[T+1],C=Out.Indices[T+2];
            Sum[A]+=Out.Points[B]+Out.Points[C];
            Sum[B]+=Out.Points[C]+Out.Points[A];
            Sum[C]+=Out.Points[A]+Out.Points[B];
        }
        for(int I=0;I<Sum.Num();I++)if(Counts[I])
            Out.Points[I]+=((Sum[I]/(2.f*Counts[I]))-Out.Points[I])*(Pass%2?R.ReturnStep:R.FairingStep);
    }
    return true;
}

bool Reduce(const FMesh& Source,int Faces,FMesh& Target,FString& Error)
{
    using namespace UE::Geometry;
    FDynamicMesh3 Surface;
    for(V Point:Source.Points)Surface.AppendVertex(FVector(Point));
    for(int I=0;I<Source.Indices.Num();I+=3){
        if(Surface.AppendTriangle(Source.Indices[I],Source.Indices[I+1],Source.Indices[I+2])<0){
            Error=TEXT("Non-manifold crossing in sampled skin");return false;
        }
    }
    FQEMSimplification Reducer(&Surface);
    Reducer.SimplifyToTriangleCount(Faces);
    Target={};Target.Bones=Source.Bones;
    TArray<int> Remap;Remap.SetNumUninitialized(Surface.MaxVertexID());
    for(int I:Surface.VertexIndicesItr())Remap[I]=Target.Points.Add(V(Surface.GetVertex(I)));
    for(int I:Surface.TriangleIndicesItr()){
        auto T=Surface.GetTriangle(I);
        Target.Indices.Append({Remap[T.A],Remap[T.B],Remap[T.C]});
    }
    return !Target.Indices.IsEmpty();
}
}
