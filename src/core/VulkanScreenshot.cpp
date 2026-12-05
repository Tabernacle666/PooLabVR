#include "VulkanRenderer.h"
#include <wincodec.h>
#include <wrl/client.h>
#include <cstdio>
#include <stdexcept>
#include <iterator>

namespace OASIS {
namespace {
void EncodePng(const std::filesystem::path& path,UINT width,UINT height,std::vector<BYTE>& pixels){
    using Microsoft::WRL::ComPtr;
    auto check=[](HRESULT result){
        if(FAILED(result)){
            char message[80];
            std::snprintf(message,sizeof(message),"Screenshot PNG encoding failed (0x%08lx)",static_cast<unsigned long>(result));
            throw std::runtime_error(message);
        }
    };
    ComPtr<IWICImagingFactory> factory;
    check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)));
    ComPtr<IWICStream> stream;
    check(factory->CreateStream(&stream));
    check(stream->InitializeFromFilename(path.c_str(),GENERIC_WRITE));
    ComPtr<IWICBitmapEncoder> encoder;
    check(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder));
    check(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache));
    ComPtr<IWICBitmapFrameEncode> frame;
    check(encoder->CreateNewFrame(&frame,nullptr));
    check(frame->Initialize(nullptr));
    check(frame->SetSize(width,height));
    WICPixelFormatGUID format=GUID_WICPixelFormat24bppBGR;
    check(frame->SetPixelFormat(&format));
    if(!IsEqualGUID(format,GUID_WICPixelFormat24bppBGR))throw std::runtime_error("Screenshot PNG format");
    check(frame->WritePixels(height,width*3,UINT(pixels.size()),pixels.data()));
    check(frame->Commit());
    check(encoder->Commit());
}
}
void VulkanRenderer::RecordScreenshot(const XRFrame& f){
    const VkDeviceSize bytes=VkDeviceSize(xr_.Width())*xr_.Height()*4;
    if(!captureBuffer_)Buffer(bytes,VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,captureBuffer_,captureMemory_);
    const auto image=xr_.Colors().at(f.color).image;
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
    b.oldLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    b.image=image;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    vkCmdPipelineBarrier(command_,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
    VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={xr_.Width(),xr_.Height(),1};
    vkCmdCopyImageToBuffer(command_,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,captureBuffer_,1,&copy);
    b.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;b.dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    b.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;b.newLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkBufferMemoryBarrier host{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
    host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
    host.srcQueueFamilyIndex=host.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    host.buffer=captureBuffer_;host.size=VK_WHOLE_SIZE;
    vkCmdPipelineBarrier(command_,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&host,1,&b);
}
void VulkanRenderer::SaveScreenshot(){
    if(!captureReady_)return;captureReady_=false;
    // Called after xrEndFrame. Only the requested capture incurs encoding.
    const UINT w=xr_.Width(),h=xr_.Height();
    const uint64_t count=uint64_t(w)*h;
    if(count>UINT32_MAX/4)return;
    const HRESULT init=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if(FAILED(init)&&init!=RPC_E_CHANGED_MODE)return;
    std::filesystem::path temporary;
    try{
        // Both swapchain formats are sRGB. WIC PNG accepts 24-bit BGR;
        // the opaque screenshot needs no alpha channel.
        std::vector<BYTE> pixels(size_t(count)*3);
        void* mapped{};
        if(vkMapMemory(device_,captureMemory_,0,VK_WHOLE_SIZE,0,&mapped)!=VK_SUCCESS)
            throw std::runtime_error("Screenshot readback map");
        const auto* source=static_cast<const BYTE*>(mapped);
        const bool bgra=xr_.Format()==VK_FORMAT_B8G8R8A8_SRGB;
        for(size_t i=0;i<count;++i){
            pixels[i*3]=source[i*4+(bgra?0:2)];
            pixels[i*3+1]=source[i*4+1];
            pixels[i*3+2]=source[i*4+(bgra?2:0)];
        }
        vkUnmapMemory(device_,captureMemory_);
        wchar_t dir[32768]{};const auto n=GetEnvironmentVariableW(L"OASIS_SCREENSHOT_DIR",dir,DWORD(std::size(dir)));
        auto folder=n&&n<std::size(dir)?std::filesystem::path(dir):RuntimeFile(L"screenshots");
        std::filesystem::create_directories(folder);
        SYSTEMTIME t{};GetLocalTime(&t);wchar_t name[100]{};
        swprintf_s(name,L"oasis_%04u%02u%02u_%02u%02u%02u_%03u.png",unsigned(t.wYear),unsigned(t.wMonth),unsigned(t.wDay),unsigned(t.wHour),unsigned(t.wMinute),unsigned(t.wSecond),unsigned(t.wMilliseconds));
        const auto target=folder/name;
        temporary=target;
        temporary+=L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
        EncodePng(temporary,w,h,pixels);
        if(std::filesystem::file_size(temporary)<=8||!MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Screenshot PNG publication");
    }catch(const std::exception& error){
        if(!temporary.empty()){
            std::error_code ignored;
            std::filesystem::remove(temporary,ignored);
        }
        OutputDebugStringA(error.what());
    }
    if(SUCCEEDED(init))CoUninitialize();
}
}
