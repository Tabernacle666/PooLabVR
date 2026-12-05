#include "VulkanRenderer.h"
#include <wincodec.h>
#include <wrl/client.h>
#include <cstring>
#include <cstdio>
#include <stdexcept>
#include <iterator>

namespace OASIS {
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
    const uint64_t bytes=uint64_t(w)*h*4;if(bytes>UINT32_MAX)return;
    const HRESULT init=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if(FAILED(init)&&init!=RPC_E_CHANGED_MODE)return;
    try{
        using Microsoft::WRL::ComPtr;
        auto hr=[](HRESULT r){if(FAILED(r))throw std::runtime_error("Screenshot PNG encoding");};
        std::vector<BYTE> pixels(size_t(bytes),0);
        void* mapped{};Vk(vkMapMemory(device_,captureMemory_,0,VK_WHOLE_SIZE,0,&mapped),"Screenshot map");
        std::memcpy(pixels.data(),mapped,pixels.size());vkUnmapMemory(device_,captureMemory_);
        for(size_t i=0;i<pixels.size();i+=4){
            if(xr_.Format()==VK_FORMAT_B8G8R8A8_SRGB)std::swap(pixels[i],pixels[i+2]);
            pixels[i+3]=255;
        }
        wchar_t dir[32768]{};const auto n=GetEnvironmentVariableW(L"OASIS_SCREENSHOT_DIR",dir,DWORD(std::size(dir)));
        auto folder=n&&n<std::size(dir)?std::filesystem::path(dir):RuntimeFile(L"screenshots");
        std::filesystem::create_directories(folder);
        SYSTEMTIME t{};GetLocalTime(&t);wchar_t name[100]{};
        swprintf_s(name,L"oasis_%04u%02u%02u_%02u%02u%02u_%03u.png",unsigned(t.wYear),unsigned(t.wMonth),unsigned(t.wDay),unsigned(t.wHour),unsigned(t.wMinute),unsigned(t.wSecond),unsigned(t.wMilliseconds));
        ComPtr<IWICImagingFactory> factory;hr(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)));
        ComPtr<IWICStream> stream;hr(factory->CreateStream(&stream));hr(stream->InitializeFromFilename((folder/name).c_str(),GENERIC_WRITE));
        ComPtr<IWICBitmapEncoder> encoder;hr(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder));hr(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache));
        ComPtr<IWICBitmapFrameEncode> frame;hr(encoder->CreateNewFrame(&frame,nullptr));hr(frame->Initialize(nullptr));hr(frame->SetSize(w,h));
        WICPixelFormatGUID format=GUID_WICPixelFormat32bppRGBA;hr(frame->SetPixelFormat(&format));
        if(!IsEqualGUID(format,GUID_WICPixelFormat32bppRGBA))throw std::runtime_error("Screenshot PNG format");
        hr(frame->WritePixels(h,w*4,UINT(bytes),pixels.data()));hr(frame->Commit());hr(encoder->Commit());
    }catch(const std::exception&){OutputDebugStringA("OASIS screenshot failed\n");}
    if(SUCCEEDED(init))CoUninitialize();
}
}
