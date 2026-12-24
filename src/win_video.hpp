#pragma once
#include "win_image.hpp"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <cstring>
#include <functional>

namespace art {
struct VideoClip {std::vector<Image> frames;bool limited=false;double sourceSeconds=0;};
inline std::optional<std::filesystem::path> pickVideo(HWND owner){
    std::vector<wchar_t> path(32768);
    OPENFILENAMEW o{};o.lStructSize=sizeof(o);o.hwndOwner=owner;
    o.lpstrFilter=L"MP4 video\0*.mp4;*.m4v\0All files\0*.*\0";
    o.lpstrFile=path.data();o.nMaxFile=DWORD(path.size());o.lpstrTitle=L"Choose a video to animate";
    o.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
    if(!GetOpenFileNameW(&o)){if(CommDlgExtendedError())throw std::runtime_error("Could not open video picker");return std::nullopt;}
    return std::filesystem::path(path.data());
}
struct MFSession {MFSession(){require(MFStartup(MF_VERSION),"Could not start Media Foundation");}~MFSession(){MFShutdown();}};
inline Image resizeVideoRGB(BYTE const* row0,LONG stride,UINT w,UINT h,int detail){
    double scale=std::min(1.,double(detail)/std::max(w,h));
    int W=std::max(1,int(std::lround(w*scale))),H=std::max(1,int(std::lround(h*scale)));
    Image im{W,H,std::vector<Pixel>(size_t(W)*H)};
    // Average source boxes to preserve small shapes when downsampling. RGB32 is B,G,R,X.
    for(int y=0;y<H;++y){UINT y0=UINT(uint64_t(y)*h/H),y1=std::max(y0+1,UINT(uint64_t(y+1)*h/H));
        for(int x=0;x<W;++x){UINT x0=UINT(uint64_t(x)*w/W),x1=std::max(x0+1,UINT(uint64_t(x+1)*w/W));
            uint64_t r=0,g=0,b=0,n=0;
            for(UINT yy=y0;yy<y1;++yy){auto row=row0+ptrdiff_t(yy)*stride;for(UINT xx=x0;xx<x1;++xx){auto px=row+size_t(xx)*4;b+=px[0];g+=px[1];r+=px[2];++n;}}
            im.pixels[y*W+x]={uint8_t((r+n/2)/n),uint8_t((g+n/2)/n),uint8_t((b+n/2)/n),255};
        }
    }
    return im;
}
inline Image readVideoSample(IMFSample* sample,UINT w,UINT h,LONG stride,int detail){
    ComPtr<IMFMediaBuffer> buffer;require(sample->ConvertToContiguousBuffer(&buffer),"Could not read video frame");
    ComPtr<IMF2DBuffer> two;
    if(SUCCEEDED(buffer.As(&two))){
        BYTE* first=nullptr;LONG pitch=0;
        if(SUCCEEDED(two->Lock2D(&first,&pitch))){
            try{auto im=resizeVideoRGB(first,pitch,w,h,detail);two->Unlock2D();return im;}catch(...){two->Unlock2D();throw;}
        }
    }
    BYTE* pixels=nullptr;DWORD length=0;
    require(buffer->Lock(&pixels,nullptr,&length),"Could not lock video frame");
    try{
        auto absStride=std::abs(int64_t(stride));
        if(absStride<int64_t(w)*4||uint64_t(absStride)*h>length)throw std::runtime_error("Invalid decoded video stride");
        if(stride<0)pixels+=size_t(absStride)*(h-1);
        auto im=resizeVideoRGB(pixels,stride,w,h,detail);buffer->Unlock();return im;
    }catch(...){buffer->Unlock();throw;}
}
inline VideoClip readVideo(std::filesystem::path const& path,int detail,int fps,int maxFrames,std::function<void(int,int)> progress={}){
    if(detail<16||detail>512||fps<1||fps>120||maxFrames<1||maxFrames>6000)throw std::runtime_error("Invalid video settings");
    COMScope com;MFSession mf;
    ComPtr<IMFAttributes> attrs;require(MFCreateAttributes(&attrs,2),"Could not create video decoder settings");
    require(attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE),"Could not enable video decoding");
    ComPtr<IMFSourceReader> reader;require(MFCreateSourceReaderFromURL(path.c_str(),attrs.Get(),&reader),"Could not open MP4; Windows Media Foundation requires a supported video codec");
    require(reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS,FALSE),"Could not select video stream");
    require(reader->SetStreamSelection(MF_SOURCE_READER_FIRST_VIDEO_STREAM,TRUE),"No video stream found");
    ComPtr<IMFMediaType> type;require(MFCreateMediaType(&type),"Could not create video type");
    require(type->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video),"Could not negotiate video type");
    require(type->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_RGB32),"Could not negotiate RGB video");
    require(reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM,nullptr,type.Get()),"Could not decode video to RGB32");
    type.Reset();require(reader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM,&type),"Could not read video format");
    UINT w=0,h=0;require(MFGetAttributeSize(type.Get(),MF_MT_FRAME_SIZE,&w,&h),"Could not read video dimensions");
    if(!w||!h||w>8192||h>8192||uint64_t(w)*h>40000000)throw std::runtime_error("Video dimensions unsupported");
    UINT32 uStride=0;LONG stride=0;
    if(SUCCEEDED(type->GetUINT32(MF_MT_DEFAULT_STRIDE,&uStride)))stride=LONG(uStride);
    else require(MFGetStrideForBitmapInfoHeader(MFVideoFormat_RGB32.Data1,w,&stride),"Could not read video stride");
    VideoClip out;
    PROPVARIANT dur;PropVariantInit(&dur);
    if(SUCCEEDED(reader->GetPresentationAttribute(MF_SOURCE_READER_MEDIASOURCE,MF_PD_DURATION,&dur))&&dur.vt==VT_UI8)out.sourceSeconds=double(dur.uhVal.QuadPart)/10000000.;
    PropVariantClear(&dur);
    ComPtr<IMFSample> lastSample;std::optional<Image> lastImage;
    LONGLONG origin=0,lastTs=0;bool started=false;
    auto timestamp=[&](){return LONGLONG(std::llround(double(out.frames.size())*10000000./fps));};
    auto notify=[&](){if(progress)progress(int(out.frames.size()),maxFrames);};
    auto appendLast=[&](){
        if(!lastImage)lastImage=readVideoSample(lastSample.Get(),w,h,stride,detail);
        out.frames.push_back(*lastImage);notify();
    };
    while(int(out.frames.size())<maxFrames){
        notify(); // also check cancellation while skipping unused source frames
        DWORD flags=0;LONGLONG ts=0;ComPtr<IMFSample> sample;
        require(reader->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM,0,nullptr,&flags,&ts,&sample),"Could not decode video frame");
        if(flags&MF_SOURCE_READERF_ERROR)throw std::runtime_error("Video decode failed");
        if(flags&MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED){
            // Media Foundation may report a type change when only ancillary metadata changes.
            // Verify actual dimensions and RGB output rather than rejecting every notification.
            ComPtr<IMFMediaType> updated;
            require(reader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM,&updated),"Could not inspect updated video format");
            UINT newW=0,newH=0;GUID subtype{};
            require(MFGetAttributeSize(updated.Get(),MF_MT_FRAME_SIZE,&newW,&newH),"Could not inspect updated dimensions");
            require(updated->GetGUID(MF_MT_SUBTYPE,&subtype),"Could not inspect updated video subtype");
            if(newW!=w||newH!=h||subtype!=MFVideoFormat_RGB32)
                throw std::runtime_error("Video changed resolution or pixel format; convert to a fixed-resolution MP4");
            UINT32 newStride=0;
            if(SUCCEEDED(updated->GetUINT32(MF_MT_DEFAULT_STRIDE,&newStride)))stride=LONG(newStride);
            else require(MFGetStrideForBitmapInfoHeader(MFVideoFormat_RGB32.Data1,w,&stride),"Could not inspect updated video stride");
        }
        if(flags&MF_SOURCE_READERF_ENDOFSTREAM)break;
        if(!sample)continue;
        if(!started){origin=ts;started=true;}
        ts=std::max<LONGLONG>(0,ts-origin);lastTs=ts;
        while(lastSample&&timestamp()<ts&&int(out.frames.size())<maxFrames)appendLast();
        // Decode only selected samples, not all high-FPS source frames.
        lastSample=std::move(sample);lastImage.reset();
        if(timestamp()<=ts&&int(out.frames.size())<maxFrames)appendLast();
    }
    if(int(out.frames.size())>=maxFrames)out.limited=out.sourceSeconds<=0||out.sourceSeconds>double(maxFrames)/fps+.0001;
    if(int(out.frames.size())<maxFrames&&lastSample){
        double end=out.sourceSeconds>0?out.sourceSeconds:double(lastTs)/10000000.+1./fps;
        while(timestamp()<end*10000000.&&int(out.frames.size())<maxFrames)appendLast();
        out.limited=int(out.frames.size())>=maxFrames&&end>double(maxFrames)/fps+.0001;
    }
    if(out.frames.empty())throw std::runtime_error("No video frames decoded");
    return out;
}
}
