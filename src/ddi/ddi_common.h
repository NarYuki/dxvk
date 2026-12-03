#pragma once

// What the D3D11 and D3D9 halves of the engine share. DXVK's D3D11 and D3D9 headers define helpers of the same
// names, so no translation unit includes both: this header includes neither.

#include <memory>

#include "../dxvk/dxvk_instance.h"
#include "../dxvk/dxvk_adapter.h"

#include "bc250_dxvk_engine.h"

namespace dxvk::ddi {

  /**
   * \brief The shell's Log service as the process's DXVK log sink
   *
   * Registered from the start of CreateDevice until the device's final release.
   */
  class ShellLogSink {

  public:

    ShellLogSink(const BC250_DXVK_SHELL_SERVICES& Services);
    ~ShellLogSink();

    ShellLogSink             (const ShellLogSink&) = delete;
    ShellLogSink& operator = (const ShellLogSink&) = delete;

  private:

    void* m_shell;
    void (APIENTRY *m_log)(void *shell, UINT32 level, const char *message);

    static void Emit(void* context, LogLevel level, const char* line);

  };


  Rc<DxvkInstance> EngineImportInstance(const BC250_DXVK_VULKAN_INSTANCE* vk);
  Rc<DxvkAdapter>  EngineFindAdapter(const Rc<DxvkInstance>& instance, VkPhysicalDevice handle);
  bool             EngineIsValidInstance(const BC250_DXVK_VULKAN_INSTANCE* vk);

  // ddi_device9.cpp
  HRESULT APIENTRY EngineCreateDevice9(const BC250_DXVK_DEVICE_CREATE_INFO* info, IBc250DxvkDevice9** result);

}
