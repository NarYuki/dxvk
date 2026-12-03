#pragma once

// Engine side of IBc250DxvkDevice9 (bc250_dxvk_engine.h, ABI 1.5): DXVK's D3D9 device on the imported Vulkan
// device, behind the shell's D3D9 DDI (docs/d3d9-ddi.md in ps4-uefi). The runtime owns the swap chain under the
// DDI, so the device has no implicit swap chain; back buffers are surfaces on the shell's images.

#include <memory>

#include "../d3d9/d3d9_device.h"
#include "../d3d9/d3d9_interface.h"

#include "ddi_common.h"

namespace dxvk::ddi {

  class Bc250DxvkDevice9 : public ComObject<IBc250DxvkDevice9> {

  public:

    Bc250DxvkDevice9(
            D3D9InterfaceEx*                  pInterface,
            D3D9DeviceEx*                     pDevice,
            std::unique_ptr<ShellLogSink>&&   LogSink);

    ~Bc250DxvkDevice9();

    HRESULT STDMETHODCALLTYPE QueryInterface(
            REFIID                            riid,
            void**                            ppvObject) final;

    HRESULT STDMETHODCALLTYPE GetD3D9Device(
            REFIID                            riid,
            void**                            ppDevice) final;

    HRESULT STDMETHODCALLTYPE GetSurfaceImageCreateInfo(
            UINT                              Width,
            UINT                              Height,
            D3DFORMAT                         Format,
            DWORD                             Usage,
            VkImageCreateInfo*                pInfo) final;

    HRESULT STDMETHODCALLTYPE CreateSurfaceFromImage(
            UINT                              Width,
            UINT                              Height,
            D3DFORMAT                         Format,
            DWORD                             Usage,
            VkImage                           Image,
            VkImageTiling                     Tiling,
            IDirect3DSurface9**               ppSurface) final;

    HRESULT STDMETHODCALLTYPE SubmitForPresent(
            IDirect3DSurface9*                pSource) final;

    HRESULT STDMETHODCALLTYPE WaitForResourceIdle(
            IDirect3DResource9*               pResource) final;

  private:

    Com<D3D9InterfaceEx>          m_interface;
    Com<D3D9DeviceEx>             m_device;
    std::unique_ptr<ShellLogSink> m_logSink;

  };

}
