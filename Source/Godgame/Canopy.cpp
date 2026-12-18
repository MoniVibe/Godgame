#include "Genesis.h"
#include "Async/ParallelFor.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "RHI.h"
#include <atomic>

// Local light-space depth map for the unlit, camera-relative planet material.
// Only the nearby life meshes cast. Reuse the map while panning or paused.
void AGenesis::UpdateShade()
{
    constexpr int Side=1024;
    if(Altitude>ShadowSpanM||(Light|Axis)<.035||!FApp::CanEverRender()){
        Air->SetVectorParameterValue(TEXT("ShadeSun"),FLinearColor::Black);
        return;
    }
    FVector Foot=Axis*(Radius()+Here.SurfaceHeight());
    if(Gardening&&GardenView==Botany::EView::Lake&&Forest&&Crossing==0.){
        const auto& Pond=Forest->Pools[Bank];
        Foot=Pond.Centre*(Radius()+Pond.RimM);
    }
    if(FVector::DistSquared(ShadowAnchor,Foot)>FMath::Square(.04*ShadowSpanM)
        ||(ShadowSun|Light)<.999996||!ShadowDepth){
        ShadowAnchor=Foot;
        ShadowSun=Light.GetSafeNormal();
        if(!ShadowDepth){
            ShadowDepth=UTexture2D::CreateTransient(Side,Side,PF_B8G8R8A8);
            ShadowDepth->SRGB=false;
            ShadowDepth->NeverStream=true;
            ShadowDepth->Filter=TF_Nearest;
            ShadowDepth->UpdateResource();
        }
        // Up to 2 spans in depth, packed into RG, with zero for empty sky.
        static_assert(std::atomic_ref<uint32>::is_always_lock_free);
        static_assert(std::atomic_ref<uint32>::required_alignment<=alignof(uint32));
        uint32* Pixels=new uint32[Side*Side]();
        const double Span=ShadowSpanM;
        const FVector SunAxis=ShadowSun;
        const FVector U=((FMath::Abs(ShadowSun.Z)<.95?FVector::UpVector:FVector::RightVector)^ShadowSun).GetSafeNormal();
        const FVector V=ShadowSun^U;
        // Collect only immutable CPU spans on the game thread. Even a
        // single dense herd can supply several chunks of independent work.
        struct FCasterBatch
        {
            FVector Offset;
            const FProcMeshVertex* Vertices;
            const FVector3f* Skin;
            const uint32* Indices;
            int Base,FirstVertex,LastVertex,FirstIndex,LastIndex;
        };
        TArray<FCasterBatch,TInlineAllocator<64>> Batches;
        int VertexCount=0;
        auto Gather=[&](UProceduralMeshComponent* Mesh,FVector Origin){
            const auto* Section=Mesh->GetProcMeshSection(0);
            if(!Section||!Mesh->IsVisible())return;
            const FVector Offset=Origin-ShadowAnchor;
            const auto& Positions=Section->ProcVertexBuffer;
            const auto& Indices=Section->ProcIndexBuffer;
            if(Indices.IsEmpty())return;
            const FVector Center=Offset+Section->SectionLocalBox.GetCenter();
            const FVector Extent=Section->SectionLocalBox.GetExtent();
            if(Center.Size()>Span*1.3+Extent.Size())return;
            // Compare the entire box to both sides of the light footprint.
            // Its outer half-texel margin covers projection rounding.
            if(FMath::Abs(Center|U)>Span*.5+(Extent|U.GetAbs())||
               FMath::Abs(Center|V)>Span*.5+(Extent|V.GetAbs()))return;
            constexpr int Chunk=8192;
            const int Triangles=Indices.Num()/3;
            const int Parts=FMath::DivideAndRoundUp(FMath::Max(Positions.Num(),Triangles),Chunk);
            for(int I=0;I<Parts;I++){
                auto Split=[&](int Count,int Part){return int(int64(Count)*Part/Parts);};
                Batches.Add(FCasterBatch{Offset,Positions.GetData(),nullptr,Indices.GetData(),VertexCount,
                    Split(Positions.Num(),I),Split(Positions.Num(),I+1),
                    3*Split(Triangles,I),3*Split(Triangles,I+1)});
            }
            VertexCount+=Positions.Num();
        };
        for(const auto& Entry:Tiles)if(Entry.Key&(1ull<<60))Gather(Entry.Value.Mesh,Entry.Value.Origin);
        if(Grove)Gather(Grove,GroveBase);
        if(Migrants&&Migrants->IsVisible()&&!HerdFaces.IsEmpty()){
            Batches.Add(FCasterBatch{HerdOrigin-ShadowAnchor,nullptr,HerdDepth.GetData(),
                HerdFaces.GetData(),VertexCount,0,HerdDepth.Num(),0,HerdFaces.Num()});
            VertexCount+=HerdDepth.Num();
        }else if(Migrants)Gather(Migrants,HerdOrigin);
        if(Plot&&Wildlife)Gather(Wildlife,Plot->Centre);

        TArray<FVector3f> Projected;
        Projected.SetNumUninitialized(VertexCount);
        ParallelFor(Batches.Num(),[&](int Batch){
            const auto& Job=Batches[Batch];
            for(int I=Job.FirstVertex;I<Job.LastVertex;I++){
                const FVector P=(Job.Offset+(Job.Skin?FVector(Job.Skin[I]):Job.Vertices[I].Position))/Span;
                Projected[Job.Base+I]=FVector3f(((P|U)+.5)*Side-.5,((P|V)+.5)*Side-.5,((P|SunAxis)+1.)*32767.);
            }
        });
        // All vertex ranges have joined. A triangle may share vertices
        // with any other batch of the same section.
        ParallelFor(Batches.Num(),[&](int Batch){
            const auto& Job=Batches[Batch];
            const auto* Points=Projected.GetData()+Job.Base;
            const auto* Indices=Job.Indices;
            for(int K=Job.FirstIndex;K<Job.LastIndex;K+=3){
                const FVector3f A=Points[Indices[K]],B=Points[Indices[K+1]],C=Points[Indices[K+2]];
                const int X0=FMath::Max(0,FMath::CeilToInt(FMath::Min3(A.X,B.X,C.X)));
                const int X1=FMath::Min(Side-1,FMath::FloorToInt(FMath::Max3(A.X,B.X,C.X)));
                const int Y0=FMath::Max(0,FMath::CeilToInt(FMath::Min3(A.Y,B.Y,C.Y)));
                const int Y1=FMath::Min(Side-1,FMath::FloorToInt(FMath::Max3(A.Y,B.Y,C.Y)));
                if(X1<X0||Y1<Y0)continue;
                const auto E=B-A,F=C-A;
                const float Area=E.X*F.Y-E.Y*F.X;
                if(FMath::Abs(Area)<.001f)continue;
                const float Inv=1.f/Area;
                for(int Y=Y0;Y<=Y1;Y++)for(int X=X0;X<=X1;X++){
                    const float I=((X-A.X)*F.Y-(Y-A.Y)*F.X)*Inv;
                    const float J=((Y-A.Y)*E.X-(X-A.X)*E.Y)*Inv;
                    if(I<0||J<0||I+J>1)continue;
                    const int Z=FMath::RoundToInt(A.Z+E.Z*I+F.Z*J);
                    if(Z<=0||Z>=65536)continue;
                    // PF_B8G8R8A8 uses the middle two bytes for RG. Taking
                    // the packed maximum gives the same depth in any order.
                    const uint32 Packed=uint32(Z)<<8;
                    std::atomic_ref<uint32> Texel(Pixels[Y*Side+X]);
                    uint32 Previous=Texel.load(std::memory_order_relaxed);
                    while(Previous<Packed&&!Texel.compare_exchange_weak(Previous,Packed,std::memory_order_relaxed)){}
                }
            }
        },EParallelForFlags::Unbalanced);
        static const FUpdateTextureRegion2D Rect(0,0,0,0,Side,Side);
        ShadowDepth->UpdateTextureRegions(0,1,&Rect,Side*sizeof(uint32),sizeof(uint32),reinterpret_cast<uint8*>(Pixels),
            [](uint8* Data,const FUpdateTextureRegion2D*){delete[] reinterpret_cast<uint32*>(Data);});
        Air->SetTextureParameterValue(TEXT("Canopy"),ShadowDepth);
    }
    const auto Origin=(EyeMetres-ShadowAnchor)/ShadowSpanM;
    const auto Sun=ShadowSun/ShadowSpanM;
    Air->SetVectorParameterValue(TEXT("ShadeSun"),FLinearColor(Sun.X,Sun.Y,Sun.Z));
    Air->SetVectorParameterValue(TEXT("ShadeOrigin"),FLinearColor(Origin.X,Origin.Y,Origin.Z));
}
