#pragma once
#include "AnimalMotion.h"
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
THIRD_PARTY_INCLUDES_START
#include <d3d11.h>
#include <d3dcompiler.h>
THIRD_PARTY_INCLUDES_END
#include "Windows/HideWindowsPlatformTypes.h"

// Offscreen test target only. No editor viewport, swap chain or game lights.
// GPU timestamps enclose the same shadow, floor and indexed surface passes as the plates.
namespace AnimalSkin
{
struct FStudio
{
    using Vec=FVector4f;
    static constexpr int W=1280,H=800,MapSize=1536;
    template<typename T> using Ptr=TRefCountPtr<T>;
    Ptr<ID3D11Device> D;
    Ptr<ID3D11DeviceContext> C;
    Ptr<ID3D11Texture2D> Target,Read,Depth,Sun;
    Ptr<ID3D11RenderTargetView> Color;
    Ptr<ID3D11DepthStencilView> Z,Shadow;
    Ptr<ID3D11ShaderResourceView> LightMap;
    Ptr<ID3D11SamplerState> Filter;
    Ptr<ID3D11RasterizerState> State;
    Ptr<ID3D11VertexShader> Skin,Light,Screen;
    Ptr<ID3D11PixelShader> Paper,Clay;
    Ptr<ID3D11InputLayout> Layout;
    Ptr<ID3D11Buffer> View,Points,Indices;
    Ptr<ID3D11Query> Clock,Start,Stop;
    int Count=0;
    struct FView {Vec Right,Up,Eye,Center,KeyRight,KeyUp,Key,Viewport,Stage;};
    FString Error;
    bool Ok(HRESULT Result,const TCHAR* Label){
        if(Result>=0)return true;
        Error=FString::Printf(TEXT("%s HRESULT %08x"),Label,uint32(Result));return false;
    }
    bool Init(){
        if(!Ok(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
            D.GetInitReference(),nullptr,C.GetInitReference()),TEXT("D3D11 device")))return false;
        Ptr<IDXGIDevice> DX;Ptr<IDXGIAdapter> Adapter;
        if(D->QueryInterface(__uuidof(IDXGIDevice),(void**)DX.GetInitReference())>=0&&DX->GetAdapter(Adapter.GetInitReference())>=0){
            DXGI_ADAPTER_DESC Info{};
            Adapter->GetDesc(&Info);
            UE_LOG(LogTemp,Display,TEXT("Clay GPU %s"),Info.Description);
        }
        D3D11_TEXTURE2D_DESC T{};
        T.Width=W;T.Height=H;T.MipLevels=T.ArraySize=T.SampleDesc.Count=1;
        T.Format=DXGI_FORMAT_R8_UNORM;T.BindFlags=D3D11_BIND_RENDER_TARGET;
        if(!Ok(D->CreateTexture2D(&T,nullptr,Target.GetInitReference()),TEXT("target"))||
           !Ok(D->CreateRenderTargetView(Target,nullptr,Color.GetInitReference()),TEXT("color")))return false;
        T.BindFlags=D3D11_BIND_DEPTH_STENCIL;
        T.Format=DXGI_FORMAT_D32_FLOAT;
        if(!Ok(D->CreateTexture2D(&T,nullptr,Depth.GetInitReference()),TEXT("depth"))||
           !Ok(D->CreateDepthStencilView(Depth,nullptr,Z.GetInitReference()),TEXT("z")))return false;
        T.Format=DXGI_FORMAT_R8_UNORM;T.Usage=D3D11_USAGE_STAGING;T.BindFlags=0;T.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(!Ok(D->CreateTexture2D(&T,nullptr,Read.GetInitReference()),TEXT("readback")))return false;
        T.Width=T.Height=MapSize;T.Usage=D3D11_USAGE_DEFAULT;T.CPUAccessFlags=0;
        T.BindFlags=D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE;T.Format=DXGI_FORMAT_R32_TYPELESS;
        D3D11_DEPTH_STENCIL_VIEW_DESC DS{};
        DS.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2D;DS.Format=DXGI_FORMAT_D32_FLOAT;
        D3D11_SHADER_RESOURCE_VIEW_DESC SR{};
        SR.Format=DXGI_FORMAT_R32_FLOAT;SR.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;SR.Texture2D.MipLevels=1;
        if(!Ok(D->CreateTexture2D(&T,nullptr,Sun.GetInitReference()),TEXT("sun"))||
            !Ok(D->CreateDepthStencilView(Sun,&DS,Shadow.GetInitReference()),TEXT("light depth"))||
            !Ok(D->CreateShaderResourceView(Sun,&SR,LightMap.GetInitReference()),TEXT("light map")))return false;
        D3D11_SAMPLER_DESC S{};
        S.Filter=D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
        S.AddressU=S.AddressV=S.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        S.ComparisonFunc=D3D11_COMPARISON_LESS_EQUAL;
        D3D11_RASTERIZER_DESC RS{};
        RS.FillMode=D3D11_FILL_SOLID;RS.CullMode=D3D11_CULL_NONE;RS.DepthClipEnable=true;
        if(!Ok(D->CreateSamplerState(&S,Filter.GetInitReference()),TEXT("sampler"))||
            !Ok(D->CreateRasterizerState(&RS,State.GetInitReference()),TEXT("rasterizer")))return false;
        TArray<uint8> Code;
        if(!FFileHelper::LoadFileToArray(Code,*(FPaths::ProjectDir()/TEXT("Tools/Clay.hlsl")))){Error=TEXT("Missing Clay.hlsl");return false;}
        for(const char* Entry:{"Skin","Light","Screen","Clay","Paper"}){
            Ptr<ID3DBlob> Bytes,Log;
            const bool PS=Entry[0]=='C'||Entry[0]=='P';
            if(!Ok(D3DCompile(Code.GetData(),Code.Num(),"Clay",nullptr,nullptr,Entry,PS?"ps_5_0":"vs_5_0",0,0,
                Bytes.GetInitReference(),Log.GetInitReference()),TEXT("Clay shader"))){
                if(Log)Error+=ANSI_TO_TCHAR(static_cast<char*>(Log->GetBufferPointer()));return false;
            }
            const auto P=Bytes->GetBufferPointer();const auto Size=Bytes->GetBufferSize();
            if(PS){
                if(!Ok(D->CreatePixelShader(P,Size,nullptr,(Entry[0]=='C'?Clay:Paper).GetInitReference()),TEXT("pixel shader")))return false;
            }else{
                bool Body=Entry[1]=='k';
                if(!Ok(D->CreateVertexShader(P,Size,nullptr,(Body?Skin:Entry[0]=='L'?Light:Screen).GetInitReference()),TEXT("vertex shader")))return false;
                if(Body){
                    const D3D11_INPUT_ELEMENT_DESC Elements[]={
                        {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
                        {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0}};
                    if(!Ok(D->CreateInputLayout(Elements,2,P,Size,Layout.GetInitReference()),TEXT("layout")))return false;
                }
            }
        }
        D3D11_BUFFER_DESC B{};B.ByteWidth=sizeof(FView);B.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        if(!Ok(D->CreateBuffer(&B,nullptr,View.GetInitReference()),TEXT("view")))return false;
        D3D11_QUERY_DESC Q{D3D11_QUERY_TIMESTAMP_DISJOINT,0};
        if(!Ok(D->CreateQuery(&Q,Clock.GetInitReference()),TEXT("clock")))return false;
        Q.Query=D3D11_QUERY_TIMESTAMP;
        return Ok(D->CreateQuery(&Q,Start.GetInitReference()),TEXT("start"))&&Ok(D->CreateQuery(&Q,Stop.GetInitReference()),TEXT("stop"));
    }

    bool SetMesh(const FRig& Rig){
        Count=Rig.Surface.Indices.Num();
        D3D11_BUFFER_DESC B{};
        B.ByteWidth=sizeof(int)*Count;B.BindFlags=D3D11_BIND_INDEX_BUFFER;
        D3D11_SUBRESOURCE_DATA Src{Rig.Surface.Indices.GetData(),0,0};
        if(!Ok(D->CreateBuffer(&B,&Src,Indices.GetInitReference()),TEXT("indices")))return false;
        B.ByteWidth=sizeof(FVertex)*Rig.Surface.Points.Num();B.BindFlags=D3D11_BIND_VERTEX_BUFFER;
        B.Usage=D3D11_USAGE_DYNAMIC;B.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        return Ok(D->CreateBuffer(&B,nullptr,Points.GetInitReference()),TEXT("vertices"));
    }
    bool Upload(const TArray<FVertex>& Vertices){
        D3D11_MAPPED_SUBRESOURCE M{};
        if(!Ok(C->Map(Points,0,D3D11_MAP_WRITE_DISCARD,0,&M),TEXT("upload")))return false;
        FMemory::Memcpy(M.pData,Vertices.GetData(),Vertices.Num()*sizeof(FVertex));C->Unmap(Points,0);return true;
    }
    void Draw(const FBox3f& Box,bool Oblique,float Travel,int Instances=1,float Spacing=20){
        const float Az=Oblique?.76f:0.f,El=Oblique?.29f:.086f;
        const V Eye(-FMath::Sin(Az)*FMath::Cos(El),-FMath::Cos(Az)*FMath::Cos(El),FMath::Sin(El));
        const V Right(FMath::Cos(Az),-FMath::Sin(Az),0);
        const V Key=V(-.52f,-.55f,1).GetSafeNormal(),Across=(V::UpVector^Key).GetSafeNormal();
        const int Cols=FMath::CeilToInt(FMath::Sqrt(float(Instances)));
        const int Rows=FMath::DivideAndRoundUp(Instances,Cols);
        const V Span=Box.GetSize();
        const float Scale=1.62f/FMath::Max(Span.X,FMath::Max(Span.Z+Span.Y*.31f+Span.X*.10f,Span.X*.31f)*float(W)/H);
        FView Constants{Vec(Right,Scale),Vec(Eye^Right,Scale*W/H),Vec(Eye,1.f/500),Vec(Box.GetCenter(),1),
            Vec(Across,1.f/154),Vec(Key^Across,1.f/154),Vec(Key,1.f/500),Vec(W,H,Spacing,0),
            Vec(float(Cols),float(Rows),Travel,Span.Y*.6f)};
        C->UpdateSubresource(View,0,nullptr,&Constants,0,0);
        ID3D11Buffer* CB=View;ID3D11Buffer* VB=Points;UINT Stride=sizeof(FVertex),Offset=0;
        C->VSSetConstantBuffers(0,1,&CB);C->PSSetConstantBuffers(0,1,&CB);
        C->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        C->IASetInputLayout(Layout);C->IASetIndexBuffer(Indices,DXGI_FORMAT_R32_UINT,0);
        C->IASetVertexBuffers(0,1,&VB,&Stride,&Offset);C->RSSetState(State);
        D3D11_VIEWPORT VP{0,0,MapSize,MapSize,0,1};C->RSSetViewports(1,&VP);
        ID3D11ShaderResourceView* Map=nullptr;C->PSSetShaderResources(0,1,&Map);
        C->OMSetRenderTargets(0,nullptr,Shadow);C->ClearDepthStencilView(Shadow,D3D11_CLEAR_DEPTH,1,0);
        C->VSSetShader(Light,nullptr,0);C->PSSetShader(nullptr,nullptr,0);C->DrawIndexed(Count,0,0);
        VP.Width=W;VP.Height=H;C->RSSetViewports(1,&VP);
        ID3D11RenderTargetView* RTV=Color;C->OMSetRenderTargets(1,&RTV,nullptr);
        Map=LightMap;C->PSSetShaderResources(0,1,&Map);
        ID3D11SamplerState* Sampler=Filter;C->PSSetSamplers(0,1,&Sampler);
        C->VSSetShader(Screen,nullptr,0);C->PSSetShader(Paper,nullptr,0);C->Draw(3,0);
        C->OMSetRenderTargets(1,&RTV,Z);C->ClearDepthStencilView(Z,D3D11_CLEAR_DEPTH,1,0);
        C->VSSetShader(Skin,nullptr,0);C->PSSetShader(Clay,nullptr,0);
        C->DrawIndexedInstanced(Count,Instances,0,0,0);
    }
    bool Snapshot(TArray<uint8>& Pixels){
        C->CopyResource(Read,Target);
        D3D11_MAPPED_SUBRESOURCE M{};
        if(!Ok(C->Map(Read,0,D3D11_MAP_READ,0,&M),TEXT("readback")))return false;
        Pixels.SetNumUninitialized(W*H);
        for(int Y=0;Y<H;Y++)FMemory::Memcpy(Pixels.GetData()+Y*W,(uint8*)M.pData+Y*M.RowPitch,W);
        C->Unmap(Read,0);return true;
    }
    template<typename T>bool Await(ID3D11Query* Q,T& Result){
        double EndTime=FPlatformTime::Seconds()+10;
        while(FPlatformTime::Seconds()<EndTime){
            HRESULT HR=C->GetData(Q,&Result,sizeof(T),0);
            if(HR==0)return true;
            if(!Ok(HR,TEXT("GPU timestamp")))return false;
            FPlatformProcess::SleepNoStats(0);
        }
        Error=TEXT("GPU timestamp timeout");return false;
    }
    bool Sample(const FBox3f& Box,int Instances,double& Ms){
        C->Begin(Clock);C->End(Start);Draw(Box,true,0,Instances);C->End(Stop);C->End(Clock);
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT Freq{};
        UINT64 A=0,B=0;
        if(!Await(Clock,Freq)||!Await(Start,A)||!Await(Stop,B)||Freq.Disjoint||!Freq.Frequency)return false;
        Ms=1000.*(B-A)/Freq.Frequency;return true;
    }
};
}
