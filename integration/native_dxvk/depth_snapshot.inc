// Compiled inside the pinned DXVK D3D9 device implementation.
namespace dxvk {
  void D3D9DeviceEx::LdgfInvalidate() {
    ++m_ldgfInfo.generation;
    m_ldgfInfo.view = 0;
    m_ldgfInfo.status = ldgf_native::Invalid;
    m_ldgfDepth = nullptr;
  }

  uint32_t D3D9DeviceEx::LdgfQuery(ldgf_native::Info* out) {
    D3D9DeviceLock lock = LockDevice();
    *out = m_ldgfInfo;
    return 1;
  }

  uint32_t D3D9DeviceEx::LdgfMark(uint32_t view, ldgf_native::Info* out) {
    D3D9DeviceLock lock = LockDevice();
    auto& n = m_ldgfInfo;
    auto finish = [&](uint32_t status) {
      n.status = status;
      *out = n;
      return 1u;
    };
    if (!view || IsDeviceLost())
      return finish(ldgf_native::Invalid);
    if (n.view == view)
      return finish(ldgf_native::Duplicate);
    n.view = view;
    n.presentAtMarker = n.presentQueued;
    n.width=n.height=n.format=n.samples=n.usage=n.sampled=0;
    if (m_state.depthStencil == nullptr)
      return finish(ldgf_native::NoDepth);
    auto surface = m_state.depthStencil.ptr();
    Rc<DxvkImage> source = surface->GetCommonTexture()->GetImage();
    if (source == nullptr)
      return finish(ldgf_native::NoDepth);
    const auto& src = source->info();
    const auto extent = source->mipLevelExtent(surface->GetMipLevel());
    n.width=extent.width;n.height=extent.height;n.format=uint32_t(src.format);
    n.samples=uint32_t(src.sampleCount);n.usage=src.usage;
    // Diagnostic snapshot of the bound attachment, not a certified world-depth
    // boundary. MSAA, missing transfer usage and oversized images fail closed.
    if (src.type != VK_IMAGE_TYPE_2D || src.sampleCount != VK_SAMPLE_COUNT_1_BIT ||
        !(src.usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) ||
        !(source->formatInfo()->aspectMask & VK_IMAGE_ASPECT_DEPTH_BIT) ||
        !extent.width || !extent.height || extent.width>4096 || extent.height>4096)
      return finish(ldgf_native::Unsupported);
    try {
      const VkImageUsageFlags usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT |
        VK_IMAGE_USAGE_TRANSFER_SRC_BIT | (src.usage & VK_IMAGE_USAGE_SAMPLED_BIT);
      if (m_ldgfDepth == nullptr || m_ldgfDepth->info().format != src.format ||
          m_ldgfDepth->info().extent.width != extent.width ||
          m_ldgfDepth->info().extent.height != extent.height ||
          m_ldgfDepth->info().usage != usage) {
        DxvkImageCreateInfo info;
        info.type=VK_IMAGE_TYPE_2D;info.format=src.format;info.sampleCount=VK_SAMPLE_COUNT_1_BIT;
        info.extent=extent;info.numLayers=1;info.mipLevels=1;info.usage=usage;
        info.stages=VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        info.access=VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
        info.layout=VK_IMAGE_LAYOUT_GENERAL;
        info.debugName="LDGF diagnostic depth";
        m_ldgfDepth=m_dxvkDevice->createImage(info,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
      }
      n.sampled=(usage & VK_IMAGE_USAGE_SAMPLED_BIT)!=0;
      const VkImageSubresourceLayers from={VK_IMAGE_ASPECT_DEPTH_BIT,surface->GetMipLevel(),surface->GetFace(),1};
      const VkImageSubresourceLayers to={VK_IMAGE_ASPECT_DEPTH_BIT,0,0,1};
      // Copy in the existing DXVK CS stream, no independent queue, explicit
      // synchronization, flush, readback, or D3D resource lifetime extension.
      EmitCs([dst=m_ldgfDepth,source,from,to,extent,view](DxvkContext* ctx) {
        ctx->copyImage(dst,to,VkOffset3D{},source,from,VkOffset3D{},extent);
        Logger::info(str::format("LDGF depth copy recorded view=",view));
      });
      ++n.markers;
      return finish(ldgf_native::Ok);
    } catch (const DxvkError& e) {
      Logger::warn(str::format("LDGF depth copy refused: ",e.message()));
      m_ldgfDepth=nullptr;
      return finish(ldgf_native::AllocationFailed);
    } catch (...) {
      m_ldgfDepth=nullptr;
      return finish(ldgf_native::AllocationFailed);
    }
  }
}
