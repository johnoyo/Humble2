#include "MetalShader.h"

#include "Platform/Metal/MetalResourceManager.h"

namespace HBL2
{
    static bool GetVariantShaderConstantValueFromIndex(const ShaderDescriptor::RenderPipeline::PackedVariant& variant, uint32_t i)
    {
        if (i == 0) { return variant.shaderConstantBool0; }
        if (i == 1) { return variant.shaderConstantBool1; }
        if (i == 2) { return variant.shaderConstantBool2; }
        if (i == 3) { return variant.shaderConstantBool3; }
        if (i == 4) { return variant.shaderConstantBool4; }
        if (i == 5) { return variant.shaderConstantBool5; }
        if (i == 6) { return variant.shaderConstantBool6; }
        if (i == 7) { return variant.shaderConstantBool7; }
        return false;
    }

    static void SyncVariantWithSpecializationConstant(uint32_t i, const ShaderConstant& specializationConstant, ShaderDescriptor::RenderPipeline::PackedVariant& variant)
    {
        if (i == 0) { variant.shaderConstantBool0 = (ShaderDescriptor::RenderPipeline::packed_size)specializationConstant.value.b; return; }
        if (i == 1) { variant.shaderConstantBool1 = (ShaderDescriptor::RenderPipeline::packed_size)specializationConstant.value.b; return; }
        if (i == 2) { variant.shaderConstantBool2 = (ShaderDescriptor::RenderPipeline::packed_size)specializationConstant.value.b; return; }
        if (i == 3) { variant.shaderConstantBool3 = (ShaderDescriptor::RenderPipeline::packed_size)specializationConstant.value.b; return; }
        if (i == 4) { variant.shaderConstantBool4 = (ShaderDescriptor::RenderPipeline::packed_size)specializationConstant.value.b; return; }
        if (i == 5) { variant.shaderConstantBool5 = (ShaderDescriptor::RenderPipeline::packed_size)specializationConstant.value.b; return; }
        if (i == 6) { variant.shaderConstantBool6 = (ShaderDescriptor::RenderPipeline::packed_size)specializationConstant.value.b; return; }
        if (i == 7) { variant.shaderConstantBool7 = (ShaderDescriptor::RenderPipeline::packed_size)specializationConstant.value.b; return; }
    }

    void MetalShaderHot::Destroy()
    {
        // The Pso and DepthStencilState are released in the ShaderColdCold::Destroy with all the variants.
        ShaderBindGroup.Release();
    }

    void* MetalShaderCold::Find(ShaderDescriptor::RenderPipeline::PackedVariant key, uint32_t* pipelineIndex)
    {
        uint32_t n = m_Count.load(std::memory_order_acquire);

        for (uint32_t i = 0; i < n; i++)
        {
            if (m_Entries[i].Key == key)
            {
                *pipelineIndex = i;
                return m_Entries[i].Pipeline;
            }
        }

        return nullptr;
    }

    MTL::FunctionConstantValues* MetalShaderCold::BuildSpecializationInfo(ShaderStage stage, const PipelineConfig& config)
    {
        const auto& constantStages = config.specializationConstantStages;

        if (constantStages.size() == 0)
        {
            return nullptr;
        }

        MTL::FunctionConstantValues* constantValues = nullptr;

        for (uint32_t i = 0; i < constantStages.size(); i++)
        {
            if (!constantStages[i].IsSet(stage))
            {
                continue;
            }

            if (constantValues == nullptr)
            {
                constantValues = MTL::FunctionConstantValues::alloc()->init();
            }

            bool value = GetVariantShaderConstantValueFromIndex(config.variantDesc, i);
            constantValues->setConstantValue(&value, MTL::DataTypeBool, (NS::UInteger)i);
        }

        return constantValues;
    }

    uint64_t MetalShaderCold::GetOrCreatePipeline(const PipelineConfig& config, bool forceCreateNewAndRemoveOld)
    {
        void* p = nullptr;
        MTL::DepthStencilState* d = nullptr;
        uint32_t pipelineIndex = UINT32_MAX;

        // Fast path with a lock-free read.
        if (p = Find(config.variantDesc, &pipelineIndex); p != nullptr && !forceCreateNewAndRemoveOld)
        {
            if (config.shaderHotData != nullptr)
            {
                config.shaderHotData->Pso = p;
                config.shaderHotData->DepthStencilState = m_Entries[pipelineIndex].DepthStencilState;
            }
            return m_Entries[pipelineIndex].Key.Key();
        }

        // Slow path where only writers lock, if the pipeline is not in cache.
        std::lock_guard lock(m_WriteMutex);

        // Re-check after acquiring lock (another thread may have inserted).
        if (p == nullptr)
        {
            if (p = Find(config.variantDesc, &pipelineIndex); p != nullptr && !forceCreateNewAndRemoveOld)
            {
                if (config.shaderHotData != nullptr)
                {
                    config.shaderHotData->DepthStencilState = m_Entries[pipelineIndex].DepthStencilState;
                }
                return m_Entries[pipelineIndex].Key.Key();
            }
        }

        // If we got a hit in the cache and we want to force create new and remove old, we schedule the pipeline for deletion.
        if (forceCreateNewAndRemoveOld && p != nullptr)
        {
            // Get current number of entries.
            uint32_t n = m_Count.load(std::memory_order_relaxed);

            // Swap entry to remove with last element.
            const uint32_t last = n - 1;

            if (pipelineIndex != last)
            {
                m_Entries[pipelineIndex] = m_Entries[last];
            }

            // Invalidate key and pipeline.
            m_Entries[last].Key = g_NullVariant;
            m_Entries[last].Pipeline = nullptr;
            m_Entries[last].DepthStencilState = nullptr;

            // Update number of entries.
            m_Count.store(last, std::memory_order_release);

            // Schedule retired pipeline for cleanup.
            ResourceManager::Instance->GetDeletionQueue().Push(Renderer::Instance->GetFrameNumber(), [=]()
            {
                ((MTL::RenderPipelineState*)p)->release();
                d->release();
            });
        }

        // Create pipeline
        if (ComputeShaderModule == nullptr)
        {
            p = CreatePipeline(config);
            
            config.shaderHotData->Pso = p;
            
            // Depth state.
            MTL::DepthStencilDescriptor* depthStencilDesc = MTL::DepthStencilDescriptor::alloc()->init();
            depthStencilDesc->setDepthCompareFunction(config.variantDesc.depthEnabled ? MtlUtils::CompareToMTLCompareFunction((Compare)config.variantDesc.depthCompare) : MTL::CompareFunctionAlways);
            depthStencilDesc->setDepthWriteEnabled(config.variantDesc.depthWrite ? true : false);
            d = ((MetalDevice*)Device::Instance)->Get()->newDepthStencilState(depthStencilDesc);
            depthStencilDesc->release();
            
            config.shaderHotData->DepthStencilState = d;
        }
        else
        {
            p = CreateComputePipeline(config);
            
            config.shaderHotData->Pso = p;
        }

        // Check if we exceeded max variant count.
        uint32_t idx = m_Count.load(std::memory_order_relaxed);

        if (idx >= MaxVariants)
        {
            return 0;
        }

        // Store in array and update count.
        m_Entries[idx] = { config.variantDesc, p, d };
        m_Count.store(idx + 1, std::memory_order_release);

        return m_Entries[idx].Key.Key();
    }

    MTL::RenderPipelineState* MetalShaderCold::CreatePipeline(const PipelineConfig& config)
    {
        // Primitive topology state.
        MTL::PrimitiveTopologyClass topology = MtlUtils::TopologyToMTLPrimitiveTopologyClass((Topology)config.variantDesc.topology);
        
        // Alpha state.
        MTL4::AlphaToOneState alphaToOneState = MTL4::AlphaToOneStateDisabled;
        MTL4::AlphaToCoverageState alphaToCoverageState = MTL4::AlphaToCoverageStateDisabled;
        
        // Vertex input state.
        MTL::VertexDescriptor* vertexDesc = nullptr;

        for (uint32_t i = 0; i < config.vertexBufferBindings.size(); i++)
        {
            const auto& binding = config.vertexBufferBindings[i];
            
            vertexDesc = MTL::VertexDescriptor::alloc()->init();
            
            for (uint32_t j = 0; j < binding.attributes.size(); j++)
            {
                auto& attribute = binding.attributes[j];
                
                vertexDesc->attributes()->object(j)->setFormat(MtlUtils::VertexFormatToMTLVertexFormat(attribute.format));
                vertexDesc->attributes()->object(j)->setOffset(attribute.byteOffset);
                vertexDesc->attributes()->object(j)->setBufferIndex(VERTEX_BUFFER_BINDING_IDX);
            }
            
            vertexDesc->layouts()->object(VERTEX_BUFFER_BINDING_IDX)->setStride(binding.byteStride);
        }
        
        // Specialization constants.
        MTL::FunctionConstantValues* vertexConstants = BuildSpecializationInfo(ShaderStage::VERTEX, config);
        MTL::FunctionConstantValues* fragmentConstants = BuildSpecializationInfo(ShaderStage::FRAGMENT, config);

        MTL4::FunctionDescriptor* vertexFuncDesc = config.shaderModules[0];
        MTL4::FunctionDescriptor* fragmentFuncDesc = config.shaderModules[1];

        MTL4::SpecializedFunctionDescriptor* vertexSpecDesc = nullptr;
        MTL4::SpecializedFunctionDescriptor* fragmentSpecDesc = nullptr;

        if (vertexConstants != nullptr)
        {
            vertexSpecDesc = MTL4::SpecializedFunctionDescriptor::alloc()->init();
            vertexSpecDesc->setFunctionDescriptor(config.shaderModules[0]);
            vertexSpecDesc->setConstantValues(vertexConstants);
            vertexFuncDesc = vertexSpecDesc;
        }

        if (fragmentConstants != nullptr)
        {
            fragmentSpecDesc = MTL4::SpecializedFunctionDescriptor::alloc()->init();
            fragmentSpecDesc->setFunctionDescriptor(config.shaderModules[1]);
            fragmentSpecDesc->setConstantValues(fragmentConstants);
            fragmentFuncDesc = fragmentSpecDesc;
        }
        
        // Build pso.
        MTL4::RenderPipelineDescriptor* pipelineDesc = MTL4::RenderPipelineDescriptor::alloc()->init();
        pipelineDesc->setLabel(NS::String::string(DebugName, NS::UTF8StringEncoding));
        pipelineDesc->setVertexFunctionDescriptor(vertexFuncDesc);
        pipelineDesc->setFragmentFunctionDescriptor(fragmentFuncDesc);
        pipelineDesc->setInputPrimitiveTopology(topology);
        pipelineDesc->setAlphaToOneState(alphaToOneState);
        pipelineDesc->setAlphaToCoverageState(alphaToCoverageState);
        pipelineDesc->setRasterSampleCount(1);
        pipelineDesc->setRasterizationEnabled(true);
        
        const auto& var = config.variantDesc;
        
        for (uint32_t i = 0; i < ColorAttachmentCount; i++)
        {
            MTL4::RenderPipelineColorAttachmentDescriptor* colorAttachment = pipelineDesc->colorAttachments()->object(i);

            colorAttachment->setBlendingState(config.variantDesc.blendEnabled ? MTL4::BlendStateEnabled : MTL4::BlendStateDisabled);
            
            colorAttachment->setSourceRGBBlendFactor(MtlUtils::BlendFactorToMTLBlendFactor((BlendFactor)var.srcColorFactor));
            colorAttachment->setDestinationRGBBlendFactor(MtlUtils::BlendFactorToMTLBlendFactor((BlendFactor)var.dstColorFactor));
            colorAttachment->setRgbBlendOperation(MtlUtils::BlendOperationToMTLBlendOperation((BlendOperation)var.colorOp));
            
            colorAttachment->setSourceAlphaBlendFactor(MtlUtils::BlendFactorToMTLBlendFactor((BlendFactor)var.srcAlphaFactor));
            colorAttachment->setDestinationAlphaBlendFactor(MtlUtils::BlendFactorToMTLBlendFactor((BlendFactor)var.dstAlphaFactor));
            colorAttachment->setAlphaBlendOperation(MtlUtils::BlendOperationToMTLBlendOperation((BlendOperation)var.alphaOp));
            
            colorAttachment->setWriteMask(config.variantDesc.colorOutput ? MTL::ColorWriteMaskAll : MTL::ColorWriteMaskNone);
            
            colorAttachment->setPixelFormat(ColorAttachmentFormats[i]);
        }
        pipelineDesc->setVertexDescriptor(vertexDesc);

        NS::Error* psoError = nullptr;
        MTL::RenderPipelineState* pipeline = Compiler->newRenderPipelineState(pipelineDesc, nullptr, &psoError);
        
        // Clean up specialization constants resources.
        if (vertexSpecDesc)    { vertexSpecDesc->release(); }
        if (fragmentSpecDesc)  { fragmentSpecDesc->release(); }
        if (vertexConstants)   { vertexConstants->release(); }
        if (fragmentConstants) { fragmentConstants->release(); }
        
        if (!pipeline)
        {
            std::cerr << "PSO compile error: " << psoError->localizedDescription()->utf8String() << "\n";
            return nullptr;
        }

        pipelineDesc->release();
        
        return pipeline;
    }

    MTL::ComputePipelineState* MetalShaderCold::CreateComputePipeline(const PipelineConfig& config)
    {
        // Build pso.
        MTL4::ComputePipelineDescriptor* pipelineDesc = MTL4::ComputePipelineDescriptor::alloc()->init();
        pipelineDesc->setLabel(NS::String::string(DebugName, NS::UTF8StringEncoding));
        pipelineDesc->setComputeFunctionDescriptor(config.shaderModules[0]);
        
        NS::Error* psoError = nullptr;
        MTL::ComputePipelineState* computePipeline = Compiler->newComputePipelineState(pipelineDesc, nullptr, &psoError);
        
        if (!computePipeline)
        {
            std::cerr << "PSO compile error: " << psoError->localizedDescription()->utf8String() << "\n";
            return nullptr;
        }
        
        pipelineDesc->release();

        return computePipeline;
    }

    void MetalShaderCold::Destroy()
    {
        if (Compiler != nullptr)
        {
            Compiler->release();
        }
        
        if (VertexShaderModule != nullptr)
        {
            VertexShaderModule->release();
        }
        if (FragmentShaderModule != nullptr)
        {
            FragmentShaderModule->release();
        }
        if (ComputeShaderModule != nullptr)
        {
            ComputeShaderModule->release();
        }
        
        for (const auto& variantEntry : m_Entries)
        {
            if (variantEntry.Pipeline != nullptr)
            {
                ((MTL::Allocation*)variantEntry.Pipeline)->release();
            }
            
            if (variantEntry.DepthStencilState != nullptr)
            {
                variantEntry.DepthStencilState->release();
            }
        }
        
        // Release old cache reflected bind group layout (set 0 and 2).
        // We need to do that in case no material ends up using this descriptor,
        // so the layout of the set will not get released, but it was created from reflection.
        // Also, in the case of set 0, it is needed because of InvalidSceneRenderer so that clean up is complete.
        m_ReflectedSet0BindGroupLayout.Release();
        m_ReflectedSet2BindGroupLayout.Release();
    }

    void MetalShader::Initialize(const ShaderDescriptor&& desc)
    {
        Recompile(std::forward<const ShaderDescriptor>(desc));
    }

    void MetalShader::Recompile(const ShaderDescriptor&& desc, bool removeVariants)
    {
        if (!IsValid())
        {
            return;
        }

        MetalDevice* device = (MetalDevice*)Device::Instance;
        MetalRenderer* renderer = (MetalRenderer*)Renderer::Instance;
        MetalResourceManager* rm = (MetalResourceManager*)ResourceManager::Instance;
        
        if (removeVariants)
        {
            // Copy the old resources to be deleted in the next frames.
            MTL4::LibraryFunctionDescriptor* oldVertexShaderModule = Cold->VertexShaderModule;
            MTL4::LibraryFunctionDescriptor* oldFragmentShaderModule = Cold->FragmentShaderModule;
            MTL4::LibraryFunctionDescriptor* oldComputeShaderModule = Cold->ComputeShaderModule;
            
            rm->GetDeletionQueue().Push(renderer->GetFrameNumber(), [=]()
            {
                if (oldVertexShaderModule != nullptr)
                {
                    oldVertexShaderModule->release();
                }
                
                if (oldFragmentShaderModule != nullptr)
                {
                    oldFragmentShaderModule->release();
                }
                
                if (oldComputeShaderModule != nullptr)
                {
                    oldComputeShaderModule->release();
                }
            });
        }

        Cold->VertexShaderModule = nullptr;
        Cold->FragmentShaderModule = nullptr;
        Cold->ComputeShaderModule = nullptr;
        
        Cold->DebugName = desc.debugName;
        
        if (desc.renderPipeline.vertexBufferBindings.size() > 0)
        {
            Cold->VertexBufferBinding = desc.renderPipeline.vertexBufferBindings[0];
        }
        
        Cold->ColorAttachmentFormats.clear();
        MetalRenderPass* rp = rm->GetRenderPass(desc.renderPass);
        if (rp != nullptr)
        {
            for (auto& format : rp->ColorAttachmentFormats)
            {
                Cold->ColorAttachmentFormats.push_back(format);
            }
            Cold->ColorAttachmentCount = rp->ColorAttachmentCount;
        }
        
        Hot->ShaderBindGroup = desc.shaderBindGroup;
        
        if (desc.type == ShaderKind::COMPUTE)
        {
            Hot->ThreadsPerThreadgroup = desc.threadsPerThreadGroup;
        }
        
        // Clear m_SpecializationConstantStages.
        for (uint32_t i = 0; i < Cold->m_SpecializationConstantStages.size(); i++)
        {
            Cold->m_SpecializationConstantStages[i].Clear();
        }

        // Fill with new specialization constants.
        for (uint32_t i = 0; i < desc.renderPipeline.specializationConstantsPerVariant.size(); i++)
        {
            for (uint32_t j = 0; j < desc.renderPipeline.specializationConstantsPerVariant[i].size(); j++)
            {
                auto& variant = *((ShaderDescriptor::RenderPipeline::PackedVariant*)&desc.renderPipeline.variants[i]);
                const auto& specializationConstant = desc.renderPipeline.specializationConstantsPerVariant[i][j];

                SyncVariantWithSpecializationConstant(j, specializationConstant, variant);

                Cold->m_SpecializationConstantStages[j] = specializationConstant.stage;
            }
        }
        
        // Release old cache reflected bind group layout (set 0 and 2).
        // We need to do that in case no material ends up using this descriptor,
        // so the layout of the set will not get released, but it was created from reflection.
        // Also, in the case of set 0, it is needed because of InvalidSceneRenderer so that clean up is complete.
        Cold->m_ReflectedSet0BindGroupLayout.Release();
        Cold->m_ReflectedSet2BindGroupLayout.Release();

        // Hold a reference to the bind groups of the shader that come from reflection.
        uint32_t bindGroupLayoutIndex = 0;
        
        for (const auto& bindGroup : desc.bindGroups)
        {
            if (bindGroup.IsValid())
            {
                if (bindGroupLayoutIndex == 0 && desc.bindGroups.size() == 4)
                {
                    if (bindGroup != Renderer::Instance->GetEmptyBindingsLayout())
                    {
                        // Keep reference to the reflected bind group layout of set 0.
                        Cold->m_ReflectedSet0BindGroupLayout = bindGroup;
                    }
                }

                if (bindGroupLayoutIndex == 2 && desc.bindGroups.size() == 4)
                {
                    if (bindGroup != Renderer::Instance->GetEmptyBindingsLayout())
                    {
                        // Keep reference to the reflected bind group layout of set 2.
                        Cold->m_ReflectedSet2BindGroupLayout = bindGroup;
                    }
                }
            }

            bindGroupLayoutIndex++;
        }
        
        // Create compiler.
        {
            auto* compilerDesc = MTL4::CompilerDescriptor::alloc()->init();
            Cold->Compiler = device->Get()->newCompiler(compilerDesc, nullptr);
            compilerDesc->release();
        }
        
        std::array<MTL4::LibraryFunctionDescriptor*, 2> shaderModules{};
        std::array<const char*, 2> entryPoints{};
        uint32_t shaderModuleCount = 0;

        MTL::Function* vertexFn = nullptr;
        MTL::Function* fragmentFn = nullptr;
        MTL::Function* computeFn = nullptr;
        
        if (desc.type == ShaderKind::RASTERIZATION)
        {
            // Vertex shader module.
            MTL::Library* vertexLibrary;
            {
                NS::Error* error = nullptr;
                auto& bytes = desc.VS.code;
                
                auto data = dispatch_data_create(bytes.data(), bytes.size(), nullptr, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
                vertexLibrary = device->Get()->newLibrary(data, &error);
                dispatch_release(data);

                if (!vertexLibrary)
                {
                    std::cerr << "Failed to load vertex metallib from memory: " << error->localizedDescription()->utf8String() << "\n";
                    return;
                }
            }
            Cold->VertexShaderModule = MTL4::LibraryFunctionDescriptor::alloc()->init();
            Cold->VertexShaderModule->setLibrary(vertexLibrary);
            Cold->VertexShaderModule->setName(NS::String::string(desc.VS.entryPoint, NS::UTF8StringEncoding));
            vertexFn = vertexLibrary->newFunction(NS::String::string(desc.VS.entryPoint, NS::UTF8StringEncoding));

            // Fragment shader module.
            MTL::Library* fragmentLibrary;
            {
                NS::Error* error = nullptr;
                auto& bytes = desc.FS.code;
                
                auto data = dispatch_data_create(bytes.data(), bytes.size(), nullptr, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
                fragmentLibrary = device->Get()->newLibrary(data, &error);
                dispatch_release(data);

                if (!fragmentLibrary)
                {
                    std::cerr << "Failed to load vertex metallib from memory: " << error->localizedDescription()->utf8String() << "\n";
                    return;
                }
            }
            Cold->FragmentShaderModule = MTL4::LibraryFunctionDescriptor::alloc()->init();
            Cold->FragmentShaderModule->setLibrary(fragmentLibrary);
            Cold->FragmentShaderModule->setName(NS::String::string(desc.FS.entryPoint, NS::UTF8StringEncoding));
            fragmentFn = fragmentLibrary->newFunction(NS::String::string(desc.FS.entryPoint, NS::UTF8StringEncoding));

            entryPoints[0] = desc.VS.entryPoint;
            shaderModules[0] = Cold->VertexShaderModule;
            entryPoints[1] = desc.FS.entryPoint;
            shaderModules[1] = Cold->FragmentShaderModule;
            shaderModuleCount = 2;
        }
        else
        {
            // Compute shader module.
            MTL::Library* computeLibrary;
            {
                NS::Error* error = nullptr;
                auto& bytes = desc.CS.code;
                
                auto data = dispatch_data_create(bytes.data(), bytes.size(), nullptr, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
                computeLibrary = device->Get()->newLibrary(data, &error);
                dispatch_release(data);

                if (!computeLibrary)
                {
                    std::cerr << "Failed to load vertex metallib from memory: " << error->localizedDescription()->utf8String() << "\n";
                    return;
                }
            }
            Cold->ComputeShaderModule = MTL4::LibraryFunctionDescriptor::alloc()->init();
            Cold->ComputeShaderModule->setLibrary(computeLibrary);
            Cold->ComputeShaderModule->setName(NS::String::string(desc.CS.entryPoint, NS::UTF8StringEncoding));
            computeFn = computeLibrary->newFunction(NS::String::string(desc.CS.entryPoint, NS::UTF8StringEncoding));
            
            entryPoints[0] = desc.CS.entryPoint;
            shaderModules[0] = Cold->ComputeShaderModule;
            entryPoints[1] = "";
            shaderModules[1] = nullptr;
            shaderModuleCount = 1;
        }

        // Create shader variants.
        for (int i = 0; i < desc.renderPipeline.variants.size(); i++)
        {
            const auto& variant = desc.renderPipeline.variants[i];

            const MetalShaderCold::PipelineConfig pipelineConfig =
            {
                .shaderModules = shaderModules,
                .entryPoints = entryPoints,
                .shaderModuleCount = shaderModuleCount,
                .variantDesc = variant,
                .vertexBufferBindings = { &Cold->VertexBufferBinding, 1 },
                .specializationConstantStages = Cold->m_SpecializationConstantStages,
                .shaderHotData = Hot,
            };

            Cold->GetOrCreatePipeline(pipelineConfig, removeVariants);
        }
    }

    void MetalShader::Destroy()
    {
        if (!IsValid())
        {
            return;
        }

        Hot->Destroy();
        Cold->Destroy();
    }

    uint64_t MetalShader::GetOrCreateVariant(ShaderDescriptor::RenderPipeline::PackedVariant key)
    {
        if (!IsValid())
        {
            return 0;
        }
        
        if (Cold->ComputeShaderModule == nullptr)
        {
            return Cold->GetOrCreatePipeline({
                .shaderModules = { Cold->VertexShaderModule, Cold->FragmentShaderModule },
                .entryPoints = { "mainVS", "mainPS" }, // TODO: fix me!
                .shaderModuleCount = 2,
                .variantDesc = key,
                .vertexBufferBindings = { &Cold->VertexBufferBinding, 1 },
                .specializationConstantStages = Cold->m_SpecializationConstantStages,
                .shaderHotData = Hot,
            });
        }

        return GetOrCreateComputeVariant(key);
    }

    uint64_t MetalShader::GetOrCreateComputeVariant(ShaderDescriptor::RenderPipeline::PackedVariant key)
    {
        if (!IsValid())
        {
            return 0;
        }
        
        return Cold->GetOrCreatePipeline({
            .shaderModules = { Cold->ComputeShaderModule, nullptr },
            .entryPoints = { "mainCS", "" }, // TODO: fix me!
            .shaderModuleCount = 1,
            .variantDesc = key,
            .vertexBufferBindings = { &Cold->VertexBufferBinding, 1 },
            .specializationConstantStages = Cold->m_SpecializationConstantStages,
            .shaderHotData = Hot,
        });
    }

    bool MetalShader::IsValid() const
    {
        return Cold != nullptr && Hot != nullptr;
    }
}
