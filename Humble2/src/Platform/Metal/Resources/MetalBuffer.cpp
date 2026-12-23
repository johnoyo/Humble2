#include "MetalBuffer.h"

namespace HBL2
{
    void MetalBufferHot::Destroy()
    {
        MetalRenderer* renderer = (MetalRenderer*)Renderer::Instance;
        
        if (Buffer != nullptr)
        {
            renderer->RemoveResident(Buffer);
            Buffer->release();
        }
    }

    void MetalBuffer::Initialize(const BufferDescriptor &&desc)
    {
        if (!IsValid())
        {
            return;
        }
        
        MetalDevice* device = (MetalDevice*)Device::Instance;
        MetalRenderer* renderer = (MetalRenderer*)Renderer::Instance;
        
        Cold->DebugName = desc.debugName;
        Cold->Usage = desc.usage;
        Hot->ByteSize = desc.byteSize;
        
        MTL::ResourceOptions resourceOptions = MtlUtils::MemoryUsageToMTLResourceOptions(desc.memoryUsage);
        
        if (desc.initialData != nullptr)
        {
            Hot->Data = desc.initialData;
            
            if (resourceOptions == MTL::ResourceStorageModePrivate)
            {
                // Shared staging buffer, CPU-writable, holding the initial data.
                MTL::Buffer* stagingBuffer = device->Get()->newBuffer(Hot->Data, Hot->ByteSize, MTL::ResourceStorageModeShared);
                stagingBuffer->setLabel(NS::String::string("StagingBuffer", NS::UTF8StringEncoding));

                // GPU-only destination buffer.
                Hot->Buffer = device->Get()->newBuffer(Hot->ByteSize, resourceOptions);
                Hot->Buffer->setLabel(NS::String::string(Cold->DebugName, NS::UTF8StringEncoding));
                
                renderer->MakeResident({ Hot->Buffer, stagingBuffer });

                renderer->ImmediateSubmit([=, this](MTL4::ComputeCommandEncoder* encoder)
                {
                    encoder->copyFromBuffer(stagingBuffer, 0, Hot->Buffer, 0, Hot->ByteSize);
                });

                renderer->RemoveResident(stagingBuffer);
                stagingBuffer->release();
                
                return;
            }
            else
            {
                Hot->Buffer = device->Get()->newBuffer(Hot->Data, Hot->ByteSize, resourceOptions);
            }
        }
        else
        {
            Hot->Buffer = device->Get()->newBuffer(Hot->ByteSize, resourceOptions);
        }
        
        Hot->Buffer->setLabel(NS::String::string(Cold->DebugName, NS::UTF8StringEncoding));
        renderer->MakeResident({ Hot->Buffer });
    }

    bool MetalBuffer::ReadBack(ByteSpan& outBufferBytes, uint64_t offset) const
    {
        if (Hot == nullptr || Hot->Buffer == nullptr)
        {
            return false;
        }

        MTL::Buffer* source = Hot->Buffer;
        const uint64_t bufferLength = source->length();

        uint64_t size = outBufferBytes.size() == 0 ? bufferLength : outBufferBytes.size();

        if (outBufferBytes.data() == nullptr || size == 0 || offset + size > bufferLength)
        {
            return false;
        }

        // Fast path: CPU-visible (Shared) buffer, read directly.
        if (source->storageMode() == MTL::StorageModeShared)
        {
            std::memcpy(outBufferBytes.data(), (const uint8_t*)source->contents() + offset, size);
            return true;
        }

        // Slow path: Private buffer, GPU -> shared staging -> CPU.
        MetalDevice* device = (MetalDevice*)Device::Instance;
        MetalRenderer* renderer = (MetalRenderer*)Renderer::Instance;

        MTL::Buffer* staging = device->Get()->newBuffer(size, MTL::ResourceStorageModeShared);

        if (staging == nullptr)
        {
            HBL2_CORE_ERROR("MetalResourceManager: failed to allocate {} byte readback buffer", size);
            return false;
        }

        renderer->MakeResident({ staging });

        renderer->ImmediateSubmit([=](MTL4::ComputeCommandEncoder* encoder)
        {
            encoder->copyFromBuffer(source, offset, staging, 0, size);
        });

        // ImmediateSubmit blocks until the GPU finishes, so the data is ready.
        std::memcpy(outBufferBytes.data(), staging->contents(), size);

        renderer->RemoveResident(staging);
        staging->release();

        return true;
    }

    void MetalBuffer::Destroy()
    {
        if (!IsValid())
        {
            return;
        }
        
        Hot->Destroy();
    }

    bool MetalBuffer::IsValid() const
    {
        return Hot != nullptr && Cold != nullptr;
    }
}
