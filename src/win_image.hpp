#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <filesystem>
#include "optimizer.hpp"

namespace art {
using Microsoft::WRL::ComPtr;
inline void require(HRESULT hr,char const* message){if(FAILED(hr))throw std::runtime_error(message);}
struct COMScope {
    HRESULT state=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    COMScope(){if(FAILED(state)&&state!=RPC_E_CHANGED_MODE)throw std::runtime_error("Could not initialize Windows image decoder");}
    ~COMScope(){if(SUCCEEDED(state))CoUninitialize();}
};
inline std::optional<std::filesystem::path> pick(HWND owner){
    std::vector<wchar_t> path(32768);
    OPENFILENAMEW o{};o.lStructSize=sizeof(o);o.hwndOwner=owner;
    o.lpstrFilter=L"Image files\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff;*.webp\0All files\0*.*\0";
    o.lpstrFile=path.data();o.nMaxFile=DWORD(path.size());o.lpstrTitle=L"Choose an image to build";
    o.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
    if(!GetOpenFileNameW(&o)){if(CommDlgExtendedError())throw std::runtime_error("Could not open the image picker");return std::nullopt;}
    return std::filesystem::path(path.data());
}
inline Image readImage(std::filesystem::path const& path,int detail){
    COMScope com;
    ComPtr<IWICImagingFactory> factory;
    require(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)),"Could not start Windows Imaging Component");
    ComPtr<IWICBitmapDecoder> dec;
    require(factory->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&dec),"Could not decode the selected image (a compatible Windows image codec is required)");
    ComPtr<IWICBitmapFrameDecode> frame;
    require(dec->GetFrame(0,&frame),"Could not read the image frame");UINT w=0,h=0;
    require(frame->GetSize(&w,&h),"Could not read image dimensions");
    if(!w||!h||w>100000||h>100000||uint64_t(w)*h>120000000)throw std::runtime_error("Image is empty or too large");
    double ratio=std::min(1.,double(detail)/std::max(w,h));UINT X=std::max(1u,UINT(std::lround(w*ratio))),Y=std::max(1u,UINT(std::lround(h*ratio)));
    ComPtr<IWICBitmapScaler> scaler;require(factory->CreateBitmapScaler(&scaler),"Could not create image scaler");
    require(scaler->Initialize(frame.Get(),X,Y,WICBitmapInterpolationModeFant),"Could not resize image");
    ComPtr<IWICFormatConverter> converter;require(factory->CreateFormatConverter(&converter),"Could not create color converter");
    require(converter->Initialize(scaler.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0.,WICBitmapPaletteTypeCustom),"Could not convert image format");
    static_assert(sizeof(Pixel)==4);
    Image out{int(X),int(Y),std::vector<Pixel>(size_t(X)*Y)};
    require(converter->CopyPixels(nullptr,X*4,X*Y*4,reinterpret_cast<BYTE*>(out.pixels.data())),"Could not extract image pixels");
    return out;
}
}
