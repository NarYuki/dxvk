#include "ddi_device9.h"

#include "../d3d9/d3d9_annotation.h"
#include "../d3d9/d3d9_interfaces.h"

namespace dxvk {
  // d3d9_main.cpp is not part of the engine (its entry points would be exported); its one global is.
  D3D9GlobalAnnotationList D3D9GlobalAnnotationList::s_instance;
}

namespace dxvk::ddi {

  Bc250DxvkDevice9::Bc250DxvkDevice9(
          D3D9InterfaceEx*                  pInterface,
          D3D9DeviceEx*                     pDevice,
          std::unique_ptr<ShellLogSink>&&   LogSink)
  : m_interface(pInterface), m_device(pDevice), m_logSink(std::move(LogSink)) {

  }


  Bc250DxvkDevice9::~Bc250DxvkDevice9() {
    // E4: the runtime destroyed every child before the device. Final release of the D3D9 device drains the GPU.
    m_device = nullptr;
    m_interface = nullptr;
  }


  HRESULT STDMETHODCALLTYPE Bc250DxvkDevice9::QueryInterface(
          REFIID                            riid,
          void**                            ppvObject) {
    if (!ppvObject)
      return E_POINTER;

    *ppvObject = nullptr;

    if (riid == __uuidof(IUnknown)
     || riid == __uuidof(IBc250DxvkDevice9)) {
      *ppvObject = ref(this);
      return S_OK;
    }

    return E_NOINTERFACE;
  }


  HRESULT STDMETHODCALLTYPE Bc250DxvkDevice9::GetD3D9Device(
          REFIID                            riid,
          void**                            ppDevice) {
    return m_device->QueryInterface(riid, ppDevice);
  }


  HRESULT STDMETHODCALLTYPE Bc250DxvkDevice9::GetSurfaceImageCreateInfo(
          UINT                              Width,
          UINT                              Height,
          D3DFORMAT                         Format,
          DWORD                             Usage,
          VkImageCreateInfo*                pInfo) {
    if (!pInfo || !Width || !Height)
      return E_INVALIDARG;

    D3D9_VK_FORMAT_MAPPING mapping = m_device->LookupFormat(EnumerateFormat(Format));

    if (!mapping.IsValid() || mapping.ConversionFormatInfo.FormatType != D3D9ConversionFormat_None)
      return E_INVALIDARG;

    *pInfo = VkImageCreateInfo { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    pInfo->imageType     = VK_IMAGE_TYPE_2D;
    pInfo->format        = mapping.Format;
    pInfo->extent        = { Width, Height, 1u };
    pInfo->mipLevels     = 1u;
    pInfo->arrayLayers   = 1u;
    pInfo->samples       = VK_SAMPLE_COUNT_1_BIT;
    pInfo->tiling        = VK_IMAGE_TILING_OPTIMAL;
    pInfo->usage         = VK_IMAGE_USAGE_TRANSFER_SRC_BIT
                         | VK_IMAGE_USAGE_TRANSFER_DST_BIT
                         | VK_IMAGE_USAGE_SAMPLED_BIT
                         | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    pInfo->sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
    pInfo->initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    if (mapping.FormatSrgb != VK_FORMAT_UNDEFINED)
      pInfo->flags |= VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;

    return S_OK;
  }


  HRESULT STDMETHODCALLTYPE Bc250DxvkDevice9::CreateSurfaceFromImage(
          UINT                              Width,
          UINT                              Height,
          D3DFORMAT                         Format,
          DWORD                             Usage,
          VkImage                           Image,
          VkImageTiling                     Tiling,
          IDirect3DSurface9**               ppSurface) {
    if (!ppSurface || Image == VK_NULL_HANDLE)
      return E_INVALIDARG;

    return m_device->DdiCreateSurfaceFromImage(Width, Height, Format, Usage, Image, Tiling, ppSurface);
  }


  HRESULT STDMETHODCALLTYPE Bc250DxvkDevice9::SubmitForPresent(
          IDirect3DSurface9*                pSource) {
    // E3: inline execution, so Flush returns with every recorded command submitted
    m_device->Flush();
    return m_device->TestCooperativeLevel() == D3D_OK ? S_OK : D3DERR_DEVICELOST;
  }


  HRESULT STDMETHODCALLTYPE Bc250DxvkDevice9::WaitForResourceIdle(
          IDirect3DResource9*               pResource) {
    if (!pResource)
      return E_INVALIDARG;

    Com<ID3D9VkInteropDevice> interop;

    if (FAILED(m_device->QueryInterface(__uuidof(ID3D9VkInteropDevice), reinterpret_cast<void**>(&interop))))
      return E_FAIL;

    return interop->WaitForResource(pResource, 0) ? S_OK : D3DERR_DEVICELOST;
  }


  HRESULT APIENTRY EngineCreateDevice9(
    const BC250_DXVK_DEVICE_CREATE_INFO*  info,
          IBc250DxvkDevice9**             result) {
    if (!result)
      return E_INVALIDARG;

    *result = nullptr;

    if (!info || info->Size < sizeof(*info) || !EngineIsValidInstance(info->Instance)
     || !info->Device || info->Device->Size < sizeof(*info->Device) || !info->Device->Device
     || !info->Services || info->Services->Size < sizeof(*info->Services))
      return E_INVALIDARG;

    if ((info->AbiVersion >> 16) != BC250_DXVK_ENGINE_ABI_MAJOR)
      return E_NOINTERFACE;

    if (info->Threading != BC250_DXVK_THREADING_INLINE || info->Flags)
      return E_INVALIDARG;

    // From here on, log lines go to the shell, those of instance and device import included
    std::unique_ptr<ShellLogSink> logSink;

    if (info->Services->Log)
      logSink = std::make_unique<ShellLogSink>(*info->Services);

    try {
      Rc<DxvkInstance> instance = EngineImportInstance(info->Instance);
      Rc<DxvkAdapter> adapter = EngineFindAdapter(instance, info->Instance->PhysicalDevice);

      if (adapter == nullptr) {
        Logger::err("amdgpu_wddm_dxvk: CreateDevice: Physical device not in the imported instance");
        return E_INVALIDARG;
      }

      DxvkDeviceImportInfo deviceInfo = { };
      deviceInfo.device         = info->Device->Device;
      deviceInfo.queue          = info->Device->Queue;
      deviceInfo.queueFamily    = info->Device->QueueFamily;
      deviceInfo.extensionCount = info->Device->ExtensionCount;
      deviceInfo.extensionNames = const_cast<const char**>(info->Device->ExtensionNames);
      deviceInfo.features       = info->Device->Features;

      // E2, E3: everything on the calling thread; no second kernel device; no cache writer.
      // BC250DXVK_MEASURE_WORKER_THREADS=1 is a measurement switch outside the ABI: DXVK's own worker
      // threads then call Vulkan, which breaks E2, to price inline execution against upstream threading.
      bool workerThreads = env::getEnvVar("BC250DXVK_MEASURE_WORKER_THREADS") == "1";

      if (workerThreads)
        Logger::err("amdgpu_wddm_dxvk: BC250DXVK_MEASURE_WORKER_THREADS=1: DXVK worker threads call Vulkan, "
                    "E2 is broken");

      deviceInfo.hostOptions.inlineExecution    = !workerThreads;
      deviceInfo.hostOptions.disableKmt         = true;
      deviceInfo.hostOptions.disableShaderCache = true;

      if (info->Services->QueueLock) {
        deviceInfo.queueCallback = [
          lock  = info->Services->QueueLock,
          shell = info->Services->Shell
        ] (bool doLock) {
          lock(shell, doLock ? TRUE : FALSE);
        };
      }

      Rc<DxvkDevice> device = adapter->importDevice(deviceInfo);

      // docs/d3d9-ddi.md: the runtime owns the swap chain, so neither a window nor an implicit swap chain
      Com<D3D9InterfaceEx> d3d9 = new D3D9InterfaceEx(instance, adapter);
      Com<D3D9DeviceEx> d3d9Device = new D3D9DeviceEx(d3d9.ptr(), d3d9->GetAdapter(0), D3DDEVTYPE_HAL, nullptr,
        D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE, device);

      HRESULT hr = d3d9Device->DdiInitialReset();

      if (FAILED(hr))
        return hr;

      *result = ref(new Bc250DxvkDevice9(d3d9.ptr(), d3d9Device.ptr(), std::move(logSink)));
      return S_OK;
    } catch (const DxvkError& e) {
      Logger::err(str::format("amdgpu_wddm_dxvk: CreateDevice9: ", e.message()));
      return E_FAIL;
    }
  }

}
